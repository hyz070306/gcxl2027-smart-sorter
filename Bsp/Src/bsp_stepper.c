/**
 * @file  bsp_stepper.c
 * @brief Z 轴步进驱动（TIM8_CH1 出脉冲 + 更新中断计数）
 */
#include "bsp_stepper.h"
#include "app_config.h"

#if BSP_STUB_MOTION
/* ---------- 串口联调版：无步进，空操作 ---------- */
void bsp_stepper_init(void) {}
void bsp_stepper_enable(uint8_t en) { (void)en; }
void bsp_stepper_move(int32_t steps, uint16_t freq_hz) { (void)steps; (void)freq_hz; }
uint8_t bsp_stepper_busy(void) { return 0; }
void bsp_stepper_stop(void) {}
void bsp_stepper_irq_handler(void) {}

#else /* ---------- 完整版 ---------- */
#include "stm32f4xx_hal.h"

#ifndef BSP_STEPPER_TIM
#define BSP_STEPPER_TIM htim8
#endif

extern TIM_HandleTypeDef BSP_STEPPER_TIM;

#define DIR_PORT  GPIOE
#define DIR_PIN   GPIO_PIN_1
#define EN_PORT   GPIOE
#define EN_PIN    GPIO_PIN_0

static volatile int32_t s_remain;      /* 还要发多少个脉冲 */
static volatile uint8_t s_busy;

void bsp_stepper_init(void)
{
    bsp_stepper_enable(0);
    HAL_GPIO_WritePin(DIR_PORT, DIR_PIN, GPIO_PIN_RESET);

    /* 先不启动通道，等 move() 再开 */
    __HAL_TIM_SET_COMPARE(&BSP_STEPPER_TIM, TIM_CHANNEL_1, 0);
}

void bsp_stepper_enable(uint8_t en)
{
    /* nEN 低有效；默认高=禁用 */
    HAL_GPIO_WritePin(EN_PORT, EN_PIN, en ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

void bsp_stepper_move(int32_t steps, uint16_t freq_hz)
{
    if (steps == 0 || freq_hz == 0) return;
    if (freq_hz < 100)   freq_hz = 100;
    if (freq_hz > 20000) freq_hz = 20000;

    HAL_GPIO_WritePin(DIR_PORT, DIR_PIN,
                      (steps < 0) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    int32_t n = (steps < 0) ? -steps : steps;
    s_remain = n;
    s_busy = 1;

    /* 1 MHz 计数：ARR = 1e6/freq - 1；占空比 50% */
    uint32_t arr = (1000000u / (uint32_t)freq_hz);
    if (arr < 2u) arr = 2u;
    arr -= 1u;

    __HAL_TIM_SET_AUTORELOAD(&BSP_STEPPER_TIM, arr);
    __HAL_TIM_SET_COMPARE(&BSP_STEPPER_TIM, TIM_CHANNEL_1, arr / 2u);

    __HAL_TIM_SET_COUNTER(&BSP_STEPPER_TIM, 0);
    (void)HAL_TIM_PWM_Start(&BSP_STEPPER_TIM, TIM_CHANNEL_1);
    __HAL_TIM_ENABLE_IT(&BSP_STEPPER_TIM, TIM_IT_UPDATE);
}

uint8_t bsp_stepper_busy(void)
{
    return s_busy;
}

void bsp_stepper_stop(void)
{
    __HAL_TIM_DISABLE_IT(&BSP_STEPPER_TIM, TIM_IT_UPDATE);
    (void)HAL_TIM_PWM_Stop(&BSP_STEPPER_TIM, TIM_CHANNEL_1);
    s_remain = 0;
    s_busy = 0;
}

void bsp_stepper_irq_handler(void)
{
    if (s_remain > 0) {
        s_remain--;
        if (s_remain == 0) {
            (void)HAL_TIM_PWM_Stop(&BSP_STEPPER_TIM, TIM_CHANNEL_1);
            __HAL_TIM_DISABLE_IT(&BSP_STEPPER_TIM, TIM_IT_UPDATE);
            s_busy = 0;
        }
    }
}

/* HAL 更新中断回调：TIM8 每溢出一次 = 发完一个脉冲，在这里递减计数。
   （系统时基是 SysTick，不会和这个回调冲突。） */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == &BSP_STEPPER_TIM) {
        bsp_stepper_irq_handler();
    }
}
#endif /* BSP_STUB_MOTION */
