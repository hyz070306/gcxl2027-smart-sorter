/**
 * @file  app_main.c
 * @brief 应用入口：把"串口字节流 / 状态机 / 机构动作 / 屏显"接起来
 *
 * 这一层是唯一同时认识 link、state_machine 和 bsp 的地方。
 * 它不含业务判断，只做搬运和翻译。
 */
#include "app_main.h"
#include "app_config.h"
#include "protocol.h"
#include "link.h"
#include "state_machine.h"
#include "display_model.h"
#include "screen_client.h"

#include "bsp_time.h"
#include "bsp_uart.h"
#include "bsp_motor.h"
#include "bsp_stepper.h"
#include "bsp_servo.h"
#include "bsp_sensor.h"
#include "bsp_light.h"
#include "bsp_motion.h"

#include <string.h>
#include <stdio.h>

/* ---------------------------------------------------------------- 内部状态 */

static sm_t      g_sm;
static link_t    g_link;
static uint32_t  g_last_poll;
static display_item_t g_disp;
#if !BSP_STUB_SCREEN
static screen_client_t g_screen;
#endif
/* Capture identity when the action starts, never when a late level is read. */
static struct {
    uint16_t job, oid;
    sm_state_t phase;
    uint8_t pending;
} g_motion;
static struct {
    uint16_t job, oid;
    uint8_t pending, saw_low, triggered;
} g_drop;
static uint16_t g_request_seq;

static void motion_context(const sm_cmd_t *c, sm_state_t phase)
{
    g_motion.job = c->job; g_motion.oid = c->oid;
    g_motion.phase = phase; g_motion.pending = 1;
}

#if BSP_STUB_MOTION
/* 联调后门：视觉口收到裸命令 "START\n" 等效于一键启动按键。
 * 在喂给 link 层之前先扫一遍原始字节，命中就抽掉，不影响协议帧。 */
static void scan_inject_start(const uint8_t *buf, uint16_t n)
{
    static char acc[8];
    static uint16_t fill;
    for (uint16_t i = 0; i < n; i++) {
        char c = (char)buf[i];
        if (c == '\n' || c == '\r') {
            if (fill == 5 && memcmp(acc, "START", 5) == 0) {
                bsp_sensor_inject_start();
#if BSP_BENCH_MIRROR
                printf("[INJECT] start\r\n");
#endif
            }
            fill = 0;
            continue;
        }
        if (fill < sizeof(acc)) {
            acc[fill++] = c;
        } else {
            fill = 0;   /* 超长行作废 */
        }
    }
}
#endif

/* 视觉口：link 通过这个函数指针发数据 */
static int vision_write(const uint8_t *buf, uint16_t len, void *user)
{
    (void)user;
#if BSP_BENCH_MIRROR
    /* 台架：把发往视觉口的协议帧镜像到屏口，USB-TTL 只接 PC12
     * 就能看到双向完整对话。接真屏前必须把 BSP_BENCH_MIRROR 置 0。 */
    (void)bsp_uart_write(bsp_uart_screen(), buf, len);
#endif
    return bsp_uart_write(bsp_uart_vision(), buf, len);
}

static const link_io_t g_vision_io = { vision_write, NULL };

#if !BSP_STUB_SCREEN
static int screen_write(const uint8_t *bytes, uint16_t length, void *user)
{
    (void)user;
    return bsp_uart_write(bsp_uart_screen(), bytes, length);
}

static void app_screen_poll(void)
{
    if (g_sm.st != SM_SHOW) return;
    screen_poll(&g_screen, bsp_now_ms());
    uint16_t job, oid;
    screen_status_t status = screen_result(&g_screen, &job, &oid);
    if (status == SCREEN_APPLIED) {
        sm_on_shown(&g_sm, job, oid, bsp_now_ms());
    } else if (status == SCREEN_TX_ERROR || status == SCREEN_REPLY_ERROR ||
               status == SCREEN_TIMEOUT) {
        sm_on_error(&g_sm, SM_ERR_SHOW, bsp_now_ms());
    }
}
#endif

/* ---------------------------------------------------------------- 帧分发 */

static void app_on_frame(const proto_frame_t *fr, void *user);

/* ---------------------------------------------------------------- 工具 */

static int field_u16(const proto_frame_t *fr, uint8_t idx, uint16_t *out)
{
    if (idx >= fr->nf) return -1;
    const char *p = fr->f[idx];
    uint32_t v = 0;
    if (*p == '\0') return -1;
    while (*p) {
        if (*p < '0' || *p > '9') return -1;
        v = v * 10u + (uint32_t)(*p - '0');
        if (v > 65535u) return -1;
        p++;
    }
    *out = (uint16_t)v;
    return 0;
}

static int field_i16(const proto_frame_t *fr, uint8_t idx, int16_t *out)
{
    if (idx >= fr->nf) return -1;
    const char *p = fr->f[idx];
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (*p == '\0') return -1;
    int32_t v = 0;
    while (*p) {
        if (*p < '0' || *p > '9') return -1;
        v = v * 10 + (*p - '0');
        if (v > (neg ? 32768 : 32767)) return -1;
        p++;
    }
    *out = (int16_t)(neg ? -v : v);
    return 0;
}

/* ---------------------------------------------------------------- 动作执行 */

static void app_exec(const sm_cmd_t *c)
{
    switch (c->act) {

    case ACT_SEND_BEGIN: {
        char job[8];
        snprintf(job, sizeof(job), "%u", (unsigned)c->job);
        const char *f[] = { job };
        g_request_seq = link_send(&g_link, 'C', "BEGIN", f, 1);
        break;
    }
    case ACT_SEND_SCAN: {
        char job[8], oid[8], tmo[8];
        snprintf(job, sizeof(job), "%u", (unsigned)c->job);
        snprintf(oid, sizeof(oid), "%u", (unsigned)c->oid);
        snprintf(tmo, sizeof(tmo), "%u", (unsigned)T_SCAN_TIMEOUT_MS);   /* 线上字段=2500，不再误发内部时限 */
        const char *f[] = { job, oid, tmo };
        g_request_seq = link_send(&g_link, 'C', "SCAN", f, 3);
        break;
    }
    case ACT_SEND_VIEW: {
        char job[8], oid[8];
        snprintf(job, sizeof(job), "%u", (unsigned)c->job);
        snprintf(oid, sizeof(oid), "%u", (unsigned)c->oid);
        const char *f[] = { job, oid };
        g_request_seq = link_send(&g_link, 'C', "VIEW", f, 2);
        break;
    }
    case ACT_SEND_DONE_OK:
    case ACT_SEND_DONE_FAIL: {
        char job[8], oid[8], box[8];
        snprintf(job, sizeof(job), "%u", (unsigned)c->job);
        snprintf(oid, sizeof(oid), "%u", (unsigned)c->oid);
        snprintf(box, sizeof(box), "%u", (unsigned)c->box);
        const char *f[] = { job, oid, box, (c->act == ACT_SEND_DONE_OK) ? "OK" : "FAIL" };
        g_request_seq = link_send(&g_link, 'C', "DONE", f, 4);
        break;
    }
    case ACT_SEND_SHOWN: {
        char job[8], oid[8];
        snprintf(job, sizeof(job), "%u", (unsigned)c->job);
        snprintf(oid, sizeof(oid), "%u", (unsigned)c->oid);
        const char *f[] = { job, oid };
        (void)link_send(&g_link, 'C', "SHOWN", f, 2);
        break;
    }

    case ACT_MOTION_HOME:
        motion_context(c, SM_HOME);
        bsp_servo_set(1, 1500);
        bsp_servo_set(2, 1500);
        bsp_motion_home();          /* 见 bsp_motor/stepper：回原点 + 清零计数 */
        break;

    case ACT_MOTION_PICK:
        motion_context(c, SM_PICK);
        bsp_motion_goto(c->x10, c->y10);   /* 开环走位（mm 已在 bsp 内换算） */
        bsp_light_on();
        break;

    case ACT_MOTION_PLACE:
        motion_context(c, SM_PLACE);
        g_drop.job = c->job; g_drop.oid = c->oid;
        g_drop.pending = 1;
        g_drop.saw_low = (uint8_t)!bsp_sensor_drop_ok();
        g_drop.triggered = 0;
        bsp_motion_drop_to_box(c->box);
        break;

    case ACT_MOTION_SAFE:
        g_motion.pending = g_drop.pending = 0;
        /* Cancel the motion scheduler too: otherwise a pending MV_DROP can
         * open the claw on a later tick after the motors have been stopped. */
        bsp_motion_abort();
        bsp_motor_stop(1);
        bsp_motor_stop(2);
        bsp_stepper_stop();
        bsp_light_off();
        /* TODO：抬 Z 到安全高度 + 回原点，取决于机械最终行程 */
        break;

    case ACT_DISPLAY_SHOW: {
        /* 先把四项整理成模型，再下发到屏 */
        sm_input_t din;
        memset(&din, 0, sizeof(din));
        din.total    = c->total;
        din.image_id = c->image_id;
        memcpy(din.name_hex, c->name_hex, sizeof(din.name_hex));

        /* 序号用成功总数（跳过的 oid 不占序号，避免屏上跳号被扣分） */
        if (display_model_fill(&g_disp, &din, din.total)) {
#if BSP_BENCH_MIRROR
            char line[96];
            if (display_format_line(&g_disp, line, sizeof(line)) > 0) {
                printf("SHOW %s\r\n", line);
            }
#endif
#if BSP_STUB_SCREEN
            sm_on_shown(&g_sm, c->job, c->oid, bsp_now_ms());
#else
            screen_item_t item = {
                .job = c->job,
                .oid = c->oid,
                .index = g_disp.index,
                .total = g_disp.total,
                .pic_id = g_disp.image_id
            };
            memcpy(item.name, g_disp.name, sizeof(item.name));
            if (screen_show(&g_screen, &item, T_SCREEN_REPLY_MS) != 0) {
                sm_on_error(&g_sm, SM_ERR_SHOW, bsp_now_ms());
            }
#endif
        } else {
#if BSP_BENCH_MIRROR
            printf("SHOW 四项不完整，上屏会扣分\r\n");
#endif
            sm_on_error(&g_sm, SM_ERR_SHOW, bsp_now_ms());
        }
        break;
    }

    case ACT_NONE:
    default:
        break;
    }
}

/* ---------------------------------------------------------------- 帧回调 */

static void app_on_frame(const proto_frame_t *fr, void *user)
{
    (void)user;
    uint32_t now = bsp_now_ms();
    sm_state_t before = g_sm.st;
    sm_input_t in;

    memset(&in, 0, sizeof(in));

    if (fr->id == MSG_RESULT2 || fr->id == MSG_DISPLAY2) {
        if (field_u16(fr, 0, &in.job) || field_u16(fr, 1, &in.oid) ||
            in.job == 0 || in.oid == 0) {
            g_sm.rejected_events++; return;
        }
        if (in.job != g_sm.job || in.oid != g_sm.oid) {
            g_sm.rejected_events++; return;
        }
    }

    switch (fr->id) {

    case MSG_RESULT2:
        /* RESULT2,job,oid,status,box,mark,x10,y10,yaw10,confidence */
        if (fr->nf != 9) { g_sm.rejected_events++; return; }
        in.ok        = (uint8_t)(strcmp(fr->f[2], "OK") == 0);
        in.need_view = (uint8_t)(strcmp(fr->f[2], "NEED_VIEW") == 0);
        in.no_object = (uint8_t)(strcmp(fr->f[2], "NO_OBJECT") == 0);
        if (!in.ok && !in.need_view && !in.no_object &&
            strcmp(fr->f[2], "LOW_CONF") && strcmp(fr->f[2], "CONFLICT") &&
            strcmp(fr->f[2], "BOX_FULL") && strcmp(fr->f[2], "UNCALIBRATED") &&
            strcmp(fr->f[2], "OUT_OF_RANGE")) {
            g_sm.rejected_events++; return;
        }

        uint16_t u16 = 0;
        if (field_u16(fr, 3, &u16) || u16 > 255 ||
            field_i16(fr, 5, &in.x10) || field_i16(fr, 6, &in.y10) ||
            field_i16(fr, 7, &in.yaw10) || field_u16(fr, 8, &in.conf) ||
            in.conf > 1000 || strlen(fr->f[4]) != 1) {
            g_sm.rejected_events++; return;
        }
        in.box  = (uint8_t)u16;
        in.mark = (uint8_t)fr->f[4][0];
        sm_on_result2(&g_sm, &in, now);
        if ((before == SM_WAIT_RESULT || before == SM_WAIT_VIEW) &&
            g_sm.st != before) g_request_seq = 0;
        break;

    case MSG_DISPLAY2:
        /* DISPLAY2,job,oid,box,image_id,total,name_utf8_hex */
        if (fr->nf != 6) { g_sm.rejected_events++; return; }
        uint16_t u16d = 0, box = 0;
        if (field_u16(fr, 2, &box) || box > 255 ||
            field_u16(fr, 3, &u16d) || u16d > 255 ||
            field_u16(fr, 4, &in.total)) {
            g_sm.rejected_events++; return;
        }
        in.box = (uint8_t)box; in.image_id = (uint8_t)u16d;
        memcpy(in.name_hex, fr->f[5], sizeof(in.name_hex));
        sm_on_display2(&g_sm, &in, now);
        if (before == SM_DISPLAY && g_sm.st != before) g_request_seq = 0;
        break;

    case MSG_ERROR:
        /* ERROR,seq,reason —— 具体原因码由双方约定，这里统一进故障 */
        {
            uint16_t echo;
            if (fr->nf != 2 || field_u16(fr, 0, &echo) ||
                !g_request_seq || echo != g_request_seq) {
                g_sm.rejected_events++; return;
            }
            sm_on_error(&g_sm, SM_ERR_VIEW, now);
        }
        break;

    case MSG_HELLO:
    case MSG_READY:
    case MSG_ACK:
    case MSG_HB:
    case MSG_PONG:
    default:
        break;      /* 心跳/握手暂不改变状态机，留给调试日志 */
    }
}

/* ---------------------------------------------------------------- 入口 */

void app_init(void)
{
    bsp_time_init();
    bsp_uart_init_all();
    bsp_servo_init();
    bsp_motor_init();
    bsp_stepper_init();
    bsp_sensor_init();
    bsp_light_init();
    bsp_motion_init();

    link_init(&g_link, &g_vision_io, app_on_frame, NULL);
    sm_init(&g_sm);
    memset(&g_motion, 0, sizeof(g_motion));
    memset(&g_drop, 0, sizeof(g_drop));
    g_request_seq = 0;
    display_model_init(&g_disp);
#if !BSP_STUB_SCREEN
    screen_init(&g_screen, (comm_io_t){screen_write, NULL});
#endif

    /* 协议自检：不通过就不要进比赛流程 */
    int rc = proto_selftest();
#if BSP_BENCH_MIRROR
    printf("SmartSorter %s  proto selftest = %s (%d)\r\n",
           APP_VERSION, (rc == 0) ? "PASS" : "FAIL", rc);
#else
    (void)rc;   /* 真屏模式下 UART5 不能再打印；自检结果留给调试器观察 */
#endif

    g_last_poll = bsp_now_ms();
}

void app_poll(void)
{
    uint32_t now = bsp_now_ms();
    if ((uint32_t)(now - g_last_poll) < APP_LOOP_MS) return;
    g_last_poll = now;

    /* 1) 把视觉口收到的字节喂给链路层（切行 + CRC + 去重） */
    uint8_t buf[64];
    uint16_t n;
#if !BSP_STUB_SCREEN
    /* Drain startup or old replies before starting a new display transaction. */
    while ((n = bsp_uart_read(bsp_uart_screen(), buf, sizeof(buf))) > 0) {
        if (g_sm.st == SM_SHOW) screen_feed(&g_screen, buf, n, bsp_now_ms());
    }
#endif
    while ((n = bsp_uart_read(bsp_uart_vision(), buf, sizeof(buf))) > 0) {
#if BSP_STUB_MOTION
        scan_inject_start(buf, n);
#endif
        link_feed(&g_link, buf, n);
    }

    /* 2) 一键启动（只在 READY 时有效，且要求电池不低压） */
    if (bsp_sensor_start_pressed() && bsp_sensor_batt_ok()) {
        sm_start(&g_sm, now);
    }

    /* 3) 状态机推进 */
    sm_cmd_t cmd = sm_tick(&g_sm, now);
    if (cmd.act != ACT_NONE) {
        app_exec(&cmd);
    }

    /* 4) 推进机构时序，完成后通知状态机 */
    bsp_motion_tick(now);
    if (g_drop.pending && (g_sm.st == SM_PLACE || g_sm.st == SM_VERIFY)) {
        uint8_t high = bsp_sensor_drop_ok();
        if (!high) g_drop.saw_low = 1;
        if (high && g_drop.saw_low) g_drop.triggered = 1;
    }
    if (g_motion.pending && bsp_motion_done()) {
        g_motion.pending = 0;
        sm_on_motion_done(&g_sm, g_motion.job, g_motion.oid,
                          g_motion.phase, now);
    }

    /* 5) 入盒反馈归属当前投放：实机等待低->高的新触发。
     * 此处不把未触发视为明确失败；超时停车，不再次投放。
     * 光电触发是否证明全件入盒，仍需机械位置与实测确认。 */
    if (g_sm.st == SM_VERIFY && g_drop.pending) {
#if BSP_STUB_MOTION
        /* Explicit bench simulation, never used as real sensor acceptance. */
        g_drop.triggered = 1;
#endif
        if (g_drop.triggered) {
            g_drop.pending = 0;
            sm_on_verify(&g_sm, g_drop.job, g_drop.oid, 1, now);
        }
    }

#if !BSP_STUB_SCREEN
    app_screen_poll();
#endif

    /* 7) 串口硬件错误观测（P0-3 配套）：ORE/FE/NE 计数有变化就打一行。
     *    平时静默，拔插线/毛刺时立刻在日志上看到，台架排障用。
     *    只在 BSP_BENCH_MIRROR=1（UART5 当调试口）时编译，接真屏时不会污染指令流。 */
#if BSP_BENCH_MIRROR
    {
        static uint32_t s_last_err[2];
        uint32_t ev = bsp_uart_err_count(bsp_uart_vision());
        uint32_t es = bsp_uart_err_count(bsp_uart_screen());
        if (ev != s_last_err[0] || es != s_last_err[1]) {
            printf("[UART-ERR] vision=%lu screen=%lu\r\n",
                   (unsigned long)ev, (unsigned long)es);
            s_last_err[0] = ev;
            s_last_err[1] = es;
        }
    }
#endif
}
