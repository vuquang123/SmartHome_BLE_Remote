#include "uart_link_esp32.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "circular_buffer.h"
#include "uart_frame_protocol.h"

static const char *TAG = "UART_LINK_ESP32";

#define UART_RX_DRIVER_BUF_SIZE 512
#define UART_TX_DRIVER_BUF_SIZE 512
#define UART_EVT_QUEUE_LEN      20
#define ACK_WAIT_TIMEOUT_MS     150U
#define MAX_TX_RETRIES          3U

/* SRAM Circular Buffer for UART2 RX replies (ACK / NACK) from STM32 */
static CircularBuffer_t s_rx_cb;
static FrameParser_t s_rx_parser;

static QueueHandle_t s_uart_evt_queue = NULL;
static QueueHandle_t s_resp_queue = NULL;
static SemaphoreHandle_t s_tx_mutex = NULL;
static TaskHandle_t s_parse_task_handle = NULL;

static uint32_t get_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000LL);
}

static void uart_isr_event_task(void *pvParameters)
{
    (void)pvParameters;
    uart_event_t event;
    uint8_t chunk[128];

    for (;;) {
        if (xQueueReceive(s_uart_evt_queue, &event, portMAX_DELAY) == pdTRUE) {
            switch (event.type) {
            case UART_DATA: {
                size_t remaining = event.size;
                while (remaining > 0U) {
                    size_t to_read = (remaining > sizeof(chunk)) ? sizeof(chunk) : remaining;
                    int read_len = uart_read_bytes(ESP32_UART_PORT, chunk, to_read,
                                                   pdMS_TO_TICKS(20));
                    if (read_len <= 0) {
                        break;
                    }
                    for (int i = 0; i < read_len; i++) {
                        cb_push_isr(&s_rx_cb, chunk[i]);
                    }
                    remaining -= (size_t)read_len;
                }
                if (s_parse_task_handle != NULL) {
                    xTaskNotifyGive(s_parse_task_handle);
                }
                break;
            }
            case UART_FIFO_OVF:
            case UART_BUFFER_FULL:
                ESP_LOGW(TAG, "UART2 RX hardware/driver overflow, flushing");
                uart_flush_input(ESP32_UART_PORT);
                xQueueReset(s_uart_evt_queue);
                break;
            case UART_FRAME_ERR:
            case UART_PARITY_ERR:
                ESP_LOGW(TAG, "UART2 line error event=%d", event.type);
                break;
            default:
                break;
            }
        }
    }
}

static void handle_parsed_reply(const UartFrame_t *frame)
{
    if (frame->cmd == CMD_ACK && frame->dl >= 5U) {
        ESP_LOGI(TAG,
                 "STM32 ACK  seq=%u | status=0x%02X | Relays=0x%02X (R1=%u R2=%u) | PWM=%u%% | Servo=%u deg | pH=%u pT=%u",
                 frame->data[0], frame->data[1], frame->data[2],
                 (frame->data[2] & 0x01U) ? 1U : 0U,
                 (frame->data[2] & 0x02U) ? 1U : 0U,
                 frame->data[3], frame->data[4],
                 cb_head_offset(&s_rx_cb), cb_tail_offset(&s_rx_cb));
        xQueueOverwrite(s_resp_queue, frame);
    } else if (frame->cmd == CMD_NACK && frame->dl >= 2U) {
        ESP_LOGW(TAG, "STM32 NACK seq=%u | err=0x%02X (%s)",
                 frame->data[0], frame->data[1], frame_err_name(frame->data[1]));
        xQueueOverwrite(s_resp_queue, frame);
    } else {
        ESP_LOGI(TAG, "STM32 Frame CMD=0x%02X (%s) DL=%u",
                 frame->cmd, frame_cmd_name(frame->cmd), frame->dl);
    }
}

static void uart_rx_parse_task(void *pvParameters)
{
    (void)pvParameters;
    UartFrame_t frame;

    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));

        /* Check CircularBuffer condition: pHead != pTail */
        while (cb_has_data(&s_rx_cb)) {
            uint8_t byte = 0U;
            if (!cb_pop(&s_rx_cb, &byte)) {
                break;
            }
            FrameParseResult_t res = frame_parser_feed_byte(&s_rx_parser, byte,
                                                            get_now_ms(), &frame);
            if (res == FP_PARSE_OK) {
                handle_parsed_reply(&frame);
            } else if (res != FP_PARSE_NONE) {
                ESP_LOGW(TAG, "RX Frame parse error=%d (crc_rx=0x%04X crc_calc=0x%04X)",
                         (int)res, frame.crc_received, frame.crc_calculated);
            }
        }

        if (frame_parser_check_timeout(&s_rx_parser, get_now_ms()) == FP_PARSE_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "RX Frame inter-byte timeout, FSM reset");
        }
    }
}

esp_err_t uart_link_esp32_init(void)
{
    cb_init(&s_rx_cb);
    frame_parser_init(&s_rx_parser);

    s_resp_queue = xQueueCreate(1, sizeof(UartFrame_t));
    s_tx_mutex = xSemaphoreCreateMutex();
    if (s_resp_queue == NULL || s_tx_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const uart_config_t uart_cfg = {
        .baud_rate = ESP32_UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(ESP32_UART_PORT,
                                        UART_RX_DRIVER_BUF_SIZE,
                                        UART_TX_DRIVER_BUF_SIZE,
                                        UART_EVT_QUEUE_LEN,
                                        &s_uart_evt_queue, 0));
    ESP_ERROR_CHECK(uart_param_config(ESP32_UART_PORT, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(ESP32_UART_PORT,
                                 ESP32_UART_TX_PIN,
                                 ESP32_UART_RX_PIN,
                                 UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));

    xTaskCreate(uart_rx_parse_task, "uart_rx_parse", 3072, NULL, 9, &s_parse_task_handle);
    xTaskCreate(uart_isr_event_task, "uart_evt_rx", 3072, NULL, 10, NULL);

    ESP_LOGI(TAG, "UART2 initialized @ %d 8N1 (TX=GPIO%d, RX=GPIO%d)",
             ESP32_UART_BAUD_RATE, ESP32_UART_TX_PIN, ESP32_UART_RX_PIN);
    uart_link_print_cb_status();
    return ESP_OK;
}

bool uart_link_send_command(uint8_t cmd, uint8_t seq, const uint8_t *params,
                            uint8_t param_len, bool inject_corrupt_first_try)
{
    if (param_len > (FRAME_MAX_DATA_LEN - 1U)) {
        return false;
    }
    if (param_len > 0U && params == NULL) {
        return false;
    }

    uint8_t payload[FRAME_MAX_DATA_LEN];
    payload[0] = seq;
    if (param_len > 0U) {
        memcpy(&payload[1], params, param_len);
    }
    uint8_t dl = (uint8_t)(1U + param_len);

    uint8_t frame_buf[FRAME_MAX_WIRE_LEN];
    size_t frame_len = frame_build(cmd, payload, dl, frame_buf, sizeof(frame_buf));
    if (frame_len == 0U) {
        return false;
    }

    if (xSemaphoreTake(s_tx_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }

    bool acked = false;
    for (uint8_t attempt = 1U; attempt <= MAX_TX_RETRIES; attempt++) {
        uint8_t tx_buf[FRAME_MAX_WIRE_LEN];
        memcpy(tx_buf, frame_buf, frame_len);

        xQueueReset(s_resp_queue);

        if (inject_corrupt_first_try && attempt == 1U) {
            static const uint8_t k_garbage[3] = { 0x13U, 0x37U, 0xFFU };
            ESP_LOGW(TAG, "[DEMO ERROR] Attempt #1: injecting 3 noise bytes + flipping CRC_L!");
            uart_write_bytes(ESP32_UART_PORT, (const char *)k_garbage, sizeof(k_garbage));
            tx_buf[frame_len - 1U] ^= 0xFFU;
        }

        ESP_LOGI(TAG, "TX Frame (try %u/%u): CMD=0x%02X (%s) SEQ=%u DL=%u LEN=%u",
                 attempt, MAX_TX_RETRIES, cmd, frame_cmd_name(cmd),
                 seq, dl, (unsigned)frame_len);
        uart_write_bytes(ESP32_UART_PORT, (const char *)tx_buf, frame_len);

        UartFrame_t resp;
        if (xQueueReceive(s_resp_queue, &resp, pdMS_TO_TICKS(ACK_WAIT_TIMEOUT_MS)) == pdTRUE) {
            if (resp.cmd == CMD_ACK && resp.dl >= 1U && resp.data[0] == seq) {
                acked = true;
                break;
            }
            if (resp.cmd == CMD_NACK) {
                ESP_LOGW(TAG, "Retrying immediately after STM32 NACK...");
            }
        } else {
            ESP_LOGW(TAG, "ACK timeout (%u ms) on attempt %u", ACK_WAIT_TIMEOUT_MS, attempt);
        }
    }

    xSemaphoreGive(s_tx_mutex);
    return acked;
}

void uart_link_print_cb_status(void)
{
    ESP_LOGI(TAG,
             "SRAM CircularBuffer_t @ %p | buffer=%p | pHead=%p (off=%u) | pTail=%p (off=%u) | rx_bytes=%lu | ovf=%lu",
             (void *)&s_rx_cb,
             (void *)s_rx_cb.buffer,
             (void *)s_rx_cb.pHead, cb_head_offset(&s_rx_cb),
             (void *)s_rx_cb.pTail, cb_tail_offset(&s_rx_cb),
             (unsigned long)s_rx_cb.total_rx_bytes,
             (unsigned long)s_rx_cb.overflow_count);
}
