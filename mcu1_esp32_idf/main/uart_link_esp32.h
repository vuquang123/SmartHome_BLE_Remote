#ifndef UART_LINK_ESP32_H
#define UART_LINK_ESP32_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP32_UART_PORT      UART_NUM_2
#define ESP32_UART_TX_PIN    17
#define ESP32_UART_RX_PIN    16
#define ESP32_UART_BAUD_RATE 115200

/**
 * @brief Initialize UART2 (GPIO17 TX, GPIO16 RX) with event-queue RX ISR,
 *        SRAM CircularBuffer_t (pHead/pTail), and ADI Fig.13 Frame Parser.
 */
esp_err_t uart_link_esp32_init(void);

/**
 * @brief Send one command frame to STM32 and wait for ACK/NACK with up to 3 retries.
 * @param inject_corrupt_first_try If true, attempt #1 prepends garbage noise and
 *        corrupts CRC_L to demonstrate NACK + automatic retransmit for defense demo.
 */
bool uart_link_send_command(uint8_t cmd, uint8_t seq, const uint8_t *params,
                            uint8_t param_len, bool inject_corrupt_first_try);

/**
 * @brief Print ESP32 SRAM CircularBuffer_t pointers (pHead/pTail) and stats.
 */
void uart_link_print_cb_status(void);

#ifdef __cplusplus
}
#endif

#endif /* UART_LINK_ESP32_H */
