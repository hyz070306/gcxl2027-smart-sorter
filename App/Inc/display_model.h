/**
 * @file  display_model.h
 * @brief 屏显四项的数据模型（纯 C）
 *
 * 赛规要求每件完成后正确显示：序号 / 货物名称 / 货物图片 / 分拣成功总数量。
 * 四项任一错误该件 0 分，所以这里既做数据整理，也做"合法性检查"。
 *
 * 图片由视觉给 image_id（整数），屏里预存对应图片；名称由视觉给 UTF-8 十六进制。
 */
#ifndef DISPLAY_MODEL_H
#define DISPLAY_MODEL_H

#include <stdint.h>
#include "app_config.h"
#include "comm_types.h"

typedef struct {
    uint16_t index;        /* 序号 = 本件是第几件成功的 */
    uint16_t total;        /* 分拣成功总数量 */
    uint8_t  image_id;     /* 预存图片编号，0 = 无图（不合法） */
    char     name[VISION_NAME_CAP];     /* 最多32字节名称 + NUL，对应64个HEX字符 */
    uint8_t  valid;        /* 四项齐全才置 1 */
} display_item_t;

void display_model_init(display_item_t *it);

/* 从 DISPLAY2 的输入填充模型；返回 1 表示四项齐全可直接上屏 */
uint8_t display_model_fill(display_item_t *it, const vision_display_t *in,
                          uint16_t index);

/* 校验四项是否齐全（缺任一项返回 0，并给出缺哪项） */
uint8_t display_model_check(const display_item_t *it, const char **missing);

/* "E7BAA2..." -> "红色..."；返回写入字节数，<0 表示格式错误 */
int display_hex_to_utf8(const char *hex, char *out, uint16_t cap);

/* 串口打印/调试用的单行文本 */
int display_format_line(const display_item_t *it, char *out, uint16_t cap);

#endif /* DISPLAY_MODEL_H */
