/**
 * @file  bsp_motion.h
 * @brief 机构动作封装：把"回零 / 走到某点 / 到盒子投放"变成三个非阻塞调用
 *
 * 这一层是 App 和"具体机构"之间的缓冲：App 只说"去 x,y 抓"和"去第 n 个盒放"，
 * 至于先动 X 还是先动 Y、Z 什么时候下、夹爪什么时候开，都在这里。
 *
 * 当前是开环实现（时间 × 标定速度），位置精度靠限位回零和"每 3 件回零"兜底。
 */
#ifndef BSP_MOTION_H
#define BSP_MOTION_H

#include <stdint.h>

void    bsp_motion_init(void);

void    bsp_motion_home(void);                     /* 回零（非阻塞） */
void    bsp_motion_goto(int16_t x10, int16_t y10); /* 走到平面坐标（0.1 mm） */
void    bsp_motion_drop_to_box(uint8_t box);       /* 到第 box 号盒投放 */

uint8_t bsp_motion_done(void);                     /* 1 = 空闲，动作已完成 */
void    bsp_motion_tick(uint32_t now_ms);          /* 主循环里调，驱动状态机 */
void    bsp_motion_abort(void);                    /* 立即停，用于 FAULT 自救 */

#endif /* BSP_MOTION_H */
