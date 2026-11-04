/**
 * @file  bsp_motor.h
 * @brief 两路直流电机（板载有刷接口：TIM1 CH1/CH2/CH3 = PA8/PA9/PA10，SD = PG12）
 *
 * 用 DRV8871 的 PH/EN 接法：IN1 给 PWM 占空比、IN2 给方向电平。
 *   M1: PA8 = IN1(PWM/TIM1_CH1)，PA9  = IN2(DIR)
 *   M2: PA10 = IN1(PWM/TIM1_CH3)，PG12 = IN2(DIR)
 *
 * CubeMX 配置要求：TIM1 PSC=0、ARR=11199 → 15 kHz。
 * （板载电机引脚都过了光耦，官方例程也是 15 kHz，别用 20 kHz。）
 */
#ifndef BSP_MOTOR_H
#define BSP_MOTOR_H

#include <stdint.h>

void bsp_motor_init(void);

/* idx: 1 或 2；permille: -1000..1000（符号=方向，绝对值=占空比） */
void bsp_motor_set(uint8_t idx, int16_t permille);

void bsp_motor_stop(uint8_t idx);
void bsp_motor_stop_all(void);

#endif /* BSP_MOTOR_H */
