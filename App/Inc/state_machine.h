/**
 * @file  state_machine.h
 * @brief 整机状态机（纯 C，不依赖 HAL，PC 可单测）
 *
 * 设计原则（对应赛规）：
 *  1. 严格串行：一件没显示完不动下一件；
 *  2. 每个状态都有硬超时，任何时刻都不能出现 15 s 无动作；
 *  3. 视觉决定箱号，box_map只登记和校验，不独立分配；
 *  4. 混装 0 分 → 宁可不抓，也不猜盒。
 *
 * 回零与视觉握手均完成后待机。一键启动后先确认 BEGIN。
 */
#ifndef STATE_MACHINE_H
#define STATE_MACHINE_H

#include <stdint.h>
#include "app_config.h"
#include "box_map.h"
#include "comm_types.h"

typedef enum {
    SM_BOOT = 0,     /* 上电自检 */
    SM_HOME,         /* 回零 */
    SM_WAIT_VISION,  /* 回零完成，等视觉握手 */
    SM_READY,        /* 待机，等一键启动 */
    SM_BEGIN,        /* 等 BEGIN 确认 */
    SM_SCAN,         /* 发 SCAN */
    SM_WAIT_RESULT,  /* 等顶视 RESULT2 */
    SM_RELEASE,      /* 顶视拒绝，等待 RELEASED */
    SM_PICK,         /* 抓取 */
    SM_PLACE,        /* 搬运到盒 + 投放 */
    SM_VERIFY,       /* 等入盒确认 */
    SM_DISPLAY,      /* 等 DISPLAY2 */
    SM_SHOW,         /* 屏显中，等完成回执 */
    SM_SHOWN,       /* 等视觉确认 SHOWN */
    SM_NEXT,         /* 结算本件，准备下一件 */
    SM_FAULT,        /* 故障停机 */
    SM_DONE          /* 已放置并显示本轮目标件数 */
} sm_state_t;

/* 状态机要求的动作，由 app_main 翻译成协议帧或机构指令 */
typedef enum {
    ACT_NONE = 0,
    ACT_SEND_BEGIN,
    ACT_SEND_SCAN,
    ACT_SEND_DONE_OK,
    ACT_SEND_DONE_FAIL,
    ACT_SEND_SHOWN,
    ACT_MOTION_HOME,
    ACT_MOTION_PICK,     /* 去托盘抓取，坐标见 cmd.x10/y10/yaw10 */
    ACT_MOTION_PLACE,    /* 去 cmd.box 号盒投放 */
    ACT_MOTION_SAFE,     /* 中止动作并保持夹持；安全回撤待机械实测 */
    ACT_DISPLAY_SHOW     /* 刷屏四项 */
} sm_action_t;

typedef struct {
    sm_action_t act;
    uint16_t    job;
    uint16_t    oid;
    uint8_t     box;         /* 1..6 */
    uint8_t     mark;        /* 'A'..'F' */
    int16_t     x10, y10;    /* 0.1 mm */
    int16_t     yaw10;       /* 0.1 deg */
    uint16_t    conf;        /* 0..1000 */
    uint16_t    total;       /* 成功总数 */
    uint8_t     image_id;
    char        name[VISION_NAME_CAP];
    uint8_t     reason;      /* ACT_MOTION_SAFE 时携带故障码 */
} sm_cmd_t;

typedef struct {
    sm_state_t st;
    uint32_t   st_ms;          /* 进入本状态的时间 */
    uint32_t   item_ms;        /* 本件开始时间 */
    uint32_t   last_act_ms;    /* 最近一次有效动作/有效帧 */

    uint16_t   job;
    uint16_t   oid;
    uint8_t    success;        /* 入盒且收到 SHOWN 回执的件数 */
    uint8_t    placed;         /* 已确认入盒件数，VERIFY时增加；显示失败不撤销 */
    uint32_t   rejected_events; /* 身份/阶段不符或字段错误的事件数 */
    uint8_t    retry_scan;
    uint8_t    retry_home;
    uint8_t    verify_result;   /* 0=等确认 1=确认入盒 2=失败 */
    uint8_t    vision_ready;
    uint8_t    act_sent;       /* 当前状态的动作是否已发出 */
    uint8_t    done_issued;    /* 原始 DONE 已交给 client */
    uint8_t    counted;        /* 当前job/oid已确认入盒并提交，仅new_item清零 */
    boxmap_result_t box_error; /* SM_ERR_BOX的具体原因，供日志/调试查询 */

    /* 本件视觉结果 */
    uint8_t    box;
    uint8_t    mark;
    int16_t    x10, y10, yaw10;
    uint16_t   conf;
    vision_status_t vision_status; /* 最近一次顶视结果 */
    uint8_t    release_fault;      /* 收到 RELEASED 后的停车原因，0 表示复拍 */

    box_map_t  bm;

    /* 屏显数据（来自 DISPLAY2） */
    uint8_t    image_id;
    uint16_t   display_total;
    char       name[VISION_NAME_CAP];

    uint8_t    err;            /* 最近一次故障码 */
} sm_t;

void      sm_init(sm_t *sm);
void      sm_start(sm_t *sm, uint32_t now_ms);          /* 一键启动（READY 时有效） */
sm_cmd_t  sm_tick(sm_t *sm, uint32_t now_ms);           /* 主循环 5 ms 调用 */
void      sm_on_result2(sm_t *sm, const vision_result_t *in, uint32_t now_ms);
void      sm_on_display2(sm_t *sm, const vision_display_t *in, uint32_t now_ms);
/* 异步反馈必须携带动作开始时保存的job/oid；motion另核对启动阶段。 */
void      sm_on_motion_done(sm_t *sm, uint16_t job, uint16_t oid,
                           sm_state_t phase, uint32_t now_ms);
void      sm_on_verify(sm_t *sm, uint16_t job, uint16_t oid,
                      uint8_t in_box_ok, uint32_t now_ms);
void      sm_on_vision_ready(sm_t *sm, uint32_t now_ms);
void      sm_on_begin_ack(sm_t *sm, uint16_t job, uint32_t now_ms);
void      sm_on_released(sm_t *sm, uint16_t job, uint16_t oid, uint32_t now_ms);
void      sm_on_shown_ack(sm_t *sm, uint16_t job, uint16_t oid, uint32_t now_ms);
void      sm_on_shown(sm_t *sm, uint16_t job, uint16_t oid, uint32_t now_ms);
void      sm_on_error(sm_t *sm, uint8_t reason, uint32_t now_ms);

const char *sm_state_name(sm_state_t st);

/* ---------- 故障码（进 FAULT 时写进 sm->err，随 ACT_MOTION_SAFE 上报）---------- */
#define SM_ERR_NONE        0u
#define SM_ERR_BOOT        1u   /* 上电自检失败 */
#define SM_ERR_HOME        2u   /* 回零失败 */
#define SM_ERR_SCAN        3u   /* SCAN 发不出去 */
#define SM_ERR_MOTION      4u   /* 机构动作超时 */
#define SM_ERR_VERIFY      5u   /* 入盒始终未确认 */
#define SM_ERR_DISPLAY     6u   /* 等 DISPLAY2 超时 */
#define SM_ERR_SHOW        7u   /* 屏显未完成 */
#define SM_ERR_VIEW        8u   /* 复检失败 */
#define SM_ERR_BATT        9u   /* 电池低压 */
#define SM_ERR_BOX        10u   /* 具体原因在sm->box_error；不自动找替代盒 */
#define SM_ERR_VISION      11u  /* 视觉握手、链路或会话异常 */
#define SM_ERR_COUNT       12u  /* 视觉提前结束，双方入盒数不一致 */
#define SM_ERR_IDLE       90u   /* 看门狗：长时间无动作 */
#define SM_ERR_ITEM       91u   /* 单件预算超限 */

#endif /* STATE_MACHINE_H */
