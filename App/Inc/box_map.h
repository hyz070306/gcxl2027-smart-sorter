/**
 * @file  box_map.h
 * @brief 视觉指定箱号的绑定与数量账本（纯 C，PC 可单测）
 *
 * 方案一：视觉指定最终box；accept核对绑定和容量，不另找空盒。
 * pick仅保留旧策略测试；实际状态机不调用pick。
 */
#ifndef BOX_MAP_H
#define BOX_MAP_H

#include <stdint.h>
#include "app_config.h"

typedef struct {
    uint8_t feat_box[FEATURE_SLOTS];   /* 特征 -> 盒号 1..6，0 表示未分配 */
    uint8_t box_count[BOX_COUNT];      /* 每盒已成功放入的件数 */
    uint8_t feat_used;                 /* 已绑定的特征数（调试用） */
    uint8_t skipped;                   /* 因无盒可用而跳过的件数（调试用） */
} box_map_t;

typedef enum {
    BOXMAP_ACCEPTED = 0,
    BOXMAP_BAD_CONTEXT,
    BOXMAP_BAD_CLASS,
    BOXMAP_BAD_BOX,
    BOXMAP_CLASS_MOVED,
    BOXMAP_BOX_MIXED,
    BOXMAP_BOX_FULL
} boxmap_result_t;

/* All checks precede writes. Success binds only; count/skipped are unchanged.
 * feature_id is the shared dictionary index, not the packed macro below. */
boxmap_result_t boxmap_accept(box_map_t *bm, uint8_t feature_id, uint8_t box);

/* Legacy packed encoding; it is NOT guaranteed < FEATURE_SLOTS. Do not use
 * this macro to index the current dictionary without range validation. */
#define BOXMAP_FEATURE(color_id, shape_id) \
    ((uint8_t)((((color_id) & 0x0Fu) << 4) | ((shape_id) & 0x0Fu)))

void    boxmap_init(box_map_t *bm);

/* 选盒：1..6；返回 0 表示本件应该跳过（无空盒 / 该盒已满 / 特征号非法） */
uint8_t boxmap_pick(box_map_t *bm, uint8_t feature_id);

/* 成功入盒后调用，累加该盒件数。非幂等：调用方必须按任务只提交一次。 */
void    boxmap_commit(box_map_t *bm, uint8_t box);

uint8_t boxmap_count(const box_map_t *bm, uint8_t box);
uint8_t boxmap_box_of(const box_map_t *bm, uint8_t feature_id);   /* 0 = 未绑定 */
uint8_t boxmap_is_full(const box_map_t *bm, uint8_t box);

#endif /* BOX_MAP_H */
