/**
 * @file  bsp_light.c
 * @brief 补光灯（PD14 只是栅极信号，灯电流走 12V 升压支路）
 */
#include "bsp_light.h"
#include "app_config.h"

#if BSP_STUB_MOTION
/* ---------- 串口联调版：无灯硬件，空操作 ---------- */
void bsp_light_init(void) {}
void bsp_light_set(uint8_t on) { (void)on; }
void bsp_light_on(void)  {}
void bsp_light_off(void) {}

#else /* ---------- 完整版 ---------- */
#include "stm32f4xx_hal.h"

#define LIGHT_PORT GPIOB
#define LIGHT_PIN  GPIO_PIN_12     /* TODO: 与 v2 文档 PD14 对齐，按实际接线改 */

void bsp_light_init(void)
{
    HAL_GPIO_WritePin(LIGHT_PORT, LIGHT_PIN, GPIO_PIN_RESET);
}

void bsp_light_set(uint8_t on)
{
    HAL_GPIO_WritePin(LIGHT_PORT, LIGHT_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void bsp_light_on(void)  { bsp_light_set(1); }
void bsp_light_off(void) { bsp_light_set(0); }
#endif /* BSP_STUB_MOTION */
