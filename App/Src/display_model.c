/**
 * @file  display_model.c
 * @brief 屏显四项的数据模型实现
 */
#include "display_model.h"
#include <string.h>
#include <stdio.h>

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

int display_hex_to_utf8(const char *hex, char *out, uint16_t cap)
{
    if (hex == NULL || out == NULL || cap == 0) return -1;

    uint16_t n = (uint16_t)strlen(hex);
    if (n == 0 || (n % 2u) != 0u) return -1;

    uint16_t bytes = (uint16_t)(n / 2u);
    if (bytes >= cap) return -1;                 /* 留一个 '\0' */

    for (uint16_t i = 0; i < bytes; i++) {
        int hi = hex_nibble(hex[i * 2u]);
        int lo = hex_nibble(hex[i * 2u + 1u]);
        if (hi < 0 || lo < 0) return -1;

        uint8_t b = (uint8_t)((hi << 4) | lo);
        if (b == 0u) return -1;                  /* 不允许内嵌 NUL */
        out[i] = (char)b;
    }
    out[bytes] = '\0';
    return (int)bytes;
}

void display_model_init(display_item_t *it)
{
    if (it == NULL) return;
    memset(it, 0, sizeof(*it));
}

uint8_t display_model_fill(display_item_t *it, const vision_display_t *in, uint16_t index)
{
    if (it == NULL || in == NULL) return 0;

    memset(it, 0, sizeof(*it));
    it->index = index;
    it->total = in->total;
    it->image_id = in->image_id;

    if (memchr(in->name_utf8, '\0', sizeof(in->name_utf8)))
        memcpy(it->name, in->name_utf8, sizeof(it->name));

    it->valid = display_model_check(it, NULL);
    return it->valid;
}

uint8_t display_model_check(const display_item_t *it, const char **missing)
{
    const char *m = NULL;

    if (it == NULL) {
        m = "model";
    } else if (it->index == 0) {
        m = "序号";
    } else if (it->total == 0) {
        m = "总数";
    } else if (it->image_id < 2) {
        m = "图片";
    } else if (it->name[0] == '\0') {
        m = "名称";
    }

    if (missing != NULL) *missing = m;
    return (uint8_t)(m == NULL);
}

int display_format_line(const display_item_t *it, char *out, uint16_t cap)
{
    if (it == NULL || out == NULL || cap == 0) return -1;

    int n = snprintf(out, cap, "#%u %s  img=%u  total=%u%s",
                     (unsigned)it->index,
                     it->name[0] ? it->name : "(无名称)",
                     (unsigned)it->image_id,
                     (unsigned)it->total,
                     it->valid ? "" : "  [不完整]");
    return (n < 0 || (uint16_t)n >= cap) ? -1 : n;
}
