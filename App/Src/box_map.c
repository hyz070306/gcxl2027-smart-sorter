/**
 * @file  box_map.c
 * @brief 指定箱号账本；pick保留旧动态策略
 */
#include "box_map.h"
#include <string.h>

boxmap_result_t boxmap_accept(box_map_t *bm, uint8_t feature_id, uint8_t box)
{
    if (bm == NULL) return BOXMAP_BAD_CONTEXT;
    if (feature_id >= FEATURE_SLOTS) return BOXMAP_BAD_CLASS;
    if (box < 1u || box > BOX_COUNT) return BOXMAP_BAD_BOX;
    uint8_t bound = bm->feat_box[feature_id];
    if (bound != 0u && bound != box) return BOXMAP_CLASS_MOVED;
    for (uint8_t f = 0; f < FEATURE_SLOTS; ++f) {
        if (f != feature_id && bm->feat_box[f] == box) return BOXMAP_BOX_MIXED;
    }
    if (bm->box_count[box - 1u] >= BOX_CAPACITY) return BOXMAP_BOX_FULL;
    if (bound == 0u && bm->box_count[box - 1u] != 0u) return BOXMAP_BAD_CONTEXT;
    /* Commit the binding only after every validation succeeded. */
    if (bound == 0u) {
        bm->feat_box[feature_id] = box;
        bm->feat_used++;
    }
    return BOXMAP_ACCEPTED;
}

void boxmap_init(box_map_t *bm)
{
    if (bm == NULL) return;
    memset(bm, 0, sizeof(*bm));
}

uint8_t boxmap_box_of(const box_map_t *bm, uint8_t feature_id)
{
    if (bm == NULL || feature_id >= FEATURE_SLOTS) return 0;
    return bm->feat_box[feature_id];
}

uint8_t boxmap_count(const box_map_t *bm, uint8_t box)
{
    if (bm == NULL || box < 1 || box > BOX_COUNT) return 0;
    return bm->box_count[box - 1];
}

uint8_t boxmap_is_full(const box_map_t *bm, uint8_t box)
{
    return (uint8_t)(boxmap_count(bm, box) >= BOX_CAPACITY);
}

/* 盒是否还没被任何特征占用（只看绑定关系，不看件数） */
static uint8_t box_is_free(const box_map_t *bm, uint8_t box)
{
    for (uint8_t f = 0; f < FEATURE_SLOTS; f++) {
        if (bm->feat_box[f] == box) return 0;
    }
    return 1;
}

uint8_t boxmap_pick(box_map_t *bm, uint8_t feature_id)
{
    if (bm == NULL || feature_id >= FEATURE_SLOTS) return 0;

    /* 1) 已绑定：盒没满就复用 */
    uint8_t bound = bm->feat_box[feature_id];
    if (bound != 0) {
        if (boxmap_is_full(bm, bound)) {
            bm->skipped++;          /* 该盒已满 4 件，再来同类只能跳过 */
            return 0;
        }
        return bound;
    }

    /* 2) 未绑定：找第一个"没被任何特征占用"的空盒 */
    for (uint8_t i = 0; i < BOX_COUNT; i++) {
        uint8_t box = (uint8_t)(i + 1u);
        if (bm->box_count[i] == 0 && box_is_free(bm, box)) {
            bm->feat_box[feature_id] = box;
            bm->feat_used++;
            return box;
        }
    }

    /* 3) 六个盒都已经被别的特征占用 → 第 7 类，跳过 */
    bm->skipped++;
    return 0;
}

void boxmap_commit(box_map_t *bm, uint8_t box)
{
    if (bm == NULL || box < 1 || box > BOX_COUNT) return;
    if (bm->box_count[box - 1] < 255u) {
        bm->box_count[box - 1]++;
    }
}
