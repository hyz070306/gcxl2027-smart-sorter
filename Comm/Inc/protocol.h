/**
 * @file  protocol.h
 * @brief SORT2 2.0.0 帧编解码（纯 C，可在 PC 上单测）
 *
 * 帧格式：@V1,<SRC>,<SEQ>,<TYPE>[,<FIELD>...]*<CRC16>\r\n
 *   SRC  : 'C' 电控，'M' 视觉
 *   SEQ  : 四位十六进制
 *   CRC  : CRC-16/CCITT-FALSE，范围 = '@' 之后到 '*' 之前
 *   自检 : "123456789" -> 0x29B1
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include "protocol_config.h"

typedef enum {
    PROTO_OK = 0,
    PROTO_ERR_FORMAT,
    PROTO_ERR_CRC,
    PROTO_ERR_TYPE,
    PROTO_ERR_OVERFLOW
} proto_status_t;

typedef enum {
    MSG_UNKNOWN = 0,
    /* 视觉 → 电控 */
    MSG_ACK,
    MSG_RESULT2,
    MSG_DISPLAY2,
    MSG_READY,
    MSG_HB,
    MSG_ERROR,
    MSG_HELLO,
    MSG_PONG,
    /* 电控 → 视觉（同样是合法帧，解析器必须认） */
    MSG_BEGIN,
    MSG_SCAN,
    MSG_VIEW,
    MSG_DONE,
    MSG_SHOWN,
    MSG_SYNC,
    MSG_STATE,
    MSG_STATE2
} msg_id_t;

typedef struct {
    char     src;                        /* 'C' / 'M' */
    uint16_t seq;                        /* 十进制数值 */
    char     type[12];                   /* 原始类型串，便于调试 */
    msg_id_t id;
    char     f[PROTO_FIELD_MAX][PROTO_FIELD_LEN];
    uint8_t  nf;
} proto_frame_t;

/* CRC-16/CCITT-FALSE */
uint16_t proto_crc16(const uint8_t *data, uint32_t len);

/* 解析一行（会就地修改 line）。返回 PROTO_OK 表示 CRC 与格式都通过。 */
proto_status_t proto_parse(char *line, proto_frame_t *out);

/* 组帧。返回写入长度，0 表示失败。fields 可为 NULL。 */
int proto_build(char *out, uint32_t cap, char src, uint16_t seq,
                const char *type, const char *const *fields, uint8_t nf);

/* 类型串 -> 枚举 */
msg_id_t proto_msg_id(const char *type);

/* 自检：CRC 标准向量 + 组帧/拆帧往返。返回 0 表示全部通过 */
int proto_selftest(void);

#endif /* PROTOCOL_H */
