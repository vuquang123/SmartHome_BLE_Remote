#include "uart_hw_stm32.h"

#include <stdarg.h>
#include <stdio.h>

CircularBuffer_t g_uart2_rx_cb;
volatile uint32_t g_uart2_hw_err_count = 0U;

static uint32_t decode_apb_prescaler(uint32_t ppre_bits)
{
    if ((ppre_bits & 0x4U) == 0U) {
        return 1U;
    }
    return 1UL << ((ppre_bits & 0x3U) + 1U);
}

static uint32_t get_hclk_hz(void)
{
    static const uint8_t k_ahb_shift[16] = {
        0, 0, 0, 0, 0, 0, 0, 0,
        1, 2, 3, 4, 6, 7, 8, 9
    };
    uint32_t hpre = (RCC->CFGR >> 4) & 0xFU;
    return SystemCoreClock >> k_ahb_shift[hpre];
}

uint32_t stm32_get_pclk1_hz(void)
{
    uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7U;
    return get_hclk_hz() / decode_apb_prescaler(ppre1);
}

uint32_t stm32_get_pclk2_hz(void)
{
    uint32_t ppre2 = (RCC->CFGR >> 11) & 0x7U;
    return get_hclk_hz() / decode_apb_prescaler(ppre2);
}

uint32_t stm32_get_tim_apb1_hz(void)
{
    uint32_t pclk1 = stm32_get_pclk1_hz();
    uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7U;
    /* Per STM32F1 Reference Manual (RM0008): timer clock = 2x PCLK1 if PPRE1 != 1 */
    return ((ppre1 & 0x4U) != 0U) ? (2U * pclk1) : pclk1;
}

void uart2_hw_init(uint32_t baud)
{
    cb_init(&g_uart2_rx_cb);
    g_uart2_hw_err_count = 0U;

    /* 1. Enable GPIOA, AFIO, and USART2 clocks */
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    /*
     * 2. Configure PA2 (USART2_TX) as Alternate Function Push-Pull 50 MHz (0xB)
     *    Configure PA3 (USART2_RX) as Input with Pull-Up (0x8, ODR bit 3 = 1)
     */
    GPIOA->CRL &= ~((0xFUL << (2U * 4U)) | (0xFUL << (3U * 4U)));
    GPIOA->CRL |= (0xBUL << (2U * 4U)) | (0x8UL << (3U * 4U));
    GPIOA->BSRR = (1UL << 3);

    /* 3. Disable USART2 before programming BRR / CR registers */
    USART2->CR1 = 0U;
    USART2->CR2 = 0U; /* 1 Stop bit, 8N1 */
    USART2->CR3 = 0U; /* No hardware flow control */

    /* 4. Calculate BRR from APB1 peripheral clock (PCLK1) */
    uint32_t pclk1 = stm32_get_pclk1_hz();
    USART2->BRR = (pclk1 + (baud / 2U)) / baud;

    /* 5. Enable USART2, TX, RX, and RXNE interrupt */
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;

    /* 6. Enable USART2 interrupt in NVIC */
    NVIC_SetPriority(USART2_IRQn, 1U);
    NVIC_EnableIRQ(USART2_IRQn);
}

void uart2_hw_send_bytes(const uint8_t *buf, size_t len)
{
    if (buf == NULL || len == 0U) {
        return;
    }

    for (size_t i = 0; i < len; i++) {
        while ((USART2->SR & USART_SR_TXE) == 0U) {
        }
        USART2->DR = buf[i];
#ifdef UNIT_TEST_HOST
        mock_stm32_on_usart2_tx(buf[i]);
#endif
    }

    while ((USART2->SR & USART_SR_TC) == 0U) {
    }
}

void USART2_IRQHandler(void)
{
    uint32_t sr = USART2->SR;

    /*
     * Reading SR followed by DR clears RXNE as well as ORE/FE/NE/PE flags
     * on STM32F1xx so an overrun error never locks the CPU in an IRQ storm.
     */
    if ((sr & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)) != 0U) {
        uint8_t byte = (uint8_t)(USART2->DR & 0xFFU);

        if ((sr & (USART_SR_FE | USART_SR_NE | USART_SR_PE)) != 0U) {
            g_uart2_hw_err_count++;
        } else if ((sr & USART_SR_RXNE) != 0U) {
            (void)cb_push_isr(&g_uart2_rx_cb, byte);
        }
    }
}

void uart1_debug_init(uint32_t baud)
{
    /* Enable GPIOA, AFIO, and USART1 clocks */
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_USART1EN;

    /* PA9 (USART1_TX) AF Push-Pull 50 MHz (0xB), PA10 (USART1_RX) Input Pull-Up (0x8) */
    GPIOA->CRH &= ~((0xFUL << ((9U - 8U) * 4U)) | (0xFUL << ((10U - 8U) * 4U)));
    GPIOA->CRH |= (0xBUL << ((9U - 8U) * 4U)) | (0x8UL << ((10U - 8U) * 4U));
    GPIOA->BSRR = (1UL << 10);

    USART1->CR1 = 0U;
    USART1->CR2 = 0U;
    USART1->CR3 = 0U;

    uint32_t pclk2 = stm32_get_pclk2_hz();
    USART1->BRR = (pclk2 + (baud / 2U)) / baud;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

void uart1_debug_printf(const char *fmt, ...)
{
    char buf[192];
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (len <= 0) {
        return;
    }
    if ((size_t)len >= sizeof(buf)) {
        len = (int)(sizeof(buf) - 1U);
    }

    for (int i = 0; i < len; i++) {
        while ((USART1->SR & USART_SR_TXE) == 0U) {
        }
        USART1->DR = (uint8_t)buf[i];
    }
}
