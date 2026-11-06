/**
 * @file  test_sm.c
 * @brief 状态机测试：完整单件流程、12 件连跑、超时、跳过、预算保护
 */
#include "test_util.h"
#include "state_machine.h"
#include <string.h>

static uint32_t g_now;

static sm_cmd_t step(sm_t *sm, uint32_t dt)
{
    g_now += dt;
    return sm_tick(sm, g_now);
}

/* 一直 tick 直到进入目标状态；返回触发那一拍的命令 */
static sm_cmd_t advance_until(sm_t *sm, sm_state_t target, uint32_t limit_ms, int *hit)
{
    sm_cmd_t c;
    memset(&c, 0, sizeof(c));
    c.act = ACT_NONE;
    if (hit) *hit = 0;
    for (uint32_t t = 0; t < limit_ms; t += 5u) {
        c = step(sm, 5);
        if (sm->st == target) { if (hit) *hit = 1; return c; }
    }
    return c;
}

/* 一直 tick 直到出现指定动作 */
static sm_cmd_t wait_action(sm_t *sm, sm_action_t want, uint32_t limit_ms, int *hit)
{
    sm_cmd_t c;
    memset(&c, 0, sizeof(c));
    c.act = ACT_NONE;
    if (hit) *hit = 0;
    for (uint32_t t = 0; t < limit_ms; t += 5u) {
        c = step(sm, 5);
        if (c.act == want) { if (hit) *hit = 1; return c; }
    }
    return c;
}

static void boot_to_ready(sm_t *sm)
{
    g_now = 0;
    sm_init(sm);
    sm_cmd_t c = step(sm, 5);
    CHECK_EQ(c.act, ACT_MOTION_HOME);
    CHECK_EQ(sm->st, SM_HOME);
    sm_on_motion_done(sm, g_now);
    CHECK_EQ(sm->st, SM_READY);
}

static void feed_result_ok(sm_t *sm, char mark, int16_t x, int16_t y)
{
    sm_input_t in;
    memset(&in, 0, sizeof(in));
    in.ok = 1;
    in.mark = (uint8_t)mark;
    in.x10 = x;
    in.y10 = y;
    in.yaw10 = -300;
    in.conf = 950;
    sm_on_result2(sm, &in, g_now);
}

static void feed_display(sm_t *sm, uint16_t total, uint8_t img)
{
    sm_input_t in;
    memset(&in, 0, sizeof(in));
    in.total = total;
    in.image_id = img;
    strcpy(in.name_hex, "E7BAA2E889B2E6ADA3E696B9E4BD9341");
    sm_on_display2(sm, &in, g_now);
}

/* 跑完一件；返回实际使用的盒号，0 表示被跳过 */
static uint8_t run_item(sm_t *sm, int first, char mark)
{
    sm_cmd_t c;

    if (first) {
        c = step(sm, 5);
        CHECK_EQ(c.act, ACT_SEND_BEGIN);
    }
    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_SEND_SCAN);
    CHECK_EQ(sm->st, SM_WAIT_RESULT);

    feed_result_ok(sm, mark, 100, 200);

    if (sm->st == SM_NEXT) {                 /* 无盒/非法 → 跳过，不抓 */
        c = step(sm, 5);
        CHECK_EQ(sm->st, SM_SCAN);
        (void)c;
        return 0;
    }

    CHECK_EQ(sm->st, SM_PICK);
    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_MOTION_PICK);
    CHECK_EQ(c.x10, 100);

    sm_on_motion_done(sm, g_now);
    CHECK_EQ(sm->st, SM_PLACE);

    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_MOTION_PLACE);
    uint8_t box = c.box;
    CHECK(box >= 1 && box <= BOX_COUNT);

    sm_on_motion_done(sm, g_now);
    CHECK_EQ(sm->st, SM_VERIFY);

    sm_on_verify(sm, 1, g_now);
    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_SEND_DONE_OK);
    CHECK_EQ(sm->st, SM_DISPLAY);

    feed_display(sm, (uint16_t)(sm->success + 1), (uint8_t)(mark - 'A' + 1));
    CHECK_EQ(sm->st, SM_SHOW);

    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_DISPLAY_SHOW);
    sm_on_shown(sm, g_now);
    CHECK_EQ(sm->st, SM_NEXT);

    c = step(sm, 5);
    CHECK_EQ(sm->st, SM_SCAN);
    (void)c;
    return box;
}

int test_sm(void)
{
    static sm_t sm;

    /* ---------- 1) 上电 → 回零 → 待机 ---------- */
    boot_to_ready(&sm);

    /* 待机时 sm_start 之前 tick 不应该产生动作 */
    {
        sm_cmd_t c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_NONE);
        CHECK_EQ(sm.st, SM_READY);
    }

    /* ---------- 2) 一键启动：先发 BEGIN，再发 SCAN ---------- */
    sm_start(&sm, g_now);
    CHECK_EQ(sm.st, SM_SCAN);
    CHECK_EQ(sm.job, 1);

    {
        sm_cmd_t c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_SEND_BEGIN);
        CHECK_EQ(c.job, 1);

        c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_SEND_SCAN);
        CHECK_EQ(c.oid, 1);
        CHECK_EQ(sm.st, SM_WAIT_RESULT);
    }

    /* 补完这一件，避免影响后续用例 */
    feed_result_ok(&sm, 'A', 10, 20);
    CHECK_EQ(sm.st, SM_PICK);

    /* ---------- 3) 12 件连跑（6 类 × 2 轮）---------- */
    boot_to_ready(&sm);
    sm_start(&sm, g_now);

    const char marks[] = "ABCDEFABCDEF";
    int begin_count = 0;
    uint8_t box_of[6] = { 0 };

    for (int i = 0; i < 12; i++) {
        /* 统计 BEGIN 只发一次 */
        sm_t probe = sm;
        (void)probe;

        uint8_t box = run_item(&sm, i == 0, marks[i]);
        CHECK(box != 0);
        if (i < 6) box_of[i] = box;
        if (i > 0) CHECK_EQ(box, box_of[i % 6]);   /* 同类必须回同一个盒 */
    }

    CHECK_EQ(sm.success, 12);
    CHECK_EQ(sm.skipped, 0);
    CHECK_EQ(sm.oid, 13);

    /* 6 个盒各 2 件 */
    for (uint8_t b = 1; b <= BOX_COUNT; b++) {
        CHECK_EQ(boxmap_count(&sm.bm, b), 2);
    }
    /* 6 个特征各占一个盒，且互不相同 */
    for (int i = 0; i < 6; i++) {
        for (int j = i + 1; j < 6; j++) {
            CHECK(box_of[i] != box_of[j]);
        }
    }
    (void)begin_count;

    /* ---------- 4) 第 7 类必须跳过 ---------- */
    {
        uint8_t box = run_item(&sm, 0, 'G');
        CHECK_EQ(box, 0);
        CHECK_EQ(sm.success, 12);
        CHECK_EQ(sm.skipped, 1);
    }

    /* ---------- 5) 盒满 4 件后同类跳过 ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        for (int i = 0; i < 4; i++) {
            uint8_t box = run_item(&sm, i == 0, 'A');
            CHECK_EQ(box, 1);
        }
        CHECK_EQ(sm.success, 4);
        CHECK_EQ(boxmap_count(&sm.bm, 1), 4);

        uint8_t box = run_item(&sm, 0, 'A');
        CHECK_EQ(box, 0);                 /* 第 5 件必须跳过 */
        CHECK_EQ(sm.success, 4);
        CHECK_EQ(sm.skipped, 1);
    }

    /* ---------- 6) 识别超时：复拍一次后跳过 ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);               /* BEGIN */
        (void)step(&sm, 5);               /* SCAN  */
        CHECK_EQ(sm.st, SM_WAIT_RESULT);

        int hit = 0;
        sm_cmd_t c = advance_until(&sm, SM_SCAN, T_RESULT_MS + 300u, &hit);
        CHECK(hit);                       /* 第一次超时 → 进入复拍 */
        CHECK_EQ(c.act, ACT_NONE);

        c = step(&sm, 5);                 /* 复拍：再发一次 SCAN */
        CHECK_EQ(c.act, ACT_SEND_SCAN);
        CHECK_EQ(sm.st, SM_WAIT_RESULT);

        hit = 0;
        (void)advance_until(&sm, SM_NEXT, T_RESULT_MS + 300u, &hit);
        CHECK(hit);                       /* 重试用尽 → 放弃该件 */
        CHECK_EQ(sm.skipped, 1);

        (void)step(&sm, 5);
        CHECK_EQ(sm.st, SM_SCAN);
        CHECK_EQ(sm.success, 0);
    }

    /* ---------- 7) 同步失败：DISPLAY2 超时进 FAULT ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);               /* BEGIN */
        (void)step(&sm, 5);               /* SCAN  */
        feed_result_ok(&sm, 'A', 0, 0);
        (void)step(&sm, 5);               /* PICK  */
        sm_on_motion_done(&sm, g_now);
        (void)step(&sm, 5);               /* PLACE */
        sm_on_motion_done(&sm, g_now);
        sm_on_verify(&sm, 1, g_now);
        (void)step(&sm, 5);               /* DONE_OK → DISPLAY */
        CHECK_EQ(sm.st, SM_DISPLAY);

        int hit = 0;
        (void)advance_until(&sm, SM_FAULT, T_DISPLAY_MS + 300u, &hit);
        CHECK(hit);
        CHECK_EQ(sm.err, SM_ERR_DISPLAY);

        /* 进入 FAULT 后必须产生一次可观察的自救动作 */
        sm_cmd_t c = wait_action(&sm, ACT_MOTION_SAFE, 100u, &hit);
        CHECK(hit);
        CHECK_EQ(c.act, ACT_MOTION_SAFE);
        CHECK_EQ(c.reason, SM_ERR_DISPLAY);
    }

    /* ---------- 8) 入盒未确认：发 DONE,FAIL，不计数 ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);
        (void)step(&sm, 5);
        feed_result_ok(&sm, 'A', 0, 0);
        (void)step(&sm, 5);
        sm_on_motion_done(&sm, g_now);
        (void)step(&sm, 5);
        sm_on_motion_done(&sm, g_now);
        CHECK_EQ(sm.st, SM_VERIFY);

        sm_on_verify(&sm, 0, g_now);
        sm_cmd_t c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_SEND_DONE_FAIL);
        CHECK_EQ(sm.st, SM_NEXT);

        (void)step(&sm, 5);
        CHECK_EQ(sm.success, 0);           /* 失败件绝不计数 */
        CHECK_EQ(sm.oid, 2);
        CHECK_EQ(boxmap_count(&sm.bm, 1), 0);
    }

    /* ---------- 9) 单件预算保护：超过 HARD_LIMIT 立即 FAULT ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);
        (void)step(&sm, 5);
        CHECK_EQ(sm.st, SM_WAIT_RESULT);

        sm.item_ms = g_now - (HARD_LIMIT_MS + 500);  /* 单件已超预算 */
        sm.last_act_ms = g_now - 100;                /* 但刚刚还有动作 */
        (void)step(&sm, 10);
        CHECK_EQ(sm.st, SM_FAULT);
        CHECK_EQ(sm.err, SM_ERR_ITEM);
    }

    /* ---------- 10) 看门狗：长时间无动作也必须进 FAULT ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);
        (void)step(&sm, 5);
        /* 人为把"上次动作时间"推得很早，模拟卡死 */
        sm.last_act_ms = g_now - IDLE_WATCHDOG_MS - 10;
        (void)step(&sm, 5);
        CHECK_EQ(sm.st, SM_FAULT);
        CHECK_EQ(sm.err, SM_ERR_IDLE);
    }

    return 0;
}
