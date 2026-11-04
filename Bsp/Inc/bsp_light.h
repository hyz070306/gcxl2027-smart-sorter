/**
 * @file  bsp_light.h
 * @brief 补光灯开关（PD14 → MOSFET 栅极，默认低=关）
 */
#ifndef BSP_LIGHT_H
#define BSP_LIGHT_H

#include <stdint.h>

void bsp_light_init(void);
void bsp_light_on(void);
void bsp_light_off(void);
void bsp_light_set(uint8_t on);

#endif /* BSP_LIGHT_H */
