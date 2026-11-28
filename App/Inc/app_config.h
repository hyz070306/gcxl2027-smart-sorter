/**
 * @file  app_config.h
 * @brief 智能分拣 全局配置（纯 C，不依赖 HAL）
 *
 * 所有"现场可能要改的数字"都集中在这里，改完只需重新编译。
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---------- 版本 ---------- */
#define APP_VERSION          "0.2.0"
#define PROTO_TAG            "SORT2"     /* 与视觉约定的标识 */
#define PROTO_VERSION        SORT2_VERSION

/* ---------- 串口联调版开关 ----------
 * 1 = 不依赖电机/传感器硬件：机构动作立即完成、传感器读安全值、不碰
 *     htim1/htim4/htim8/hadc1，用于双串口（视觉+屏幕）台架联调。
 *     此时 CubeMX 只需配 USART6 + UART5（ NVIC 勾中断）。
 * 0 = 完整版：CubeMX 需按 INTEGRATE.md 第 0 步配齐 TIM/ADC/GPIO。 */
#ifndef BSP_STUB_MOTION
#define BSP_STUB_MOTION      1
#endif

/* 真屏与机构可独立联调。仅无屏台架构建可启用模拟显示。 */
#ifndef BSP_STUB_SCREEN
#define BSP_STUB_SCREEN      0
#endif

/* 1 = 无屏台架上将视觉帧和 printf 日志送到 UART5。 */
#ifndef BSP_BENCH_MIRROR
#define BSP_BENCH_MIRROR     BSP_STUB_SCREEN
#endif

#if !BSP_STUB_SCREEN && BSP_BENCH_MIRROR
#error "UART5 is reserved for the X5 screen"
#endif

/* ---------- 赛规相关 ---------- */
#define BOX_COUNT            6           /* 储物盒数量（赛规固定 6 个） */
#define BOX_CAPACITY         4           /* 每盒最多 4 件（赛规"不超过 4 个"） */
#define FEATURE_SLOTS        16          /* (颜色,形状) 特征组合最大种类 */

/* ---------- 时间预算（单位 ms）---------- */
/* 赛规：3 分钟 12 件 → 单件 15 s；再触发"15 s 无动作即终止"。
   这里留 2 s 余量，超出就必须自救，不能死等。 */
#define SINGLE_ITEM_MS       13000u      /* 单件预算 */
#define HARD_LIMIT_MS        14500u      /* 单件硬上限，超过立即 FAULT */
#define IDLE_WATCHDOG_MS     14000u      /* 距上次有效动作超过此值 → 强制自救 */

/* ---------- 各状态超时 ---------- */
#define T_HOME_MS            6000u
#define T_SCAN_TIMEOUT_MS    SORT2_SCAN_BUDGET_MS
#define T_ACTION_MS          4000u
#define T_VERIFY_MS           800u
#define T_SHOWN_MS           1500u
#define T_SCREEN_REPLY_MS     250u
#define SCAN_RETRY_MAX       1u
#define HOME_RETRY_MAX       1u

/* ---------- 通信 ---------- */
#include "protocol_config.h" /* Unique definitions now live in Config/. */

/* ---------- 主循环 ---------- */
#define APP_LOOP_MS          5u          /* 主循环周期 */

#endif /* APP_CONFIG_H */
