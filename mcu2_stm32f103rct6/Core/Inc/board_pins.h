#ifndef BOARD_PINS_H
#define BOARD_PINS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef UNIT_TEST_HOST
/* Minimal STM32F103RCT6 CMSIS register shim for host C unit/integration tests */
typedef struct {
    volatile uint32_t CRL;
    volatile uint32_t CRH;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t BRR;
    volatile uint32_t LCKR;
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t SR;
    volatile uint32_t DR;
    volatile uint32_t BRR;
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t CR3;
    volatile uint32_t GTPR;
} USART_TypeDef;

typedef struct {
    volatile uint32_t CR;
    volatile uint32_t CFGR;
    volatile uint32_t CIR;
    volatile uint32_t APB2RSTR;
    volatile uint32_t APB1RSTR;
    volatile uint32_t AHBENR;
    volatile uint32_t APB2ENR;
    volatile uint32_t APB1ENR;
    volatile uint32_t BDCR;
    volatile uint32_t CSR;
} RCC_TypeDef;

typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t SMCR;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CCMR1;
    volatile uint32_t CCMR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint32_t RCR;
    volatile uint32_t CCR1;
    volatile uint32_t CCR2;
    volatile uint32_t CCR3;
    volatile uint32_t CCR4;
} TIM_TypeDef;

typedef enum {
    USART2_IRQn = 38
} IRQn_Type;

extern GPIO_TypeDef mock_gpioa, mock_gpiob, mock_gpioc, mock_gpiod;
extern USART_TypeDef mock_usart1, mock_usart2;
extern RCC_TypeDef mock_rcc;
extern TIM_TypeDef mock_tim3, mock_tim4;
extern uint32_t SystemCoreClock;

#define GPIOA  (&mock_gpioa)
#define GPIOB  (&mock_gpiob)
#define GPIOC  (&mock_gpioc)
#define GPIOD  (&mock_gpiod)
#define USART1 (&mock_usart1)
#define USART2 (&mock_usart2)
#define RCC    (&mock_rcc)
#define TIM3   (&mock_tim3)
#define TIM4   (&mock_tim4)

#define RCC_APB2ENR_IOPAEN    (1UL << 2)
#define RCC_APB2ENR_IOPBEN    (1UL << 3)
#define RCC_APB2ENR_IOPCEN    (1UL << 4)
#define RCC_APB2ENR_IOPDEN    (1UL << 5)
#define RCC_APB2ENR_AFIOEN    (1UL << 0)
#define RCC_APB2ENR_USART1EN  (1UL << 14)
#define RCC_APB1ENR_USART2EN  (1UL << 17)
#define RCC_APB1ENR_TIM3EN    (1UL << 1)
#define RCC_APB1ENR_TIM4EN    (1UL << 2)

#define RCC_CFGR_HPRE         (0xFUL << 4)
#define RCC_CFGR_PPRE1        (0x7UL << 8)
#define RCC_CFGR_PPRE2        (0x7UL << 11)
#define RCC_CFGR_PPRE1_DIV2   (0x4UL << 8)

#define USART_SR_PE           (1UL << 0)
#define USART_SR_FE           (1UL << 1)
#define USART_SR_NE           (1UL << 2)
#define USART_SR_ORE          (1UL << 3)
#define USART_SR_RXNE         (1UL << 5)
#define USART_SR_TC           (1UL << 6)
#define USART_SR_TXE          (1UL << 7)

#define USART_CR1_RE          (1UL << 2)
#define USART_CR1_TE          (1UL << 3)
#define USART_CR1_RXNEIE      (1UL << 5)
#define USART_CR1_UE          (1UL << 13)

#define TIM_CR1_CEN           (1UL << 0)
#define TIM_CR1_ARPE          (1UL << 7)
#define TIM_EGR_UG            (1UL << 0)

void NVIC_SetPriority(IRQn_Type IRQn, uint32_t priority);
void NVIC_EnableIRQ(IRQn_Type IRQn);
uint32_t HAL_GetTick(void);
void mock_stm32_on_usart2_tx(uint8_t byte);
#else
#include "stm32f1xx.h"
extern uint32_t HAL_GetTick(void);
#endif /* UNIT_TEST_HOST */

/*
 * STM32F103RCT6 Pinout Mapping (LQFP64, 48 KB SRAM @ 0x20000000-0x2000BFFF)
 *
 * USART2 (0x40004400) -> Wired link to ESP32 UART2:
 *   PA2 = USART2_TX  --> ESP32 GPIO16 (RX2)
 *   PA3 = USART2_RX  <-- ESP32 GPIO17 (TX2)
 *
 * USART1 (0x40013800) -> Debug log to PC USB-UART:
 *   PA9  = USART1_TX
 *   PA10 = USART1_RX
 *
 * Smart Home Actuators:
 *   Relay 1: PC0 (active-HIGH) + PA8 (onboard LED0, active-LOW)
 *   Relay 2: PC1 (active-HIGH) + PD2 (onboard LED1, active-LOW)
 *   PWM Dimmer / Fan (1 kHz):  PB0 (TIM3_CH3)
 *   Servo SG90 (50 Hz):        PB6 (TIM4_CH1)
 */
#define RELAY1_PORT        GPIOC
#define RELAY1_PIN         0U
#define LED0_PORT          GPIOA
#define LED0_PIN           8U

#define RELAY2_PORT        GPIOC
#define RELAY2_PIN         1U
#define LED1_PORT          GPIOD
#define LED1_PIN           2U

#define STM32_UART2_BAUD   115200UL
#define STM32_UART1_BAUD   115200UL

#ifdef __cplusplus
}
#endif

#endif /* BOARD_PINS_H */
