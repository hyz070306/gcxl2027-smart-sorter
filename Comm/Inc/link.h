/**
 * @file  link.h
 * @brief SORT2 链路层（纯 C，IO 以函数指针注入，PC 可测）
 *
 * 职责：
 *   1. 把字节流切成行（处理半包、粘包、超长行）；
 *   2. 调 protocol 校验 CRC 与格式；
 *   3. 对收到的帧做 SEQ 去重（视觉会缓存 64 条请求并重发）；
 *   4. 管理发送侧 SEQ，并保留最近几条报文用于"原样重发"。
 *
 * 不负责：超时判定（那是状态机的事）、串口硬件（那是 bsp_uart 的事）。
 */
#ifndef LINK_H
#define LINK_H

#include <stdint.h>
#include "app_config.h"
#include "protocol.h"

typedef struct {
    int (*write)(const uint8_t *buf, uint16_t len, void *user);
    void *user;
} link_io_t;

typedef void (*link_on_frame_fn)(const proto_frame_t *fr, void *user);

#define LINK_RX_MAX       PROTO_LINE_MAX
#define LINK_REQ_MAX      4

typedef struct {
    uint16_t seq;
    uint8_t  used;
    uint16_t len;
    char     raw[PROTO_LINE_MAX];
} link_req_t;

typedef struct {
    const link_io_t *io;
    link_on_frame_fn cb;
    void            *cb_user;

    uint16_t next_seq;

    char     rx[LINK_RX_MAX];
    uint16_t rx_len;
    uint8_t  rx_overflow;

    uint16_t seen[LINK_DEDUP_WINDOW];   /* 收到过的 SEQ（环形） */
    uint8_t  seen_head;
    uint8_t  seen_cnt;

    link_req_t req[LINK_REQ_MAX];       /* 最近发出的请求，供重发 */

    uint32_t rx_frames;                 /* 统计：成功收帧 */
    uint32_t rx_bad;                    /* 统计：格式/CRC 错 */
    uint32_t rx_dup;                    /* 统计：去重丢弃 */
} link_t;

void link_init(link_t *lk, const link_io_t *io, link_on_frame_fn cb, void *user);

/* 喂入串口收到的任意字节；内部自行切行、拼包 */
void link_feed(link_t *lk, const uint8_t *data, uint16_t len);

/* 组帧并发送，返回本次 SEQ（0 表示失败） */
uint16_t link_send(link_t *lk, char src, const char *type,
                   const char *const *fields, uint8_t nf);

/* 用原 SEQ、原内容重发（视觉侧收到重复 SEQ 且内容一致时会直接回缓存） */
int link_retry(link_t *lk, uint16_t seq);

/* 释放某条请求的重发缓存（收到对应回复后调用） */
void link_release(link_t *lk, uint16_t seq);

#endif /* LINK_H */
