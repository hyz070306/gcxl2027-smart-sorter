/**
 * @file  link.c
 * @brief SORT2 链路层实现
 */
#include "link.h"
#include <string.h>

static int link_seen(const link_t *lk, uint16_t seq)
{
    for (uint8_t i = 0; i < lk->seen_cnt; i++) {
        if (lk->seen[i] == seq) return 1;
    }
    return 0;
}

static void link_remember(link_t *lk, uint16_t seq)
{
    lk->seen[lk->seen_head] = seq;
    lk->seen_head = (uint8_t)((lk->seen_head + 1u) % LINK_DEDUP_WINDOW);
    if (lk->seen_cnt < LINK_DEDUP_WINDOW) lk->seen_cnt++;
}

void link_init(link_t *lk, const link_io_t *io, link_on_frame_fn cb, void *user)
{
    if (lk == NULL) return;
    memset(lk, 0, sizeof(*lk));
    lk->io = io;
    lk->cb = cb;
    lk->cb_user = user;
    lk->next_seq = 1;
}

/* 处理一整行 */
static void link_handle_line(link_t *lk, char *line)
{
    /* proto_frame_t 实测 600 B（12×48 + 头），放栈上会把 link_handle_line
     * 的峰值推到 ~1 KB，压死 1 KB 栈（_Min_Stack_Size=0x400）。
     * 本函数只在主循环 link_feed() 里单线程调用，static 安全；
     * 代价是 600 B RAM，换来不必改 .ld 的栈。 */
    static proto_frame_t fr;
    proto_status_t st = proto_parse(line, &fr);

    if (st != PROTO_OK) {
        lk->rx_bad++;
        return;
    }

    /* 去重：同一 SEQ 只上报一次 */
    if (link_seen(lk, fr.seq)) {
        lk->rx_dup++;
        return;
    }
    link_remember(lk, fr.seq);

    lk->rx_frames++;
    if (lk->cb != NULL) {
        lk->cb(&fr, lk->cb_user);
    }}

void link_feed(link_t *lk, const uint8_t *data, uint16_t len)
{
    if (lk == NULL || data == NULL) return;

    for (uint16_t i = 0; i < len; i++) {
        char ch = (char)data[i];

        if (ch == '\n') {
            if (lk->rx_len > 0) {
                lk->rx[lk->rx_len] = '\0';
                link_handle_line(lk, lk->rx);
            }
            lk->rx_len = 0;
            lk->rx_overflow = 0;
            continue;
        }
        if (ch == '\r') continue;

        if (lk->rx_len >= (uint16_t)(LINK_RX_MAX - 1u)) {
            /* 超长行：丢弃并等下一个换行重新同步 */
            lk->rx_overflow = 1;
            lk->rx_len = 0;
            lk->rx_bad++;
            continue;
        }
        if (!lk->rx_overflow) {
            lk->rx[lk->rx_len++] = ch;
        }
    }
}

uint16_t link_send(link_t *lk, char src, const char *type,
                   const char *const *fields, uint8_t nf)
{
    if (lk == NULL || lk->io == NULL || lk->io->write == NULL) return 0;

    link_req_t *slot = NULL;
    for (uint8_t i = 0; i < LINK_REQ_MAX; i++) {
        if (!lk->req[i].used) { slot = &lk->req[i]; break; }
    }
    if (slot == NULL) slot = &lk->req[0];    /* 满了就覆盖最早那条 */

    uint16_t seq = lk->next_seq++;
    if (lk->next_seq == 0) lk->next_seq = 1;

    int n = proto_build(slot->raw, sizeof(slot->raw), src, seq, type, fields, nf);
    if (n <= 0) return 0;

    slot->used = 1;
    slot->seq = seq;
    slot->len = (uint16_t)n;

    if (lk->io->write((const uint8_t *)slot->raw, (uint16_t)n, lk->io->user) != 0) {
        slot->used = 0;
        return 0;
    }
    return seq;
}

int link_retry(link_t *lk, uint16_t seq)
{
    if (lk == NULL || lk->io == NULL || lk->io->write == NULL) return -1;

    for (uint8_t i = 0; i < LINK_REQ_MAX; i++) {
        if (lk->req[i].used && lk->req[i].seq == seq) {
            return lk->io->write((const uint8_t *)lk->req[i].raw, lk->req[i].len,
                                 lk->io->user);
        }
    }
    return -2;
}

void link_release(link_t *lk, uint16_t seq)
{
    if (lk == NULL) return;
    for (uint8_t i = 0; i < LINK_REQ_MAX; i++) {
        if (lk->req[i].used && lk->req[i].seq == seq) {
            lk->req[i].used = 0;
            return;
        }
    }
}
