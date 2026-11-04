/**
 * @file  bsp_sensor.h
 * @brief 传感器与安全输入：限位、夹取确认、入盒检测、电池电压、启动按键
 *
 * 引脚以野火板可用的普通 IO 为准；若改用板载 12 路隔离输入，
 * 只需改 bsp_sensor.c 里的读取实现，接口不变。
 */
#ifndef BSP_SENSOR_H
#define BSP_SENSOR_H

#include <stdint.h>

void     bsp_sensor_init(void);

uint8_t  bsp_sensor_start_pressed(void);   /* 一键启动：带 20 ms 消抖，返回"本次按下" */
uint8_t  bsp_sensor_limit_home(void);      /* 1 = 原点限位触发（常闭需取反） */
uint8_t  bsp_sensor_limit_end(void);
uint8_t  bsp_sensor_grip_ok(void);         /* 夹取确认 */
uint8_t  bsp_sensor_drop_ok(void);         /* 入盒确认 */

uint16_t bsp_sensor_batt_mv(void);         /* 电池电压（mV），已按分压比还原 */
uint8_t  bsp_sensor_batt_ok(void);         /* 高于 BATT_MIN_MV 返回 1 */

/* 联调后门（BSP_STUB_MOTION=1 时有效）：视觉口收到 "START\n" 时置位，
 * 等效于按下一键启动键。完整版编译时此函数仍在，但没人调用。 */
void bsp_sensor_inject_start(void);

#endif /* BSP_SENSOR_H */
