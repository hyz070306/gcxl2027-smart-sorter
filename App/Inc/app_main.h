/**
 * @file  app_main.h
 * @brief 应用入口（由 Core/main.c 的三个 USER CODE 区调用）
 *
 * 集成位置：
 *   USER CODE Includes 区：  #include "app_main.h"
 *   USER CODE 2 区：         app_init();
 *   USER CODE 3 区（主循环）：app_poll();
 */
#ifndef APP_MAIN_H
#define APP_MAIN_H

void app_init(void);   /* 上电初始化：BSP → 协议自检 → 状态机 */
void app_poll(void);   /* 主循环里反复调用，内部按 5 ms 节拍调度 */

#endif /* APP_MAIN_H */
