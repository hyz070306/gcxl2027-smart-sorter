/**
 * @file  bsp_time.c
 * @brief 时间基准：直接用 HAL 的 1 ms SysTick
 */
#include "bsp_time.h"
#include "stm32f4xx_hal.h"

void bsp_time_init(void)
{
    /* SysTick 由 CubeMX 的 HAL_Init() 配好，1 ms 一次，无需额外设置 */
}

uint32_t bsp_now_ms(void)
{
    return HAL_GetTick();
}

int32_t bsp_elapsed_ms(uint32_t since)
{
    return (int32_t)(HAL_GetTick() - since);
}
