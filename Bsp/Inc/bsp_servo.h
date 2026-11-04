/**
 * @file  bsp_servo.h
 * @brief 双舵机（板载舵机接口：PD12 = TIM4_CH1，PD13 = TIM4_CH2）
 *
 * CubeMX 配置要求：TIM4 PSC=83（1 MHz 计数）、ARR=19999 → 20 ms 周期，
 * 于是 CCR 的值直接就是脉宽微秒数。
 * 电源必须来自 UBEC 6V，不能取板载 5V。
 */
#ifndef BSP_SERVO_H
#define BSP_SERVO_H

#include <stdint.h>

void bsp_servo_init(void);

/* idx: 1 或 2；pulse_us: 500..2500（1500 = 中位） */
void bsp_servo_set(uint8_t idx, uint16_t pulse_us);

#endif /* BSP_SERVO_H */
