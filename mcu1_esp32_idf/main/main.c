#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "ble_adv_scanner.h"
#include "uart_link_esp32.h"
#include "uart_frame_protocol.h"

static const char *TAG = "MCU1_MAIN";

typedef struct {
    uint8_t cmd;
    uint8_t seq;
    uint8_t param_len;
    uint8_t params[FRAME_MAX_DATA_LEN - 1U];
    bool inject_corrupt_first_try;
} BridgeTxJob_t;

static QueueHandle_t s_bridge_queue = NULL;
static uint8_t s_local_seq = 100U;

static void on_ble_adv_command(const BleAdvCommand_t *adv_cmd, void *ctx)
{
    (void)ctx;
    BridgeTxJob_t job;
    memset(&job, 0, sizeof(job));
    job.cmd = adv_cmd->cmd;
    job.seq = adv_cmd->seq;
    job.param_len = adv_cmd->param_len;
    if (adv_cmd->param_len > 0U) {
        memcpy(job.params, adv_cmd->params, adv_cmd->param_len);
    }
    job.inject_corrupt_first_try = false;

    if (xQueueSend(s_bridge_queue, &job, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Bridge queue full, dropping BLE cmd SEQ=%u", adv_cmd->seq);
    }
}

static void enqueue_local_cmd(uint8_t cmd, const uint8_t *params, uint8_t param_len,
                              bool corrupt_first_try)
{
    BridgeTxJob_t job;
    memset(&job, 0, sizeof(job));
    job.cmd = cmd;
    job.seq = s_local_seq++;
    job.param_len = param_len;
    if (param_len > 0U && params != NULL) {
        memcpy(job.params, params, param_len);
    }
    job.inject_corrupt_first_try = corrupt_first_try;

    if (xQueueSend(s_bridge_queue, &job, pdMS_TO_TICKS(50)) != pdTRUE) {
        ESP_LOGW(TAG, "Bridge queue full");
    }
}

static void bridge_uart_tx_task(void *pvParameters)
{
    (void)pvParameters;
    BridgeTxJob_t job;

    for (;;) {
        if (xQueueReceive(s_bridge_queue, &job, portMAX_DELAY) == pdTRUE) {
            bool ok = uart_link_send_command(job.cmd, job.seq, job.params,
                                             job.param_len, job.inject_corrupt_first_try);
            if (!ok) {
                ESP_LOGE(TAG, "Command SEQ=%u CMD=0x%02X failed after retries",
                         job.seq, job.cmd);
            }
        }
    }
}

static void print_console_help(void)
{
    printf("\n================ MCU1 (ESP32) -> MCU2 (STM32F103RCT6) ================\n");
    printf("BLE Advertising format (Company ID 0xFFFF, Magic 'SH', Group 'Nhom5'):\n");
    printf("  [53 48 4E 68 6F 6D 35 SEQ CMD PARAM_LEN PARAMS...]\n");
    printf("  Example Relay 1 ON: 53 48 4E 68 6F 6D 35 01 01 02 01 01\n");
    printf("Local Monitor Test Keys:\n");
    printf("  [1] Relay 1 ON      [0] Relay 1 OFF\n");
    printf("  [2] Relay 2 ON      [3] Relay 2 OFF\n");
    printf("  [p] Step PWM duty (0->25->50->75->100%%)\n");
    printf("  [s] Step Servo angle (0->45->90->135->180 deg)\n");
    printf("  [o] ALL OFF         [g] GET_STATUS\n");
    printf("  [e] DEMO 10-POINT: Noise + Bad CRC -> NACK -> Auto Retry -> ACK\n");
    printf("  [b] Print SRAM CircularBuffer (pHead/pTail) status\n");
    printf("  [h] Print this help\n");
    printf("======================================================================\n\n");
}

static void console_menu_task(void *pvParameters)
{
    (void)pvParameters;
    uint8_t pwm_duty = 0U;
    uint8_t servo_angle = 0U;

    print_console_help();

    for (;;) {
        int ch = getchar();
        if (ch == EOF) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        switch (ch) {
        case '1': {
            const uint8_t p[2] = { 1U, 1U };
            enqueue_local_cmd(CMD_SET_RELAY, p, 2U, false);
            break;
        }
        case '0': {
            const uint8_t p[2] = { 1U, 0U };
            enqueue_local_cmd(CMD_SET_RELAY, p, 2U, false);
            break;
        }
        case '2': {
            const uint8_t p[2] = { 2U, 1U };
            enqueue_local_cmd(CMD_SET_RELAY, p, 2U, false);
            break;
        }
        case '3': {
            const uint8_t p[2] = { 2U, 0U };
            enqueue_local_cmd(CMD_SET_RELAY, p, 2U, false);
            break;
        }
        case 'p':
        case 'P': {
            pwm_duty = (uint8_t)((pwm_duty + 25U) > 100U ? 0U : (pwm_duty + 25U));
            const uint8_t p[2] = { 1U, pwm_duty };
            enqueue_local_cmd(CMD_SET_PWM, p, 2U, false);
            break;
        }
        case 's':
        case 'S': {
            servo_angle = (uint8_t)((servo_angle + 45U) > 180U ? 0U : (servo_angle + 45U));
            const uint8_t p[1] = { servo_angle };
            enqueue_local_cmd(CMD_SET_SERVO, p, 1U, false);
            break;
        }
        case 'o':
        case 'O':
            enqueue_local_cmd(CMD_ALL_OFF, NULL, 0U, false);
            break;
        case 'g':
        case 'G':
            enqueue_local_cmd(CMD_GET_STATUS, NULL, 0U, false);
            break;
        case 'e':
        case 'E':
            enqueue_local_cmd(CMD_GET_STATUS, NULL, 0U, true);
            break;
        case 'b':
        case 'B':
            uart_link_print_cb_status();
            break;
        case 'h':
        case 'H':
        case '?':
            print_console_help();
            break;
        default:
            break;
        }
    }
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    s_bridge_queue = xQueueCreate(16, sizeof(BridgeTxJob_t));
    if (s_bridge_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create bridge queue");
        return;
    }

    ESP_ERROR_CHECK(uart_link_esp32_init());
    ESP_ERROR_CHECK(ble_adv_scanner_init(on_ble_adv_command, NULL));

    xTaskCreate(bridge_uart_tx_task, "bridge_uart_tx", 4096, NULL, 8, NULL);
    xTaskCreate(console_menu_task, "console_menu", 3072, NULL, 5, NULL);

    ESP_LOGI(TAG, "MCU1 ESP32 BLE-to-UART Bridge ready!");
}
