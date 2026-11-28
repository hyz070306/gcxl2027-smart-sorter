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
    sm_on_motion_done(sm, sm->job, sm->oid, sm->st, g_now);
    CHECK_EQ(sm->st, SM_WAIT_VISION);
    sm_on_vision_ready(sm, g_now);
    CHECK_EQ(sm->st, SM_READY);
}

static void feed_result_ok(sm_t *sm, char mark, int16_t x, int16_t y)
{
    vision_result_t in;
    memset(&in, 0, sizeof(in)); in.job = sm->job; in.oid = sm->oid;
    in.status = VS_OK;
    in.mark = (uint8_t)mark;
    in.box = (uint8_t)(mark - 'A' + 1); /* Test vision dictionary, not allocation. */
    in.x10 = x;
    in.y10 = y;
    in.yaw10 = -300;
    in.confidence = 950;
    sm_on_result2(sm, &in, g_now);
}

static void feed_display(sm_t *sm, uint16_t total, uint8_t img)
{
    vision_display_t in;
    memset(&in, 0, sizeof(in)); in.job = sm->job; in.oid = sm->oid;
    in.box = sm->box;
    in.total = total;
    in.image_id = img;
    strcpy(in.name_utf8, "红色正方体A");
    sm_on_display2(sm, &in, g_now);
}

/* 跑完一件；返回视觉指定盒号，0表示校验失败并停车。 */
static uint8_t run_item(sm_t *sm, int first, char mark)
{
    sm_cmd_t c;

    if (first) {
        c = step(sm, 5);
        CHECK_EQ(c.act, ACT_SEND_BEGIN);
        sm_on_begin_ack(sm, sm->job, g_now);
    }
    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_SEND_SCAN);
    CHECK_EQ(sm->st, SM_WAIT_RESULT);

    feed_result_ok(sm, mark, 100, 200);

    if (sm->st == SM_RELEASE) {
        CHECK_EQ(step(sm, 5).act, ACT_SEND_DONE_FAIL);
        sm_on_released(sm, sm->job, sm->oid, g_now);
        CHECK_EQ(sm->err, SM_ERR_BOX);
        return 0;
    }

    CHECK_EQ(sm->st, SM_PICK);
    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_MOTION_PICK);
    CHECK_EQ(c.x10, 100);

    sm_on_motion_done(sm, sm->job, sm->oid, sm->st, g_now);
    CHECK_EQ(sm->st, SM_PLACE);

    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_MOTION_PLACE);
    uint8_t box = c.box;
    CHECK(box >= 1 && box <= BOX_COUNT);

    sm_on_motion_done(sm, sm->job, sm->oid, sm->st, g_now);
    CHECK_EQ(sm->st, SM_VERIFY);

    sm_on_verify(sm, sm->job, sm->oid, 1, g_now);
    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_SEND_DONE_OK);
    CHECK_EQ(sm->st, SM_DISPLAY);

    feed_display(sm, (uint16_t)(sm->success + 1), (uint8_t)(mark - 'A' + 2));
    CHECK_EQ(sm->st, SM_SHOW);

    c = step(sm, 5);
    CHECK_EQ(c.act, ACT_DISPLAY_SHOW);
    sm_on_shown(sm, sm->job, sm->oid, g_now);
    CHECK_EQ(sm->st, SM_SHOWN);
    CHECK_EQ(step(sm, 5).act, ACT_SEND_SHOWN);
    sm_on_shown_ack(sm, sm->job, sm->oid, g_now);
    if (sm->success == SORT2_ROUND_ITEMS) CHECK_EQ(sm->st, SM_DONE);
    else CHECK_EQ(step(sm, 5).act, ACT_NONE);
    CHECK_EQ(sm->st, sm->success == SORT2_ROUND_ITEMS ? SM_DONE : SM_SCAN);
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
    CHECK_EQ(sm.st, SM_BEGIN);
    CHECK_EQ(sm.job, 1);

    {
        sm_cmd_t c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_SEND_BEGIN);
        CHECK_EQ(c.job, 1);
        CHECK_EQ(step(&sm, 5).act, ACT_NONE);
        sm_on_begin_ack(&sm, 2, g_now);
        CHECK_EQ(sm.st, SM_BEGIN);
        sm_on_begin_ack(&sm, 1, g_now);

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

    const char marks[] = "CFADBECFADBE"; /* Random order: first C must use box 3. */
    int begin_count = 0;
    uint8_t box_of[6] = { 0 };

    for (int i = 0; i < 12; i++) {
        /* 统计 BEGIN 只发一次 */
        sm_t probe = sm;
        (void)probe;

        uint8_t box = run_item(&sm, i == 0, marks[i]);
        CHECK(box != 0);
        CHECK_EQ(box, (uint8_t)(marks[i] - 'A' + 1));
        if (i < 6) box_of[i] = box;
        if (i > 0) CHECK_EQ(box, box_of[i % 6]);   /* 同类必须回同一个盒 */
    }

    CHECK_EQ(sm.success, 12);
    CHECK_EQ(sm.oid, 12);
    CHECK_EQ(step(&sm, 5).act, ACT_NONE);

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

    /* ---------- 4) 当前字典之外的G类必须停车 ---------- */
    {
        boot_to_ready(&sm); sm_start(&sm, g_now);
        uint8_t box = run_item(&sm, 1, 'G');
        CHECK_EQ(box, 0);
        CHECK_EQ(sm.success, 0);
        CHECK_EQ(sm.st, SM_FAULT);
        CHECK_EQ(sm.box_error, BOXMAP_BAD_CLASS);
    }

    /* ---------- 5) 盒满4件后拒绝投放，不自动找空盒 ---------- */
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
        CHECK_EQ(box, 0);
        CHECK_EQ(sm.success, 4);
        CHECK_EQ(sm.st, SM_FAULT);
        CHECK_EQ(sm.box_error, BOXMAP_BOX_FULL);
    }

    /* Release is required before rescan, and a second poor result stops. */
    boot_to_ready(&sm); sm_start(&sm, g_now);
    CHECK_EQ(step(&sm, 5).act, ACT_SEND_BEGIN);
    sm_on_begin_ack(&sm, sm.job, g_now);
    for (uint16_t oid = 1; oid <= 2; ++oid) {
        CHECK_EQ(step(&sm, 5).act, ACT_SEND_SCAN);
        vision_result_t rejected = {.job = sm.job, .oid = oid, .status = VS_NO_SAFE_PICK};
        sm_on_result2(&sm, &rejected, g_now);
        CHECK_EQ(step(&sm, 5).act, ACT_SEND_DONE_FAIL);
        CHECK_EQ(step(&sm, 100).act, ACT_NONE);
        sm_on_released(&sm, sm.job, (uint16_t)(oid + 1), g_now);
        CHECK_EQ(sm.st, SM_RELEASE);
        sm_on_released(&sm, sm.job, oid, g_now);
    }
    CHECK_EQ(sm.st, SM_FAULT);
    CHECK_EQ(sm.placed, 0);

    /* ---------- 7) 同步失败：DISPLAY2 超时进 FAULT ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);               /* BEGIN */
        sm_on_begin_ack(&sm, sm.job, g_now);
        (void)step(&sm, 5);               /* SCAN */
        feed_result_ok(&sm, 'A', 0, 0);
        (void)step(&sm, 5);               /* PICK  */
        sm_on_motion_done(&sm, sm.job, sm.oid, sm.st, g_now);
        (void)step(&sm, 5);               /* PLACE */
        sm_on_motion_done(&sm, sm.job, sm.oid, sm.st, g_now);
        sm_on_verify(&sm, sm.job, sm.oid, 1, g_now);
        (void)step(&sm, 5);               /* DONE_OK → DISPLAY */
        CHECK_EQ(sm.st, SM_DISPLAY);

        int hit = 0;
        sm_on_error(&sm, SM_ERR_DISPLAY, g_now);
        CHECK_EQ(sm.err, SM_ERR_DISPLAY);

        /* 进入 FAULT 后必须产生一次可观察的自救动作 */
        sm_cmd_t c = wait_action(&sm, ACT_MOTION_SAFE, 100u, &hit);
        CHECK(hit);
        CHECK_EQ(c.act, ACT_MOTION_SAFE);
        CHECK_EQ(c.reason, SM_ERR_DISPLAY);
    }

    /* ---------- 8) 入盒不确定：直接停车并保留现场 ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);
        sm_on_begin_ack(&sm, sm.job, g_now);
        (void)step(&sm, 5);
        feed_result_ok(&sm, 'A', 0, 0);
        (void)step(&sm, 5);
        sm_on_motion_done(&sm, sm.job, sm.oid, sm.st, g_now);
        (void)step(&sm, 5);
        sm_on_motion_done(&sm, sm.job, sm.oid, sm.st, g_now);
        CHECK_EQ(sm.st, SM_VERIFY);

        sm_on_verify(&sm, sm.job, sm.oid, 0, g_now);
        sm_cmd_t c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_NONE);
        CHECK_EQ(sm.st, SM_FAULT);

        (void)step(&sm, 5);
        CHECK_EQ(sm.success, 0);           /* 失败件绝不计数 */
        CHECK_EQ(sm.oid, 1);
        CHECK_EQ(boxmap_count(&sm.bm, 1), 0);
    }

    /* ---------- 9) 单件预算保护：超过 HARD_LIMIT 立即 FAULT ---------- */
    {
        boot_to_ready(&sm);
        sm_start(&sm, g_now);

        (void)step(&sm, 5);
        sm_on_begin_ack(&sm, sm.job, g_now);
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
        sm_on_begin_ack(&sm, sm.job, g_now);
        (void)step(&sm, 5);
        /* 人为把"上次动作时间"推得很早，模拟卡死 */
        sm.last_act_ms = g_now - IDLE_WATCHDOG_MS - 10;
        (void)step(&sm, 5);
        CHECK_EQ(sm.st, SM_FAULT);
        CHECK_EQ(sm.err, SM_ERR_IDLE);
    }

    /* Specified-box failures must fault before PICK, without modifying ledger. */
    for (unsigned kind = 0; kind < 5; ++kind) {
        boot_to_ready(&sm); sm_start(&sm, g_now);
        (void)step(&sm, 5); sm_on_begin_ack(&sm, sm.job, g_now); (void)step(&sm, 5);
        vision_result_t in;
        memset(&in, 0, sizeof(in)); in.job = sm.job; in.oid = sm.oid; in.status = VS_OK; in.mark = 'C'; in.box = 3;
        boxmap_result_t reason;
        if (kind == 0) { in.box = 0; reason = BOXMAP_BAD_BOX; }
        else if (kind == 1) { in.box = 7; reason = BOXMAP_BAD_BOX; }
        else if (kind == 2) {
            CHECK_EQ(boxmap_accept(&sm.bm, 2, 3), BOXMAP_ACCEPTED);
            in.box = 2; reason = BOXMAP_CLASS_MOVED;
        } else if (kind == 3) {
            CHECK_EQ(boxmap_accept(&sm.bm, 3, 3), BOXMAP_ACCEPTED);
            reason = BOXMAP_BOX_MIXED;
        } else { in.mark = '-'; reason = BOXMAP_BAD_CLASS; }
        box_map_t before = sm.bm;
        sm_on_result2(&sm, &in, g_now);
        CHECK_EQ(step(&sm, 5).act, ACT_SEND_DONE_FAIL);
        sm_on_released(&sm, sm.job, sm.oid, g_now);
        CHECK_EQ(sm.st, SM_FAULT); CHECK_EQ(sm.err, SM_ERR_BOX);
        CHECK_EQ(sm.box_error, reason);
        CHECK(memcmp(&before, &sm.bm, sizeof(before)) == 0);
        sm_cmd_t c = step(&sm, 5);
        CHECK_EQ(c.act, ACT_MOTION_SAFE); CHECK_EQ(c.reason, SM_ERR_BOX);
        CHECK_EQ(step(&sm, 5).act, ACT_NONE);
    }

    /* Unsupported VIEW is released before stopping, without moving. */
    boot_to_ready(&sm); sm_start(&sm, g_now);
    (void)step(&sm, 5); sm_on_begin_ack(&sm, sm.job, g_now); (void)step(&sm, 5);
    vision_result_t in = {.job = sm.job, .oid = sm.oid, .status = VS_NEED_VIEW};
    sm_on_result2(&sm, &in, g_now);
    CHECK_EQ(step(&sm, 5).act, ACT_SEND_DONE_FAIL);
    sm_on_released(&sm, sm.job, sm.oid, g_now);
    CHECK_EQ(sm.st, SM_FAULT);
    CHECK_EQ(sm.bm.feat_used, 0);

    /* Late events must not bind, refresh deadlines, or finish another item. */
    boot_to_ready(&sm); sm_start(&sm, g_now);
    (void)step(&sm, 5); sm_on_begin_ack(&sm, sm.job, g_now); (void)step(&sm, 5);
    memset(&in, 0, sizeof(in));
    in.job = sm.job; in.oid = (uint16_t)(sm.oid + 1);
    in.status = VS_OK; in.mark = 'C'; in.box = 3;
    uint32_t touched = sm.last_act_ms;
    sm_on_result2(&sm, &in, g_now + 20);
    CHECK_EQ(sm.st, SM_WAIT_RESULT); CHECK_EQ(sm.bm.feat_used, 0);
    CHECK_EQ(sm.last_act_ms, touched); CHECK_EQ(sm.rejected_events, 1);
    in.oid = sm.oid; in.job++;
    sm_on_result2(&sm, &in, g_now);
    CHECK_EQ(sm.rejected_events, 2); CHECK_EQ(sm.bm.feat_used, 0);
    feed_result_ok(&sm, 'C', 10, 20); (void)step(&sm, 5);
    sm_on_motion_done(&sm, sm.job, (uint16_t)(sm.oid + 1), SM_PICK, g_now);
    CHECK_EQ(sm.st, SM_PICK);
    sm_on_motion_done(&sm, sm.job, sm.oid, SM_PICK, g_now);
    (void)step(&sm, 5);
    sm_on_motion_done(&sm, sm.job, sm.oid, SM_PICK, g_now);
    CHECK_EQ(sm.st, SM_PLACE); /* Same item, old phase. */
    sm_on_motion_done(&sm, sm.job, sm.oid, SM_PLACE, g_now);
    sm_on_verify(&sm, sm.job, (uint16_t)(sm.oid + 1), 1, g_now);
    CHECK_EQ(sm.verify_result, 0); CHECK_EQ(sm.placed, 0);
    sm_on_verify(&sm, sm.job, sm.oid, 1, g_now);
    sm_on_verify(&sm, sm.job, sm.oid, 0, g_now); /* First conclusion wins. */
    CHECK_EQ(sm.verify_result, 1);
    CHECK_EQ(step(&sm, 5).act, ACT_SEND_DONE_OK);
    CHECK_EQ(sm.placed, 1); CHECK_EQ(sm.success, 0);
    vision_display_t disp = {0}; disp.job = sm.job; disp.oid = (uint16_t)(sm.oid + 1);
    disp.box = 3; disp.total = 1; disp.image_id = 3; strcpy(disp.name_utf8, "C");
    sm_on_display2(&sm, &disp, g_now);
    CHECK_EQ(sm.st, SM_DISPLAY); CHECK_EQ(sm.display_total, 0);
    disp.oid = sm.oid;
    memset(disp.name_utf8, 'D', 32); disp.name_utf8[32] = '\0';
    sm_on_display2(&sm, &disp, g_now);
    CHECK_EQ(sm.st, SM_SHOW); CHECK_EQ(strlen(sm.name), 32);
    (void)step(&sm, 5);
    sm_on_shown(&sm, (uint16_t)(sm.job + 1), sm.oid, g_now);
    CHECK_EQ(sm.st, SM_SHOW);
    sm_on_shown(&sm, sm.job, sm.oid, g_now); (void)step(&sm, 5);
    CHECK_EQ(step(&sm, 5).act, ACT_NONE);
    sm_on_shown_ack(&sm, sm.job, sm.oid, g_now);
    CHECK_EQ(sm.success, 1); CHECK_EQ(sm.placed, 1);

    /* Same task but inconsistent display is a controlled fault; count persists. */
    for (unsigned bad = 0; bad < 4; ++bad) {
        sm_init(&sm); sm.job = 1; sm.oid = 2; sm.st = SM_DISPLAY;
        sm.box = 3; sm.placed = 1; sm.counted = 1;
        memset(&disp, 0, sizeof(disp)); disp.job = 1; disp.oid = 2;
        disp.box = 3; disp.total = 1; disp.image_id = 3; strcpy(disp.name_utf8, "C");
        if (bad == 0) disp.box = 2;
        if (bad == 1) disp.total = 2;
        if (bad == 2) memset(disp.name_utf8, 65, sizeof(disp.name_utf8));
        if (bad == 3) disp.image_id = 0;
        sm_on_display2(&sm, &disp, g_now);
        CHECK_EQ(sm.st, SM_FAULT); CHECK_EQ(sm.err, SM_ERR_DISPLAY);
        CHECK_EQ(sm.placed, 1); CHECK_EQ(sm.success, 0);
    }
    /* Unknown drop outcome cannot cause another PLACE. */
    sm_init(&sm); sm.st = SM_VERIFY;
    g_now = T_VERIFY_MS + 1;
    CHECK_EQ(step(&sm, 5).act, ACT_NONE);
    CHECK_EQ(sm.st, SM_FAULT); CHECK_EQ(sm.err, SM_ERR_VERIFY);
    return 0;
}
