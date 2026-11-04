/**
 * @file  bsp_servo.c
 * @brief 双舵机驱动（TIM4 CH1/CH2 → PD12/PD13）
 */
#include "bsp_servo.h"
#include "app_config.h"

#if BSP_STUB_MOTION
/* ---------- 串口联调版：无舵机，空操作 ---------- */
void bsp_servo_init(void) {}
void bsp_servo_set(uint8_t idx, uint16_t pulse_us) { (void)idx; (void)pulse_us; }

#else /* ---------- 完整版 ---------- */
#include "stm32f4xx_hal.h"

#ifndef BSP_SERVO_TIM
#define BSP_SERVO_TIM htim4
#endif

extern TIM_HandleTypeDef BSP_SERVO_TIM;

void bsp_servo_init(void)
{
    (void)HAL_TIM_PWM_Start(&BSP_SERVO_TIM, TIM_CHANNEL_1);
    (void)HAL_TIM_PWM_Start(&BSP_SERVO_TIM, TIM_CHANNEL_2);

    /* 上电回中位，避免舵机顶着机构上电 */
    bsp_servo_set(1, 1500);
    bsp_servo_set(2, 1500);
}

void bsp_servo_set(uint8_t idx, uint16_t pulse_us)
{
    if (pulse_us < 500u)  pulse_us = 500u;
    if (pulse_us > 2500u) pulse_us = 2500u;

    uint32_t ch = (idx == 2) ? TIM_CHANNEL_2 : TIM_CHANNEL_1;
    __HAL_TIM_SET_COMPARE(&BSP_SERVO_TIM, ch, pulse_us);
}
#endif /* BSP_STUB_MOTION */
