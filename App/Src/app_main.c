/**
 * @file  app_main.c
 * @brief 应用入口：把"串口字节流 / 状态机 / 机构动作 / 屏显"接起来
 *
 * 这一层是唯一同时认识 vision_client、state_machine 和 bsp 的地方。
 * 它不含业务判断，只做搬运和翻译。
 */
#include "app_main.h"
#include "app_config.h"
#include "protocol.h"
#include "vision_client.h"
#include "machine_config.h"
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

#if VISION_ALLOW_BENCH && !BSP_STUB_MOTION
#error "SORT2-BENCH requires simulated motion"
#endif

/* ---------------------------------------------------------------- 内部状态 */

static sm_t      g_sm;
static vision_client_t g_vision;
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

static void motion_context(const sm_cmd_t *c, sm_state_t phase)
{
    g_motion.job = c->job; g_motion.oid = c->oid;
    g_motion.phase = phase; g_motion.pending = 1;
}

#if VISION_ALLOW_BENCH
/* 台架启动指令：视觉口收到裸命令 "START\n" 等效于一键启动按键。
 * 保留物理按键，也可在明确启用台架身份时由串口工具发送。 */
static void scan_inject_start(const uint8_t *buf, uint16_t n)
{
    static char acc[8];
    static uint16_t fill;
    static uint8_t overflow;
    for (uint16_t i = 0; i < n; i++) {
        char c = (char)buf[i];
        if (c == '\n' || c == '\r') {
            if (!overflow && fill == 5 && memcmp(acc, "START", 5) == 0) {
                bsp_sensor_inject_start();
#if BSP_BENCH_MIRROR
                printf("[INJECT] start\r\n");
#endif
            }
            fill = 0;
            overflow = 0;
            continue;
        }
        if (fill < sizeof(acc)) {
            acc[fill++] = c;
        } else {
            overflow = 1;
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

static const comm_io_t g_vision_io = { vision_write, NULL };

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

/* ---------------------------------------------------------------- 动作执行 */

static void app_exec(const sm_cmd_t *c)
{
    switch (c->act) {

    case ACT_SEND_BEGIN:
        if (!vision_begin(&g_vision, c->job, bsp_now_ms()))
            sm_on_error(&g_sm, SM_ERR_VISION, bsp_now_ms());
        break;
    case ACT_SEND_SCAN:
        if (!vision_scan(&g_vision, c->job, c->oid,
                         g_sm.item_ms + HARD_LIMIT_MS, bsp_now_ms()))
            sm_on_error(&g_sm, SM_ERR_VISION, bsp_now_ms());
        break;
    case ACT_SEND_DONE_OK:
    case ACT_SEND_DONE_FAIL:
        if (!vision_done(&g_vision, c->job, c->oid, c->box,
                         c->act == ACT_SEND_DONE_OK, bsp_now_ms()))
            sm_on_error(&g_sm, SM_ERR_VISION, bsp_now_ms());
        break;
    case ACT_SEND_SHOWN:
        if (!vision_shown(&g_vision, c->job, c->oid, bsp_now_ms()))
            sm_on_error(&g_sm, SM_ERR_VISION, bsp_now_ms());
        break;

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
        vision_stop(&g_vision);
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
        vision_display_t display = {.total = c->total, .image_id = c->image_id};
        memcpy(display.name_utf8, c->name, sizeof(display.name_utf8));
        /* 只给已确认入盒的货物编号。 */
        if (display_model_fill(&g_disp, &display, display.total)) {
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

/* Calibrated travel is a hardware prerequisite. A missing envelope cannot
 * authorize real motion. Simulation uses the protocol's numeric bounds. */
static int pickup_in_range(const vision_result_t *result)
{
#if BSP_STUB_MOTION
    (void)result;
    return 1;
#elif defined(SORT_PICK_X_MIN) && defined(SORT_PICK_X_MAX) && \
      defined(SORT_PICK_Y_MIN) && defined(SORT_PICK_Y_MAX)
    return result->x10 >= SORT_PICK_X_MIN && result->x10 <= SORT_PICK_X_MAX &&
           result->y10 >= SORT_PICK_Y_MIN && result->y10 <= SORT_PICK_Y_MAX;
#else
    (void)result;
    return 0;
#endif
}

static void app_vision_poll(uint32_t now)
{
    vision_event_t event;
    while (vision_poll(&g_vision, now, &event)) {
        switch (event.type) {
        case VISION_EVT_READY:
            sm_on_vision_ready(&g_sm, now);
            break;
        case VISION_EVT_BEGIN_ACK:
            sm_on_begin_ack(&g_sm, event.job, now);
            break;
        case VISION_EVT_RESULT:
            if (event.result.status == VS_OK && !pickup_in_range(&event.result))
                event.result.status = VS_OUT_OF_RANGE;
            sm_on_result2(&g_sm, &event.result, now);
            break;
        case VISION_EVT_DISPLAY:
            sm_on_display2(&g_sm, &event.display, now);
            break;
        case VISION_EVT_RELEASED:
            sm_on_released(&g_sm, event.job, event.oid, now);
            break;
        case VISION_EVT_SHOWN_ACK:
            sm_on_shown_ack(&g_sm, event.job, event.oid, now);
            break;
        case VISION_EVT_ERROR:
            sm_on_error(&g_sm, g_sm.st == SM_DISPLAY ? SM_ERR_DISPLAY :
                               SM_ERR_VISION, now);
            break;
        default:
            break;
        }
        if (g_sm.st == SM_FAULT || g_sm.st == SM_DONE) {
            vision_stop(&g_vision);
            break;
        }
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

    vision_client_init(&g_vision, &g_vision_io, NULL);
    sm_init(&g_sm);
    memset(&g_motion, 0, sizeof(g_motion));
    memset(&g_drop, 0, sizeof(g_drop));
    display_model_init(&g_disp);
#if !BSP_STUB_SCREEN
    screen_init(&g_screen, (comm_io_t){screen_write, NULL});
#endif

    /* 协议自检：不通过就不要进比赛流程 */
    int rc = proto_selftest();
#if BSP_BENCH_MIRROR
    printf("SmartSorter %s  proto selftest = %s (%d)\r\n",
           APP_VERSION, (rc == 0) ? "PASS" : "FAIL", rc);
#endif
    g_last_poll = bsp_now_ms();
    if (rc != 0)
        sm_on_error(&g_sm, SM_ERR_BOOT, g_last_poll);
    else if (!vision_boot(&g_vision, g_last_poll))
        sm_on_error(&g_sm, SM_ERR_VISION, g_last_poll);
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
#if VISION_ALLOW_BENCH
        scan_inject_start(buf, n);
#endif
        if (g_sm.st != SM_FAULT && g_sm.st != SM_DONE)
            vision_feed(&g_vision, buf, n, now);
    }
    if (g_sm.st != SM_FAULT && g_sm.st != SM_DONE)
        app_vision_poll(now);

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
