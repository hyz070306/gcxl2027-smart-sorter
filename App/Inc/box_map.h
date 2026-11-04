/**
 * @file  box_map.h
 * @brief 动态箱位映射（纯 C，PC 可单测）
 *
 * 为什么不用固定映射：赛规要求"颜色和形状完全相同的货物放进同一个盒"，
 * 但类别集合赛前不固定（决赛现场公布）。所以运行时维护"特征 → 盒号"映射：
 *   - 同一特征 -> 同一个盒（拿 5 分/件）
 *   - 不同特征绝不进同一个盒（混装 0 分）
 *   - 没盒可用时返回 0，调用方跳过该件（宁少拿分，不冒混装风险）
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

/* feature_id = (color_id << 4) | shape_id，0..FEATURE_SLOTS-1 */
#define BOXMAP_FEATURE(color_id, shape_id) \
    ((uint8_t)((((color_id) & 0x0Fu) << 4) | ((shape_id) & 0x0Fu)))

void    boxmap_init(box_map_t *bm);

/* 选盒：1..6；返回 0 表示本件应该跳过（无空盒 / 该盒已满 / 特征号非法） */
uint8_t boxmap_pick(box_map_t *bm, uint8_t feature_id);

/* 成功入盒后调用，累加该盒件数 */
void    boxmap_commit(box_map_t *bm, uint8_t box);

uint8_t boxmap_count(const box_map_t *bm, uint8_t box);
uint8_t boxmap_box_of(const box_map_t *bm, uint8_t feature_id);   /* 0 = 未绑定 */
uint8_t boxmap_is_full(const box_map_t *bm, uint8_t box);

#endif /* BOX_MAP_H */
