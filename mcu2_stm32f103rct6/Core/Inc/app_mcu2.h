#ifndef APP_MCU2_H
#define APP_MCU2_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize MCU2 (STM32F103RCT6): debug USART1, hardware-IRQ USART2,
 *        SRAM Circular Buffer, Frame Parser FSM, and Smart Device actuators.
 *        Call once before while (1) in main.c.
 */
void App_MCU2_Init(void);

/**
 * @brief Run one iteration of MCU2 main loop:
 *        check (pHead != pTail), pop bytes, parse ADI Fig.13 frames,
 *        execute smart device commands, and return ACK/NACK frames.
 *        Call repeatedly inside while (1) in main.c.
 */
void App_MCU2_Loop(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_MCU2_H */
