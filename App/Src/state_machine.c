/**
 * @file  state_machine.c
 * @brief 整机状态机实现（纯 C，不依赖 HAL）
 *
 * 调用约定：
 *   - sm_tick() 每 5 ms 调一次，返回非 ACT_NONE 时，上层执行一次该动作；
 *   - 上层的"动作完成/串口收到帧/传感器变化"通过 sm_on_* 回喂；
 *   - 状态机内部没有任何阻塞等待，也不调用 HAL。
 */
#include "state_machine.h"
#include "display_model.h"
#include <string.h>

/* ---------------------------------------------------------------- 内部工具 */

static const char *const STATE_NAMES[] = {
    "BOOT", "HOME", "READY", "SCAN", "WAIT_RESULT", "PICK", "WAIT_VIEW",
    "PLACE", "VERIFY", "DISPLAY", "SHOW", "NEXT", "FAULT", "DONE"
};

const char *sm_state_name(sm_state_t st)
{
    if ((unsigned)st >= (sizeof(STATE_NAMES) / sizeof(STATE_NAMES[0]))) return "?";
    return STATE_NAMES[st];
}

static void sm_goto(sm_t *sm, sm_state_t st, uint32_t now)
{
    sm->st = st;
    sm->st_ms = now;
    sm->act_sent = 0;
    sm->last_act_ms = now;
}

static void sm_touch(sm_t *sm, uint32_t now)
{
    sm->last_act_ms = now;
}

static uint8_t sm_matches(sm_t *sm, uint16_t job, uint16_t oid)
{
    if (sm->job == job && sm->oid == oid) return 1;
    sm->rejected_events++;
    return 0;
}

static void sm_fail(sm_t *sm, uint32_t now, uint8_t code)
{
    sm->err = code;
    sm->st = SM_FAULT;
    sm->st_ms = now;
    sm->act_sent = 0;
}

static uint8_t sm_elapsed(const sm_t *sm, uint32_t now, uint32_t limit)
{
    return (uint8_t)((uint32_t)(now - sm->st_ms) > limit);
}

/* Current SORT2 dictionary is A..F. Coordinates stay those of the original
 * pickup: a VIEW image may describe a different presentation plane. */
static uint8_t sm_accept_box(sm_t *sm, const sm_input_t *in, uint32_t now)
{
    if (in->mark < 'A' || in->mark > 'F') {
        sm->box_error = BOXMAP_BAD_CLASS;
    } else {
        sm->box_error = boxmap_accept(&sm->bm,
                                     (uint8_t)(in->mark - 'A'), in->box);
    }
    if (sm->box_error != BOXMAP_ACCEPTED) {
        sm_fail(sm, now, SM_ERR_BOX);
        return 0;
    }
    sm->box = in->box;
    sm->mark = in->mark;
    return 1;
}

/* 每件开始：清掉上一件的残留 */
static void sm_new_item(sm_t *sm, uint32_t now)
{
    sm->retry_scan = 0;
    sm->retry_verify = 0;
    sm->need_view = 0;
    sm->item_ok = 0;
    sm->counted = 0;
    sm->box_error = BOXMAP_ACCEPTED;
    sm->verify_result = 0;
    sm->box = 0;
    sm->mark = 0;
    sm->x10 = sm->y10 = sm->yaw10 = 0;
    sm->conf = 0;
    sm->item_ms = now;
}

/* ---------------------------------------------------------------- 生命周期 */

void sm_init(sm_t *sm)
{
    if (sm == NULL) return;
    memset(sm, 0, sizeof(*sm));
    boxmap_init(&sm->bm);
    sm->st = SM_BOOT;
    sm->oid = 1;
    sm->last_act_ms = 0;
}

void sm_start(sm_t *sm, uint32_t now_ms)
{
    if (sm == NULL || sm->st != SM_READY) return;

    boxmap_init(&sm->bm);
    sm->job++;
    if (sm->job == 0) sm->job = 1;
    sm->oid = 1;
    sm->success = 0;
    sm->placed = 0;
    sm->skipped = 0;
    sm->begin_sent = 0;
    sm->err = 0;
    sm_new_item(sm, now_ms);
    sm_goto(sm, SM_SCAN, now_ms);
}

/* ---------------------------------------------------------------- 主 tick */

sm_cmd_t sm_tick(sm_t *sm, uint32_t now_ms)
{
    sm_cmd_t c;
    memset(&c, 0, sizeof(c));
    c.act = ACT_NONE;

    if (sm == NULL) return c;

    /* ---- 三层保护的前两层：只在比赛进行中生效 ---- */
    if (sm->st >= SM_SCAN && sm->st <= SM_NEXT) {
        if ((uint32_t)(now_ms - sm->last_act_ms) > IDLE_WATCHDOG_MS) {
            sm_fail(sm, now_ms, SM_ERR_IDLE);
        } else if ((uint32_t)(now_ms - sm->item_ms) > HARD_LIMIT_MS) {
            sm_fail(sm, now_ms, SM_ERR_ITEM);
        }
    }

    switch (sm->st) {

    case SM_BOOT:
        sm_goto(sm, SM_HOME, now_ms);
        /* 同一拍就开始回零，省掉一个 5 ms 周期 */
        /* fall through */

    case SM_HOME:
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_MOTION_HOME;
            c.job = sm->job;
            c.oid = sm->oid;
            sm_touch(sm, now_ms);
            return c;
        }
        if (sm_elapsed(sm, now_ms, T_HOME_MS)) {
            if (sm->retry_home < HOME_RETRY_MAX) {
                sm->retry_home++;
                sm->act_sent = 0;
            } else {
                sm_fail(sm, now_ms, SM_ERR_HOME);
            }
        }
        return c;

    case SM_READY:
        return c;                       /* 等一键启动 */

    case SM_SCAN:
        if (!sm->begin_sent) {
            sm->begin_sent = 1;
            c.act = ACT_SEND_BEGIN;
            c.job = sm->job;
            sm_touch(sm, now_ms);
            return c;
        }
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_SEND_SCAN;
            c.job = sm->job;
            c.oid = sm->oid;
            sm_touch(sm, now_ms);
            sm_goto(sm, SM_WAIT_RESULT, now_ms);
            return c;
        }
        return c;

    case SM_WAIT_RESULT:
        if (sm_elapsed(sm, now_ms, T_RESULT_MS)) {
            if (sm->retry_scan < SCAN_RETRY_MAX) {
                sm->retry_scan++;
                sm_goto(sm, SM_SCAN, now_ms);      /* 复拍：begin 不再发 */
            } else {
                sm->retry_scan = 0;
                sm->skipped++;
                sm_goto(sm, SM_NEXT, now_ms);      /* 放弃该件，继续下一件 */
            }
        }
        return c;

    case SM_PICK:
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_MOTION_PICK;
            c.job = sm->job;
            c.oid = sm->oid;
            c.x10 = sm->x10;
            c.y10 = sm->y10;
            c.yaw10 = sm->yaw10;
            c.conf = sm->conf;
            sm_touch(sm, now_ms);
            return c;
        }
        if (sm_elapsed(sm, now_ms, T_ACTION_MS)) sm_fail(sm, now_ms, SM_ERR_MOTION);
        return c;

    case SM_WAIT_VIEW:
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_SEND_VIEW;
            c.job = sm->job;
            c.oid = sm->oid;
            sm_touch(sm, now_ms);
            return c;
        }
        if (sm_elapsed(sm, now_ms, T_VIEW_MS)) sm_fail(sm, now_ms, SM_ERR_VIEW);
        return c;

    case SM_PLACE:
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_MOTION_PLACE;
            c.job = sm->job;
            c.oid = sm->oid;
            c.box = sm->box;
            sm_touch(sm, now_ms);
            return c;
        }
        if (sm_elapsed(sm, now_ms, T_ACTION_MS)) sm_fail(sm, now_ms, SM_ERR_MOTION);
        return c;

    case SM_VERIFY:
        if (sm->counted) {
            /* Already committed and DONE issued: re-entry cannot issue a new DONE. */
            sm_goto(sm, SM_DISPLAY, now_ms);
            return c;
        }
        if (sm->verify_result == 1 && !sm->act_sent) {
            sm->act_sent = 1;
            sm->item_ok = 1;
            c.act = ACT_SEND_DONE_OK;
            c.job = sm->job;
            c.oid = sm->oid;
            c.box = sm->box;
            if (!sm->counted) {
                boxmap_commit(&sm->bm, sm->box);
                sm->counted = 1;
                sm->placed++;
            }
            sm_touch(sm, now_ms);
            sm_goto(sm, SM_DISPLAY, now_ms);
            return c;
        }
        if (sm->verify_result == 2 && !sm->act_sent) {
            sm->act_sent = 1;
            sm->item_ok = 0;
            c.act = ACT_SEND_DONE_FAIL;
            c.job = sm->job;
            c.oid = sm->oid;
            c.box = sm->box;
            sm_touch(sm, now_ms);
            sm_goto(sm, SM_NEXT, now_ms);
            return c;
        }
        if (sm_elapsed(sm, now_ms, T_VERIFY_MS)) {
            /* Unknown physical outcome must not automatically drop again. */
            sm_fail(sm, now_ms, SM_ERR_VERIFY);
        }
        return c;

    case SM_DISPLAY:
        if (sm_elapsed(sm, now_ms, T_DISPLAY_MS)) sm_fail(sm, now_ms, SM_ERR_DISPLAY);
        return c;

    case SM_SHOW:
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_DISPLAY_SHOW;
            c.job = sm->job;
            c.oid = sm->oid;
            c.total = sm->display_total;
            c.image_id = sm->image_id;
            memcpy(c.name_hex, sm->name_hex, sizeof(c.name_hex));
            sm_touch(sm, now_ms);
            return c;
        }
        if (sm_elapsed(sm, now_ms, T_SHOWN_MS)) sm_fail(sm, now_ms, SM_ERR_SHOW);
        return c;

    case SM_NEXT:
        if (sm->item_ok) sm->success++;
        sm->oid++;
        sm_new_item(sm, now_ms);
        sm_goto(sm, SM_SCAN, now_ms);
        return c;

    case SM_FAULT:
        if (!sm->act_sent) {
            sm->act_sent = 1;
            c.act = ACT_MOTION_SAFE;
            c.reason = sm->err;
            sm_touch(sm, now_ms);
        }
        return c;

    case SM_DONE:
    default:
        return c;
    }
}

/* ---------------------------------------------------------------- 事件 */

void sm_on_result2(sm_t *sm, const sm_input_t *in, uint32_t now_ms)
{
    if (sm == NULL || in == NULL) return;
    if (!sm_matches(sm, in->job, in->oid)) return;

    if (sm->st == SM_WAIT_RESULT) {
        sm_touch(sm, now_ms);

        if (in->no_object) {                    /* 托盘空了 */
            sm_goto(sm, SM_DONE, now_ms);
            return;
        }

        sm->x10 = in->x10;
        sm->y10 = in->y10;
        sm->yaw10 = in->yaw10;
        sm->conf = in->conf;
        sm->mark = in->mark;

        if (in->need_view) {                    /* 只允许抓起来复检 */
            sm->need_view = 1;
            sm->box = 0;
            sm_goto(sm, SM_PICK, now_ms);
            return;
        }

        if (!in->ok) {                          /* 低置信度/冲突：复拍 */
            if (sm->retry_scan < SCAN_RETRY_MAX) {
                sm->retry_scan++;
                sm_goto(sm, SM_SCAN, now_ms);
            } else {
                sm->retry_scan = 0;
                sm->skipped++;
                sm_goto(sm, SM_NEXT, now_ms);
            }
            return;
        }

        if (!sm_accept_box(sm, in, now_ms)) return;
        sm_goto(sm, SM_PICK, now_ms);
        return;
    }

    if (sm->st == SM_WAIT_VIEW) {
        sm_touch(sm, now_ms);
        if (in->ok) {
            if (!sm_accept_box(sm, in, now_ms)) return;
            sm->need_view = 0;
            sm_goto(sm, SM_PLACE, now_ms);
        } else {
            sm_fail(sm, now_ms, SM_ERR_VIEW);
        }
        return;
    }
    sm->rejected_events++;
}

void sm_on_display2(sm_t *sm, const sm_input_t *in, uint32_t now_ms)
{
    if (sm == NULL || in == NULL) return;
    if (!sm_matches(sm, in->job, in->oid)) return;
    if (sm->st != SM_DISPLAY) { sm->rejected_events++; return; }
    display_item_t model;
    if (in->box != sm->box || in->total != sm->placed ||
        memchr(in->name_hex, '\0', sizeof(in->name_hex)) == NULL ||
        !display_model_fill(&model, in, in->total)) {
        sm->rejected_events++;
        sm_fail(sm, now_ms, SM_ERR_DISPLAY);
        return;
    }

    sm->display_total = in->total;
    sm->image_id = in->image_id;
    memcpy(sm->name_hex, in->name_hex, sizeof(sm->name_hex));

    sm_touch(sm, now_ms);
    sm_goto(sm, SM_SHOW, now_ms);
}

void sm_on_motion_done(sm_t *sm, uint16_t job, uint16_t oid,
                       sm_state_t phase, uint32_t now_ms)
{
    if (sm == NULL) return;
    if (!sm_matches(sm, job, oid)) return;
    if (sm->st != phase || !sm->act_sent ||
        (phase != SM_HOME && phase != SM_PICK && phase != SM_PLACE)) {
        sm->rejected_events++; return;
    }
    sm_touch(sm, now_ms);

    switch (sm->st) {
    case SM_HOME:
        sm_goto(sm, SM_READY, now_ms);
        break;
    case SM_PICK:
        sm_goto(sm, sm->need_view ? SM_WAIT_VIEW : SM_PLACE, now_ms);
        break;
    case SM_PLACE:
        sm_goto(sm, SM_VERIFY, now_ms);
        break;
    default:
        break;
    }
}

void sm_on_verify(sm_t *sm, uint16_t job, uint16_t oid,
                  uint8_t in_box_ok, uint32_t now_ms)
{
    if (sm == NULL) return;
    if (!sm_matches(sm, job, oid)) return;
    if (sm->st != SM_VERIFY || sm->verify_result != 0) {
        sm->rejected_events++; return;
    }
    sm->verify_result = in_box_ok ? 1u : 2u;
    sm->st_ms = now_ms;
}

void sm_on_shown(sm_t *sm, uint16_t job, uint16_t oid, uint32_t now_ms)
{
    if (sm == NULL) return;
    if (!sm_matches(sm, job, oid)) return;
    if (sm->st != SM_SHOW || !sm->act_sent) { sm->rejected_events++; return; }
    sm_touch(sm, now_ms);
    sm_goto(sm, SM_NEXT, now_ms);
}

void sm_on_error(sm_t *sm, uint8_t reason, uint32_t now_ms)
{
    if (sm == NULL) return;
    sm->err = reason;
    sm_fail(sm, now_ms, reason);
}
