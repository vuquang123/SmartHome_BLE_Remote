#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "circular_buffer.h"
#include "uart_frame_protocol.h"
#include "board_pins.h"
#include "uart_hw_stm32.h"
#include "smart_device_stm32.h"
#include "app_mcu2.h"

/* ---------------- STM32 Mock Hardware Implementation ---------------- */
GPIO_TypeDef mock_gpioa, mock_gpiob, mock_gpioc, mock_gpiod;
USART_TypeDef mock_usart1, mock_usart2;
RCC_TypeDef mock_rcc;
TIM_TypeDef mock_tim3, mock_tim4;
uint32_t SystemCoreClock = 72000000UL;

static uint32_t s_mock_tick_ms = 0U;
static uint8_t s_mock_tx_capture[128];
static size_t s_mock_tx_len = 0U;

void NVIC_SetPriority(IRQn_Type IRQn, uint32_t priority)
{
    (void)IRQn;
    (void)priority;
}

void NVIC_EnableIRQ(IRQn_Type IRQn)
{
    (void)IRQn;
}

uint32_t HAL_GetTick(void)
{
    return s_mock_tick_ms;
}

void mock_stm32_on_usart2_tx(uint8_t byte)
{
    if (s_mock_tx_len < sizeof(s_mock_tx_capture)) {
        s_mock_tx_capture[s_mock_tx_len++] = byte;
    }
}

static void reset_mock_stm32_hw(void)
{
    memset(&mock_gpioa, 0, sizeof(mock_gpioa));
    memset(&mock_gpiob, 0, sizeof(mock_gpiob));
    memset(&mock_gpioc, 0, sizeof(mock_gpioc));
    memset(&mock_gpiod, 0, sizeof(mock_gpiod));
    memset(&mock_usart1, 0, sizeof(mock_usart1));
    memset(&mock_usart2, 0, sizeof(mock_usart2));
    memset(&mock_rcc, 0, sizeof(mock_rcc));
    memset(&mock_tim3, 0, sizeof(mock_tim3));
    memset(&mock_tim4, 0, sizeof(mock_tim4));

    /* Simulate 72 MHz HCLK, 36 MHz APB1 (PPRE1 = /2 -> bit 10 = 1), 72 MHz APB2 */
    SystemCoreClock = 72000000UL;
    mock_rcc.CFGR = (0x4UL << 8);
    mock_usart1.SR = USART_SR_TXE | USART_SR_TC;
    mock_usart2.SR = USART_SR_TXE | USART_SR_TC;
    s_mock_tick_ms = 100U;
    s_mock_tx_len = 0U;
}

static void inject_usart2_rx_byte(uint8_t byte)
{
    mock_usart2.DR = byte;
    mock_usart2.SR = USART_SR_RXNE | USART_SR_TXE | USART_SR_TC;
    USART2_IRQHandler();
    mock_usart2.SR = USART_SR_TXE | USART_SR_TC;
}

/* ---------------- Unit Test Cases ---------------- */

static void test_circular_buffer(void)
{
    CircularBuffer_t cb;
    cb_init(&cb);

    assert(cb.pHead == cb.buffer);
    assert(cb.pTail == cb.buffer);
    assert(!cb_has_data(&cb));
    assert(cb_available(&cb) == 0U);

    /* Fill to max capacity (CB_BUFFER_SIZE - 1) */
    for (uint16_t i = 0; i < (CB_BUFFER_SIZE - 1U); i++) {
        assert(cb_push_isr(&cb, (uint8_t)(i & 0xFFU)));
    }
    assert(cb_has_data(&cb));
    assert(cb_is_full(&cb));
    assert(cb_available(&cb) == (CB_BUFFER_SIZE - 1U));

    /* Next push must overflow safely without corrupting tail */
    assert(!cb_push_isr(&cb, 0x99U));
    assert(cb.overflow_count == 1U);

    /* Pop half and push again to verify pointer wrap-around across pEnd */
    for (uint16_t i = 0; i < 128U; i++) {
        uint8_t b = 0U;
        assert(cb_pop(&cb, &b));
        assert(b == (uint8_t)(i & 0xFFU));
    }
    for (uint16_t i = 0; i < 128U; i++) {
        assert(cb_push_isr(&cb, (uint8_t)((i + 200U) & 0xFFU)));
    }
    assert(cb_available(&cb) == (CB_BUFFER_SIZE - 1U));

    /* Drain remaining and verify empty state (pHead == pTail) */
    uint8_t out = 0U;
    uint16_t count = 0U;
    while (cb_has_data(&cb)) {
        assert(cb_pop(&cb, &out));
        count++;
    }
    assert(count == (CB_BUFFER_SIZE - 1U));
    assert(cb.pHead == cb.pTail);
    assert(!cb_pop(&cb, &out));

    /* 10,000-byte streaming stress test */
    for (uint32_t i = 0; i < 10000UL; i++) {
        uint8_t expected = (uint8_t)((i * 7UL) & 0xFFUL);
        assert(cb_push_isr(&cb, expected));
        assert(cb_has_data(&cb));
        assert(cb_pop(&cb, &out));
        assert(out == expected);
    }
    assert(cb.pHead == cb.pTail);
    printf("[PASS] test_circular_buffer\n");
}

static void test_uart_frame_protocol(void)
{
    /* 1. Standard CRC-16/CCITT-FALSE vector */
    const uint8_t check_vec[] = "123456789";
    assert(frame_crc16_ccitt(check_vec, 9U) == 0x29B1U);

    /* 2. ADI Fig.13 frame layout verification */
    const uint8_t payload[3] = { 0x05U, 0x01U, 0x01U };
    uint8_t wire[FRAME_MAX_WIRE_LEN];
    size_t len = frame_build(CMD_SET_RELAY, payload, 3U, wire, sizeof(wire));
    assert(len == 11U);
    assert(wire[0] == 0xABU && wire[1] == 0xCDU);
    assert(wire[2] == CMD_SET_RELAY && wire[3] == 3U);
    assert(wire[4] == 0x05U && wire[5] == 0x01U && wire[6] == 0x01U);
    assert(wire[7] == 0xE1U && wire[8] == 0xE2U);

    /* 3. Prefix noise + 0xAB 0xAB 0xCD header resync test */
    FrameParser_t parser;
    UartFrame_t rx_frame;
    frame_parser_init(&parser);

    const uint8_t noisy_prefix[] = { 0x00U, 0xFFU, 0xABU, 0x12U, 0xABU };
    for (size_t i = 0; i < sizeof(noisy_prefix); i++) {
        assert(frame_parser_feed_byte(&parser, noisy_prefix[i], 10U, &rx_frame) == FP_PARSE_NONE);
    }
    for (size_t i = 0; i < len; i++) {
        FrameParseResult_t r = frame_parser_feed_byte(&parser, wire[i], 11U, &rx_frame);
        if (i + 1U < len) {
            assert(r == FP_PARSE_NONE);
        } else {
            assert(r == FP_PARSE_OK);
        }
    }
    assert(rx_frame.cmd == CMD_SET_RELAY);
    assert(rx_frame.dl == 3U);
    assert(memcmp(rx_frame.data, payload, 3U) == 0);
    assert(rx_frame.crc_received == rx_frame.crc_calculated);

    /* 4. Single-bit CRC error detection */
    uint8_t corrupt[FRAME_MAX_WIRE_LEN];
    memcpy(corrupt, wire, len);
    corrupt[5] ^= 0x01U;
    FrameParseResult_t last = FP_PARSE_NONE;
    for (size_t i = 0; i < len; i++) {
        last = frame_parser_feed_byte(&parser, corrupt[i], 20U, &rx_frame);
    }
    assert(last == FP_PARSE_ERR_CRC);
    assert(rx_frame.data[0] == 0x05U);
    assert(parser.crc_errors == 1U);

    /* 5. Bad Trailer error detection */
    memcpy(corrupt, wire, len);
    corrupt[7] = 0x99U; /* Corrupt T1 */
    last = FP_PARSE_NONE;
    for (size_t i = 0; i < len; i++) {
        last = frame_parser_feed_byte(&parser, corrupt[i], 30U, &rx_frame);
        if (last != FP_PARSE_NONE) {
            break;
        }
    }
    assert(last == FP_PARSE_ERR_TRAILER);
    assert(parser.trailer_errors == 1U);

    /* 6. Oversized DL (> FRAME_MAX_DATA_LEN) detection */
    const uint8_t bad_len_hdr[] = { 0xABU, 0xCDU, CMD_SET_RELAY, 99U };
    for (size_t i = 0; i < sizeof(bad_len_hdr); i++) {
        last = frame_parser_feed_byte(&parser, bad_len_hdr[i], 40U, &rx_frame);
    }
    assert(last == FP_PARSE_ERR_LEN);
    assert(parser.len_errors == 1U);

    /* 7. Inter-byte timeout reset (50 ms) */
    assert(frame_parser_feed_byte(&parser, 0xABU, 100U, &rx_frame) == FP_PARSE_NONE);
    assert(frame_parser_feed_byte(&parser, 0xCDU, 101U, &rx_frame) == FP_PARSE_NONE);
    assert(frame_parser_check_timeout(&parser, 149U) == FP_PARSE_NONE);
    assert(frame_parser_check_timeout(&parser, 151U) == FP_PARSE_ERR_TIMEOUT);
    assert(parser.state == FP_STATE_WAIT_H1);

    printf("[PASS] test_uart_frame_protocol\n");
}

static void send_and_process_frame_on_stm32(uint8_t cmd, const uint8_t *data, uint8_t dl,
                                            bool corrupt_crc)
{
    uint8_t wire[FRAME_MAX_WIRE_LEN];
    size_t len = frame_build(cmd, data, dl, wire, sizeof(wire));
    assert(len > 0U);
    if (corrupt_crc) {
        wire[len - 1U] ^= 0xFFU;
    }

    s_mock_tx_len = 0U;
    for (size_t i = 0; i < len; i++) {
        inject_usart2_rx_byte(wire[i]);
    }
    assert(cb_has_data(&g_uart2_rx_cb));
    App_MCU2_Loop();
    assert(!cb_has_data(&g_uart2_rx_cb));
}

static void decode_single_tx_reply(UartFrame_t *out_reply)
{
    FrameParser_t esp_parser;
    frame_parser_init(&esp_parser);
    FrameParseResult_t res = FP_PARSE_NONE;
    for (size_t i = 0; i < s_mock_tx_len; i++) {
        res = frame_parser_feed_byte(&esp_parser, s_mock_tx_capture[i], 200U, out_reply);
    }
    assert(res == FP_PARSE_OK);
}

static void test_stm32_end_to_end_mock(void)
{
    reset_mock_stm32_hw();
    App_MCU2_Init();

    /* Verify BRR for PCLK1 = 36 MHz, 115200 bps -> (36000000 + 57600) / 115200 = 313 */
    assert(stm32_get_pclk1_hz() == 36000000UL);
    assert(USART2->BRR == 313UL);

    /* 1. Send valid Relay 1 ON frame via USART2_IRQHandler -> CircularBuffer -> App_MCU2_Loop */
    const uint8_t r1_on[3] = { 0x01U, 0x01U, 0x01U };
    send_and_process_frame_on_stm32(CMD_SET_RELAY, r1_on, 3U, false);

    UartFrame_t reply;
    decode_single_tx_reply(&reply);
    assert(reply.cmd == CMD_ACK);
    assert(reply.dl == 5U);
    assert(reply.data[0] == 0x01U);
    assert(reply.data[1] == FRAME_ERR_NONE);
    assert(reply.data[2] == 0x01U); /* relay_mask bit 0 set */
    assert(smart_device_get_state().relay_mask == 0x01U);

    /* 2. Send PWM 50% + Servo 90 deg */
    const uint8_t pwm_50[3] = { 0x02U, 0x01U, 50U };
    send_and_process_frame_on_stm32(CMD_SET_PWM, pwm_50, 3U, false);
    decode_single_tx_reply(&reply);
    assert(reply.cmd == CMD_ACK && reply.data[3] == 50U);
    assert(TIM3->CCR3 == 500UL);

    const uint8_t servo_90[2] = { 0x03U, 90U };
    send_and_process_frame_on_stm32(CMD_SET_SERVO, servo_90, 2U, false);
    decode_single_tx_reply(&reply);
    assert(reply.cmd == CMD_ACK && reply.data[4] == 90U);
    assert(TIM4->CCR1 == 1500UL);

    /* 3. Simulate corrupted CRC -> STM32 must send CMD_NACK with FRAME_ERR_CRC */
    const uint8_t get_st[1] = { 0x04U };
    send_and_process_frame_on_stm32(CMD_GET_STATUS, get_st, 1U, true);
    decode_single_tx_reply(&reply);
    assert(reply.cmd == CMD_NACK);
    assert(reply.dl == 2U);
    assert(reply.data[0] == 0x04U);
    assert(reply.data[1] == FRAME_ERR_CRC);

    printf("[PASS] test_stm32_end_to_end_mock\n");
}

int main(void)
{
    test_circular_buffer();
    test_uart_frame_protocol();
    test_stm32_end_to_end_mock();
    printf("\nALL TESTS PASSED\n");
    return 0;
}
