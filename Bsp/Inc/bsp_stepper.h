/**
 * @file  bsp_stepper.h
 * @brief Z 轴步进（板载步进口 1：PI5 = TIM8_CH1 脉冲，PE1 = DIR，PE0 = EN）
 *
 * CubeMX 配置要求：
 *   - TIM8 CH1 PWM Generation（PI5，AF3），PSC=83（1 MHz 计数），ARR 由频率决定
 *   - 打开 TIM8 更新中断（TIM8_UP_IRQn），中断里调 bsp_stepper_irq_handler()
 *   - PE0 默认高电平（= 禁用），回零前才拉低使能
 *
 * 注意：板载步进口默认"共阳极"接法，接 DRV8825 时用共阴接法，
 * 或者在软件里把脉冲极性反过来（TIM_OCPOLARITY_LOW）。
 */
#ifndef BSP_STEPPER_H
#define BSP_STEPPER_H

#include <stdint.h>

void    bsp_stepper_init(void);
void    bsp_stepper_enable(uint8_t en);          /* 1=使能（PE0 拉低） */

/* 非阻塞：走 steps 个脉冲（负数=反向），频率 freq_hz（100..20000） */
void    bsp_stepper_move(int32_t steps, uint16_t freq_hz);

uint8_t bsp_stepper_busy(void);
void    bsp_stepper_stop(void);

/* 放在 TIM8_UP_IRQHandler 里调用（每发完一个脉冲减一） */
void    bsp_stepper_irq_handler(void);

#endif /* BSP_STEPPER_H */
