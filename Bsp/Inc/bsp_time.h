/**
 * @file  bsp_time.h
 * @brief 统一时间基准（ms）
 */
#ifndef BSP_TIME_H
#define BSP_TIME_H

#include <stdint.h>

void     bsp_time_init(void);
uint32_t bsp_now_ms(void);

/* 处理 32 位回绕的差值：since 之后过去了多少毫秒 */
int32_t  bsp_elapsed_ms(uint32_t since);

#endif /* BSP_TIME_H */
