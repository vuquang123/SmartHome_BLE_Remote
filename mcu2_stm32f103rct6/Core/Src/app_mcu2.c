#include "app_mcu2.h"

#include "board_pins.h"
#include "circular_buffer.h"
#include "uart_frame_protocol.h"
#include "uart_hw_stm32.h"
#include "smart_device_stm32.h"

static FrameParser_t s_frame_parser;

static void send_ack_frame(uint8_t seq)
{
    SmartDeviceState_t st = smart_device_get_state();
    uint8_t ack_payload[5] = {
        seq,
        FRAME_ERR_NONE,
        st.relay_mask,
        st.pwm_duty,
        st.servo_angle
    };
    uint8_t wire_buf[FRAME_MAX_WIRE_LEN];
    size_t wire_len = frame_build(CMD_ACK, ack_payload, 5U, wire_buf, sizeof(wire_buf));
    if (wire_len > 0U) {
        uart2_hw_send_bytes(wire_buf, wire_len);
    }
}

static void send_nack_frame(uint8_t seq, uint8_t err_code)
{
    uint8_t nack_payload[2] = { seq, err_code };
    uint8_t wire_buf[FRAME_MAX_WIRE_LEN];
    size_t wire_len = frame_build(CMD_NACK, nack_payload, 2U, wire_buf, sizeof(wire_buf));
    if (wire_len > 0U) {
        uart2_hw_send_bytes(wire_buf, wire_len);
    }
}

static void execute_frame_command(const UartFrame_t *f)
{
    uint8_t seq = (f->dl >= 1U) ? f->data[0] : 0U;
    uint8_t err = FRAME_ERR_NONE;

    switch (f->cmd) {
    case CMD_SET_RELAY:
        if (f->dl < 3U) {
            err = FRAME_ERR_LEN;
        } else if (!smart_device_set_relay(f->data[1], f->data[2] != 0U)) {
            err = FRAME_ERR_BAD_PARAM;
        }
        break;

    case CMD_SET_PWM:
        if (f->dl < 3U) {
            err = FRAME_ERR_LEN;
        } else if (!smart_device_set_pwm(f->data[1], f->data[2])) {
            err = FRAME_ERR_BAD_PARAM;
        }
        break;

    case CMD_SET_SERVO:
        if (f->dl < 2U) {
            err = FRAME_ERR_LEN;
        } else if (!smart_device_set_servo(f->data[1])) {
            err = FRAME_ERR_BAD_PARAM;
        }
        break;

    case CMD_ALL_OFF:
        smart_device_all_off();
        break;

    case CMD_GET_STATUS:
        break;

    default:
        err = FRAME_ERR_UNKNOWN_CMD;
        break;
    }

    if (err == FRAME_ERR_NONE) {
        SmartDeviceState_t st = smart_device_get_state();
        send_ack_frame(seq);
        uart1_debug_printf("[OK] CMD=0x%02X(%s) SEQ=%u | R=0x%02X PWM=%u%% SERVO=%u | pHead=%u pTail=%u\r\n",
                           f->cmd, frame_cmd_name(f->cmd), seq,
                           st.relay_mask, st.pwm_duty, st.servo_angle,
                           cb_head_offset(&g_uart2_rx_cb),
                           cb_tail_offset(&g_uart2_rx_cb));
    } else {
        send_nack_frame(seq, err);
        uart1_debug_printf("[ERR] CMD=0x%02X SEQ=%u err=0x%02X(%s)\r\n",
                           f->cmd, seq, err, frame_err_name(err));
    }
}

void App_MCU2_Init(void)
{
    frame_parser_init(&s_frame_parser);
    uart1_debug_init(STM32_UART1_BAUD);
    smart_device_init();
    uart2_hw_init(STM32_UART2_BAUD);

    uart1_debug_printf("\r\n=== MCU2 STM32F103RCT6 Smart Device Controller ===\r\n");
    uart1_debug_printf("USART2 @ 0x40004400 | PCLK1=%lu Hz | BRR=0x%04lX (%lu bps)\r\n",
                       (unsigned long)stm32_get_pclk1_hz(),
                       (unsigned long)USART2->BRR,
                       (unsigned long)STM32_UART2_BAUD);
    uart1_debug_printf("SRAM CircularBuffer @ %p (pHead=%p, pTail=%p, size=%u)\r\n",
                       (void *)g_uart2_rx_cb.buffer,
                       (void *)g_uart2_rx_cb.pHead,
                       (void *)g_uart2_rx_cb.pTail,
                       (unsigned)CB_BUFFER_SIZE);
}

void App_MCU2_Loop(void)
{
    UartFrame_t frame;

    /* Check CircularBuffer condition: pHead != pTail */
    while (cb_has_data(&g_uart2_rx_cb)) {
        uint8_t byte = 0U;
        if (!cb_pop(&g_uart2_rx_cb, &byte)) {
            break;
        }

        FrameParseResult_t res = frame_parser_feed_byte(&s_frame_parser, byte,
                                                        HAL_GetTick(), &frame);
        if (res == FP_PARSE_OK) {
            execute_frame_command(&frame);
        } else if (res != FP_PARSE_NONE) {
            uint8_t seq = (frame.dl >= 1U) ? frame.data[0] : 0U;
            uint8_t err = FRAME_ERR_CRC;
            if (res == FP_PARSE_ERR_LEN) {
                err = FRAME_ERR_LEN;
            } else if (res == FP_PARSE_ERR_TRAILER) {
                err = FRAME_ERR_TRAILER;
            }
            send_nack_frame(seq, err);
            uart1_debug_printf("[FRAME ERR] res=%d (%s) rx_crc=0x%04X calc_crc=0x%04X -> NACK\r\n",
                               (int)res, frame_err_name(err),
                               frame.crc_received, frame.crc_calculated);
        }
    }

    if (frame_parser_check_timeout(&s_frame_parser, HAL_GetTick()) == FP_PARSE_ERR_TIMEOUT) {
        uart1_debug_printf("[FRAME TIMEOUT] Reset FSM to WAIT_H1\r\n");
    }
}
