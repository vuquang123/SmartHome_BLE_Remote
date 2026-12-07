#include "smart_device_stm32.h"
#include "board_pins.h"
#include "uart_hw_stm32.h"

static SmartDeviceState_t s_state = { 0U, 0U, 0U };

static void config_gpio_output_2mhz(GPIO_TypeDef *port, uint8_t pin)
{
    if (pin < 8U) {
        uint32_t shift = (uint32_t)pin * 4U;
        port->CRL &= ~(0xFUL << shift);
        port->CRL |= (0x2UL << shift); /* Output Push-Pull 2 MHz */
    } else {
        uint32_t shift = (uint32_t)(pin - 8U) * 4U;
        port->CRH &= ~(0xFUL << shift);
        port->CRH |= (0x2UL << shift);
    }
}

static void config_gpio_af_pp_50mhz(GPIO_TypeDef *port, uint8_t pin)
{
    if (pin < 8U) {
        uint32_t shift = (uint32_t)pin * 4U;
        port->CRL &= ~(0xFUL << shift);
        port->CRL |= (0xBUL << shift); /* Alternate Function Push-Pull 50 MHz */
    } else {
        uint32_t shift = (uint32_t)(pin - 8U) * 4U;
        port->CRH &= ~(0xFUL << shift);
        port->CRH |= (0xBUL << shift);
    }
}

static void apply_relay_outputs(void)
{
    bool r1 = (s_state.relay_mask & 0x01U) != 0U;
    bool r2 = (s_state.relay_mask & 0x02U) != 0U;

    /* External relays: active-HIGH on PC0, PC1 */
    RELAY1_PORT->BSRR = r1 ? (1UL << RELAY1_PIN) : (1UL << (RELAY1_PIN + 16U));
    RELAY2_PORT->BSRR = r2 ? (1UL << RELAY2_PIN) : (1UL << (RELAY2_PIN + 16U));

    /* Onboard LEDs on STM32F103RCT6 mini boards (PA8, PD2): active-LOW */
    LED0_PORT->BSRR = r1 ? (1UL << (LED0_PIN + 16U)) : (1UL << LED0_PIN);
    LED1_PORT->BSRR = r2 ? (1UL << (LED1_PIN + 16U)) : (1UL << LED1_PIN);
}

void smart_device_init(void)
{
    /* Enable GPIOA/B/C/D, AFIO, TIM3, TIM4 clocks */
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN |
                    RCC_APB2ENR_IOPCEN | RCC_APB2ENR_IOPDEN | RCC_APB2ENR_AFIOEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN;

    /* Relay & LED GPIOs */
    config_gpio_output_2mhz(RELAY1_PORT, RELAY1_PIN);
    config_gpio_output_2mhz(RELAY2_PORT, RELAY2_PIN);
    config_gpio_output_2mhz(LED0_PORT, LED0_PIN);
    config_gpio_output_2mhz(LED1_PORT, LED1_PIN);

    /* PWM & Servo GPIOs */
    config_gpio_af_pp_50mhz(GPIOB, 0U); /* PB0 -> TIM3_CH3 */
    config_gpio_af_pp_50mhz(GPIOB, 6U); /* PB6 -> TIM4_CH1 */

    /* 1 MHz timer tick base */
    uint32_t tim_clk = stm32_get_tim_apb1_hz();
    uint32_t psc_1mhz = (tim_clk >= 1000000UL) ? ((tim_clk / 1000000UL) - 1UL) : 0UL;

    /* TIM3_CH3: 1 kHz PWM (ARR = 999 -> 1000 ticks/ms) */
    TIM3->CR1 = 0U;
    TIM3->PSC = psc_1mhz;
    TIM3->ARR = 999U;
    TIM3->CCR3 = 0U;
    TIM3->CCMR2 &= ~(0xFFUL);
    TIM3->CCMR2 |= (0x6UL << 4) | (1UL << 3); /* OC3M = PWM1 (110b), OC3PE = 1 */
    TIM3->CCER |= (1UL << 8);                  /* CC3E = 1 */
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;

    /* TIM4_CH1: 50 Hz Servo (ARR = 19999 -> 20 ms period, 1 us/tick) */
    TIM4->CR1 = 0U;
    TIM4->PSC = psc_1mhz;
    TIM4->ARR = 19999U;
    TIM4->CCR1 = 500U;
    TIM4->CCMR1 &= ~(0xFFUL);
    TIM4->CCMR1 |= (0x6UL << 4) | (1UL << 3); /* OC1M = PWM1 (110b), OC1PE = 1 */
    TIM4->CCER |= (1UL << 0);                  /* CC1E = 1 */
    TIM4->EGR = TIM_EGR_UG;
    TIM4->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;

    smart_device_all_off();
}

bool smart_device_set_relay(uint8_t relay_id, bool on)
{
    if (relay_id == 1U) {
        if (on) {
            s_state.relay_mask |= 0x01U;
        } else {
            s_state.relay_mask &= (uint8_t)(~0x01U);
        }
    } else if (relay_id == 2U) {
        if (on) {
            s_state.relay_mask |= 0x02U;
        } else {
            s_state.relay_mask &= (uint8_t)(~0x02U);
        }
    } else {
        return false;
    }

    apply_relay_outputs();
    return true;
}

bool smart_device_set_pwm(uint8_t channel, uint8_t duty_percent)
{
    if (channel != 1U || duty_percent > 100U) {
        return false;
    }
    s_state.pwm_duty = duty_percent;
    TIM3->CCR3 = (uint32_t)duty_percent * 10UL;
    return true;
}

bool smart_device_set_servo(uint8_t angle_deg)
{
    if (angle_deg > 180U) {
        return false;
    }
    s_state.servo_angle = angle_deg;
    /* 0 deg -> 500 us, 180 deg -> 2500 us */
    TIM4->CCR1 = 500UL + (((uint32_t)angle_deg * 2000UL) / 180UL);
    return true;
}

void smart_device_all_off(void)
{
    s_state.relay_mask = 0U;
    s_state.pwm_duty = 0U;
    s_state.servo_angle = 0U;

    apply_relay_outputs();
    TIM3->CCR3 = 0U;
    TIM4->CCR1 = 500U;
}

SmartDeviceState_t smart_device_get_state(void)
{
    return s_state;
}
