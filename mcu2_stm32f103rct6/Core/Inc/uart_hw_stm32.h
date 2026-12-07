#ifndef UART_HW_STM32_H
#define UART_HW_STM32_H

#include <stddef.h>
#include <stdint.h>
#include "board_pins.h"
#include "circular_buffer.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Global SRAM Circular Buffer for USART2 RX.
 * Inspect &g_uart2_rx_cb, pHead, and pTail in STM32CubeIDE Live Expressions
 * to verify allocation in internal SRAM (0x2000xxxx).
 */
extern CircularBuffer_t g_uart2_rx_cb;
extern volatile uint32_t g_uart2_hw_err_count;

/**
 * @brief Query current APB1 / APB2 peripheral clocks from RCC->CFGR.
 */
uint32_t stm32_get_pclk1_hz(void);
uint32_t stm32_get_pclk2_hz(void);
uint32_t stm32_get_tim_apb1_hz(void);

/**
 * @brief Configure USART2 (0x40004400, PA2/PA3) directly via CMSIS registers
 *        with RXNE hardware interrupt enabled in NVIC.
 */
void uart2_hw_init(uint32_t baud);

/**
 * @brief Transmit raw bytes over USART2 (polling TXE / TC).
 */
void uart2_hw_send_bytes(const uint8_t *buf, size_t len);

/**
 * @brief USART2 hardware interrupt service routine (pushes RX byte into g_uart2_rx_cb).
 */
void USART2_IRQHandler(void);

/**
 * @brief Configure USART1 (0x40013800, PA9/PA10) for PC debug console output.
 */
void uart1_debug_init(uint32_t baud);

/**
 * @brief Print formatted debug line to USART1.
 */
void uart1_debug_printf(const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* UART_HW_STM32_H */
