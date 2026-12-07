#ifndef SMART_DEVICE_STM32_H
#define SMART_DEVICE_STM32_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t relay_mask;   /* bit 0 = Relay 1, bit 1 = Relay 2 */
    uint8_t pwm_duty;     /* 0..100 % */
    uint8_t servo_angle;  /* 0..180 deg */
} SmartDeviceState_t;

/**
 * @brief Initialize Relay GPIOs (PC0/PC1 + onboard LEDs PA8/PD2),
 *        TIM3_CH3 (PB0) 1 kHz PWM, and TIM4_CH1 (PB6) 50 Hz Servo.
 */
void smart_device_init(void);

/**
 * @brief Control Relay channel (1 or 2) ON/OFF.
 */
bool smart_device_set_relay(uint8_t relay_id, bool on);

/**
 * @brief Set PWM dimmer / fan duty cycle (0..100 %) on PB0 (TIM3_CH3).
 */
bool smart_device_set_pwm(uint8_t channel, uint8_t duty_percent);

/**
 * @brief Set Servo SG90 angle (0..180 deg) on PB6 (TIM4_CH1).
 */
bool smart_device_set_servo(uint8_t angle_deg);

/**
 * @brief Turn off both relays, set PWM to 0%, and return servo to 0 deg.
 */
void smart_device_all_off(void);

/**
 * @brief Get snapshot of current smart device outputs.
 */
SmartDeviceState_t smart_device_get_state(void);

#ifdef __cplusplus
}
#endif

#endif /* SMART_DEVICE_STM32_H */
