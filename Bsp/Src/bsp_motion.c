/**
 * @file  bsp_motion.c
 * @brief 机构动作时序（开环，时间 × 标定速度）
 *
 * 需要现场标定的常量都在下面这一段，改完重新编译即可。
 * 真正的位置闭环（编码器/限位微调）留到后面做，接口不用变。
 */
#include "bsp_motion.h"
#include "bsp_motor.h"
#include "bsp_stepper.h"
#include "bsp_servo.h"
#include "bsp_sensor.h"
#include "bsp_light.h"
#include "bsp_time.h"
#include "app_config.h"

#if BSP_STUB_MOTION
/* ---------- 串口联调版：机构动作立即完成（让状态机纯跑通信流程）----------
 * 位置不更新、不做时序，调用后 bsp_motion_done() 立即为真。 */
void bsp_motion_init(void) {}
uint8_t bsp_motion_done(void) { return 1; }
void bsp_motion_home(void) {}
void bsp_motion_goto(int16_t x10, int16_t y10) { (void)x10; (void)y10; }
void bsp_motion_drop_to_box(uint8_t box) { (void)box; }
void bsp_motion_abort(void) {}
void bsp_motion_tick(uint32_t now_ms) { (void)now_ms; }

#else /* ---------- 完整版 ---------- */

/* ---------------- 现场标定参数（TODO: 装机后逐个实测）---------------- */
#define SPEED_MM_PER_S    60.0f      /* XY 匀速段速度 */
#define MM_PER_STEP_Z     0.005f     /* T8 导程 8 mm + 1/8 微步：200*8 步/转 */
#define Z_UP_MM           30.0f      /* 安全抬升高度 */
#define Z_DOWN_MM         0.0f       /* 抓取/投放高度（相对原点） */
#define GRIP_OPEN_US      2000u
#define GRIP_CLOSE_US     1100u
#define GRIP_MS           400u

/* 六个储物盒的中心坐标（0.1 mm），TODO: 按机械实际布局填 */
static const int16_t BOX_POS[6][2] = {
    { 1200, 1200 }, { 1600, 1200 }, { 2000, 1200 },
    { 1200, 1600 }, { 1600, 1600 }, { 2000, 1600 },
};

typedef enum {
    MV_IDLE = 0,
    MV_HOMING,
    MV_MOVE,
    MV_DROP,
    MV_FAULT
} mv_state_t;

static mv_state_t s_st;
static uint32_t   s_t;             /* 当前步骤开始时间 */
static int16_t    s_x10, s_y10;    /* 当前平面位置（0.1 mm） */
static uint32_t   s_x_end, s_y_end;/* 两个轴各自的结束时刻 */
static int16_t    s_dx, s_dy;
static uint8_t    s_box;

void bsp_motion_init(void)
{
    s_st = MV_IDLE;
    s_x10 = 0;
    s_y10 = 0;
    bsp_motor_stop_all();
    bsp_stepper_enable(1);
}

uint8_t bsp_motion_done(void)
{
    return (uint8_t)(s_st == MV_IDLE);
}

/* 距离(0.1mm) -> 需要的毫秒数 */
static uint32_t mm10_to_ms(int16_t d10)
{
    uint32_t d = (uint32_t)((d10 < 0) ? -d10 : d10);
    return (uint32_t)(((float)d / 10.0f) / SPEED_MM_PER_S * 1000.0f);
}

static void start_axis_move(uint32_t now)
{
    if (s_dx != 0) {
        bsp_motor_set(1, (int16_t)((s_dx > 0) ? 600 : -600));
        s_x_end = now + mm10_to_ms(s_dx);
    } else {
        bsp_motor_stop(1);
        s_x_end = now;
    }

    if (s_dy != 0) {
        bsp_motor_set(2, (int16_t)((s_dy > 0) ? 600 : -600));
        s_y_end = now + mm10_to_ms(s_dy);
    } else {
        bsp_motor_stop(2);
        s_y_end = now;
    }
}

void bsp_motion_home(void)
{
    s_st = MV_HOMING;
    s_t = bsp_now_ms();
    bsp_light_off();
    bsp_stepper_move((int32_t)(-Z_UP_MM / MM_PER_STEP_Z), 2000);   /* 先抬 Z */
    /* TODO: 等 Z 到位再 XY 回零；当前先给一个保守的单轴回零动作 */
    bsp_motor_set(1, -500);
    bsp_motor_set(2, -500);
}

void bsp_motion_goto(int16_t x10, int16_t y10)
{
    s_dx = (int16_t)(x10 - s_x10);
    s_dy = (int16_t)(y10 - s_y10);
    s_st = MV_MOVE;
    s_t = bsp_now_ms();
    start_axis_move(s_t);
}

void bsp_motion_drop_to_box(uint8_t box)
{
    if (box < 1 || box > 6) { s_st = MV_IDLE; return; }
    s_box = box;
    s_dx = (int16_t)(BOX_POS[box - 1][0] - s_x10);
    s_dy = (int16_t)(BOX_POS[box - 1][1] - s_y10);
    s_st = MV_DROP;
    s_t = bsp_now_ms();
    bsp_servo_set(1, GRIP_CLOSE_US);      /* 保持夹紧，别中途松 */
    start_axis_move(s_t);
}

void bsp_motion_abort(void)
{
    bsp_motor_stop_all();
    bsp_stepper_stop();
    bsp_servo_set(1, GRIP_CLOSE_US);      /* 保持夹住，别把货掉下来 */
    s_st = MV_FAULT;
}

void bsp_motion_tick(uint32_t now_ms)
{
    switch (s_st) {

    case MV_IDLE:
    case MV_FAULT:
        return;

    case MV_HOMING:
        /* 回零：撞到原点限位就停，超时也算到位（防止 15 s 规则） */
        if (bsp_sensor_limit_home() || (uint32_t)(now_ms - s_t) > 5000u) {
            bsp_motor_stop_all();
            s_x10 = 0;
            s_y10 = 0;
            s_st = MV_IDLE;
        }
        return;

    case MV_MOVE:
    case MV_DROP:
        if (s_dx != 0 && (int32_t)(now_ms - s_x_end) >= 0) {
            bsp_motor_stop(1);
            s_x10 = (int16_t)(s_x10 + s_dx);
            s_dx = 0;
        }
        if (s_dy != 0 && (int32_t)(now_ms - s_y_end) >= 0) {
            bsp_motor_stop(2);
            s_y10 = (int16_t)(s_y10 + s_dy);
            s_dy = 0;
        }
        if (s_dx == 0 && s_dy == 0) {
            if (s_st == MV_DROP) {
                /* 到盒口 → 下降 → 松爪 → 抬起 */
                bsp_stepper_move((int32_t)(Z_DOWN_MM - Z_UP_MM) / MM_PER_STEP_Z, 1500);
                bsp_servo_set(1, GRIP_OPEN_US);
                s_st = MV_IDLE;
            } else {
                s_st = MV_IDLE;
            }
        }
        return;

    default:
        s_st = MV_IDLE;
        return;
    }
}
#endif /* BSP_STUB_MOTION */
