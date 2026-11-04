/**
 * @file  bsp_motor.c
 * @brief 两路直流电机驱动（DRV8871，PH/EN）
 */
#include "bsp_motor.h"
#include "app_config.h"

#if BSP_STUB_MOTION
/* ---------- 串口联调版：无电机，空操作 ---------- */
void bsp_motor_init(void) {}
void bsp_motor_set(uint8_t idx, int16_t permille) { (void)idx; (void)permille; }
void bsp_motor_stop(uint8_t idx) { (void)idx; }
void bsp_motor_stop_all(void) {}

#else /* ---------- 完整版 ---------- */
#include "stm32f4xx_hal.h"

#ifndef BSP_MOTOR_TIM
#define BSP_MOTOR_TIM htim1
#endif

extern TIM_HandleTypeDef BSP_MOTOR_TIM;

#define MOTOR_ARR 11199u          /* 168 MHz / (11199+1) ≈ 15 kHz */

/* 方向脚：M1 → PA9，M2 → PG12 */
#define DIR1_PORT GPIOA
#define DIR1_PIN  GPIO_PIN_9
#define DIR2_PORT GPIOG
#define DIR2_PIN  GPIO_PIN_12

void bsp_motor_init(void)
{
    (void)HAL_TIM_PWM_Start(&BSP_MOTOR_TIM, TIM_CHANNEL_1);
    (void)HAL_TIM_PWM_Start(&BSP_MOTOR_TIM, TIM_CHANNEL_3);

    /* 上电先全停 */
    bsp_motor_stop_all();

    HAL_GPIO_WritePin(DIR1_PORT, DIR1_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DIR2_PORT, DIR2_PIN, GPIO_PIN_RESET);
}

void bsp_motor_set(uint8_t idx, int16_t permille)
{
    if (permille > 1000)  permille = 1000;
    if (permille < -1000) permille = -1000;

    uint32_t mag = (uint32_t)((permille >= 0) ? permille : -permille);
    uint32_t ccr = (uint32_t)(((uint64_t)mag * MOTOR_ARR) / 1000u);
    uint8_t  rev = (uint8_t)(permille < 0);

    if (idx == 2) {
        HAL_GPIO_WritePin(DIR2_PORT, DIR2_PIN, rev ? GPIO_PIN_SET : GPIO_PIN_RESET);
        __HAL_TIM_SET_COMPARE(&BSP_MOTOR_TIM, TIM_CHANNEL_3, ccr);
    } else {
        HAL_GPIO_WritePin(DIR1_PORT, DIR1_PIN, rev ? GPIO_PIN_SET : GPIO_PIN_RESET);
        __HAL_TIM_SET_COMPARE(&BSP_MOTOR_TIM, TIM_CHANNEL_1, ccr);
    }
}

void bsp_motor_stop(uint8_t idx)
{
    bsp_motor_set(idx, 0);
}

void bsp_motor_stop_all(void)
{
    __HAL_TIM_SET_COMPARE(&BSP_MOTOR_TIM, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(&BSP_MOTOR_TIM, TIM_CHANNEL_3, 0);
}
#endif /* BSP_STUB_MOTION */
