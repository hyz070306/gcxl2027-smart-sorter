/**
 * @file  protocol.c
 * @brief SORT2 2.0.0 帧编解码实现
 */
#include "protocol.h"
#include <string.h>
#include <stdio.h>

/* ---------------------------------------------------------------- CRC */

uint16_t proto_crc16(const uint8_t *data, uint32_t len)
{
    uint16_t crc = 0xFFFFu;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (uint8_t b = 0; b < 8u; b++) {
            if (crc & 0x8000u) {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

/* ---------------------------------------------------------------- 工具 */

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int hex4(const char *s, uint16_t *out)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        int h = hex_val(s[i]);
        if (h < 0) return -1;
        v = (v << 4) | h;
    }
    *out = (uint16_t)v;
    return 0;
}

msg_id_t proto_msg_id(const char *type)
{
    if (type == NULL)                  return MSG_UNKNOWN;
    if (strcmp(type, "ACK") == 0)      return MSG_ACK;
    if (strcmp(type, "RESULT2") == 0)  return MSG_RESULT2;
    if (strcmp(type, "DISPLAY2") == 0) return MSG_DISPLAY2;
    if (strcmp(type, "READY") == 0)    return MSG_READY;
    if (strcmp(type, "HB") == 0)       return MSG_HB;
    if (strcmp(type, "ERROR") == 0)    return MSG_ERROR;
    if (strcmp(type, "HELLO") == 0)    return MSG_HELLO;
    if (strcmp(type, "PONG") == 0)     return MSG_PONG;
    if (strcmp(type, "BEGIN") == 0)    return MSG_BEGIN;
    if (strcmp(type, "SCAN") == 0)     return MSG_SCAN;
    if (strcmp(type, "VIEW") == 0)     return MSG_VIEW;
    if (strcmp(type, "DONE") == 0)     return MSG_DONE;
    if (strcmp(type, "SHOWN") == 0)    return MSG_SHOWN;
    if (strcmp(type, "SYNC") == 0)     return MSG_SYNC;
    if (strcmp(type, "STATE") == 0)    return MSG_STATE;
    if (strcmp(type, "STATE2") == 0)   return MSG_STATE2;
    return MSG_UNKNOWN;
}

/* ---------------------------------------------------------------- 解析 */

proto_status_t proto_parse(char *line, proto_frame_t *out)
{
    if (line == NULL || out == NULL) return PROTO_ERR_FORMAT;

    memset(out, 0, sizeof(*out));

    /* 去尾部空白 */
    size_t n = strlen(line);
    while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == '\n' || line[n - 1] == ' ')) {
        line[--n] = '\0';
    }
    if (n < 8 || line[0] != '@') return PROTO_ERR_FORMAT;

    /* 定位 CRC */
    char *star = strrchr(line, '*');
    if (star == NULL) return PROTO_ERR_FORMAT;
    if ((size_t)(star - line) + 5u != n) return PROTO_ERR_FORMAT;   /* "*XXXX" 恰 5 字节 */

    uint16_t crc_rx = 0;
    if (hex4(star + 1, &crc_rx) != 0) return PROTO_ERR_FORMAT;

    uint16_t crc_calc = proto_crc16((const uint8_t *)(line + 1), (uint32_t)(star - line - 1));
    if (crc_calc != crc_rx) return PROTO_ERR_CRC;

    *star = '\0';                    /* 截断成 "@V1,C,0001,BEGIN,1" */

    /* 逐字段切分 */
    char *p = line + 1;              /* 跳过 '@' */
    char *tok[PROTO_FIELD_MAX + 6];  /* V1 + SRC + SEQ + TYPE + 字段 */
    uint8_t ntok = 0;

    char *save = p;
    while (save != NULL && ntok < (uint8_t)(sizeof(tok) / sizeof(tok[0]))) {
        tok[ntok++] = save;
        save = strchr(save, ',');
        if (save != NULL) {
            *save = '\0';
            save++;
        }
    }
    if (ntok < 4) return PROTO_ERR_FORMAT;
    if (save != NULL) return PROTO_ERR_OVERFLOW;

    /* V1 / SRC / SEQ / TYPE */
    if (strcmp(tok[0], "V1") != 0) return PROTO_ERR_FORMAT;

    if (strlen(tok[1]) != 1u || (tok[1][0] != 'C' && tok[1][0] != 'M'))
        return PROTO_ERR_FORMAT;
    out->src = tok[1][0];

    if (strlen(tok[2]) != 4u || hex4(tok[2], &out->seq) != 0)
        return PROTO_ERR_FORMAT;

    if (strlen(tok[3]) >= sizeof(out->type)) return PROTO_ERR_OVERFLOW;
    strncpy(out->type, tok[3], sizeof(out->type) - 1);
    out->id = proto_msg_id(out->type);
    if (out->id == MSG_UNKNOWN) return PROTO_ERR_TYPE;

    for (uint8_t i = 4; i < ntok; i++) {
        uint8_t fi = (uint8_t)(i - 4);
        if (fi >= PROTO_FIELD_MAX) return PROTO_ERR_OVERFLOW;
        if (strlen(tok[i]) >= PROTO_FIELD_LEN) return PROTO_ERR_OVERFLOW;
        strncpy(out->f[fi], tok[i], PROTO_FIELD_LEN - 1);
        out->nf++;
    }
    return PROTO_OK;
}

/* ---------------------------------------------------------------- 组帧 */

int proto_build(char *out, uint32_t cap, char src, uint16_t seq,
                const char *type, const char *const *fields, uint8_t nf)
{
    if (out == NULL || type == NULL || cap < 16) return 0;

    int len = snprintf(out, cap, "@V1,%c,%04X,%s", src, (unsigned)seq, type);
    if (len < 0 || (uint32_t)len >= cap) return 0;

    for (uint8_t i = 0; i < nf; i++) {
        int w = snprintf(out + len, cap - (uint32_t)len, ",%s",
                         (fields && fields[i]) ? fields[i] : "");
        if (w < 0 || (uint32_t)(len + w) >= cap) return 0;
        len += w;
    }

    uint16_t crc = proto_crc16((const uint8_t *)(out + 1), (uint32_t)(len - 1));
    int w = snprintf(out + len, cap - (uint32_t)len, "*%04X\r\n", (unsigned)crc);
    if (w < 0 || (uint32_t)(len + w) >= cap) return 0;

    return len + w;
}

/* ---------------------------------------------------------------- 自检 */

int proto_selftest(void)
{
    /* 三个大缓冲移到静态区：本函数只在 app_init() 调用一次、非重入。
     * 放栈上时 ARM -fstack-usage 实测帧 1384 B > _Min_Stack_Size(0x400)，
     * 启动即越界（会先压进 0x200 的 heap 预留区，靠布局运气不炸）。
     * 注意：example/bad/disp 必须保持局部——proto_parse() 会就地改写它们，
     * 改成 static 会让第二次调用解析到被截断的字符串。 */
    static proto_frame_t fr;
    static char buf[PROTO_LINE_MAX];
    static char buf2[PROTO_LINE_MAX];

    /* 1) CRC 标准向量 */
    const char *vec = "123456789";
    if (proto_crc16((const uint8_t *)vec, 9) != 0x29B1u) return 1;

    /* 2) 接口文档里的示例报文必须能原样解析出来 */
    char example[] = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,200,-300,950*9851";
    if (proto_parse(example, &fr) != PROTO_OK)                  return 2;
    if (fr.id != MSG_RESULT2)                                  return 3;
    if (fr.seq != 0x000B)                                      return 4;
    if (fr.nf != 9)                                            return 5;
    if (strcmp(fr.f[2], "OK") != 0 || strcmp(fr.f[4], "A") != 0) return 6;

    /* 3) 改一个字节必须被 CRC 拦住 */
    char bad[] = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,201,-300,950*9851";
    if (proto_parse(bad, &fr) != PROTO_ERR_CRC)                return 7;

    /* 4) 组帧 -> 拆帧 往返一致 */
    const char *flds[] = {"1", "2", "OK", "3", "C", "120", "45", "0", "880"};
    int len = proto_build(buf, sizeof(buf), 'C', 0x0102, "RESULT2", flds, 9);
    if (len <= 0)                                              return 8;
    if (proto_parse(buf, &fr) != PROTO_OK)                     return 9;
    if (fr.seq != 0x0102 || fr.nf != 9)                        return 10;
    if (strcmp(fr.f[3], "3") != 0 || strcmp(fr.f[8], "880") != 0) return 11;

    /* 5) 电控侧命令必须与视觉文档逐字节一致（含 CRC） */
    const char *bg[] = {"1"};
    if (proto_build(buf2, sizeof(buf2), 'C', 0x0001, "BEGIN", bg, 1) <= 0) return 12;
    if (strcmp(buf2, "@V1,C,0001,BEGIN,1*C831\r\n") != 0)      return 13;

    const char *sc[] = {"1", "1", "2500"};
    if (proto_build(buf2, sizeof(buf2), 'C', 0x0002, "SCAN", sc, 3) <= 0) return 14;
    if (strcmp(buf2, "@V1,C,0002,SCAN,1,1,2500*FE4D\r\n") != 0) return 15;

    const char *dn[] = {"1", "1", "1", "OK"};
    if (proto_build(buf2, sizeof(buf2), 'C', 0x0003, "DONE", dn, 4) <= 0) return 16;
    if (strcmp(buf2, "@V1,C,0003,DONE,1,1,1,OK*7B73\r\n") != 0) return 17;

    /* 6) 视觉侧的 DISPLAY2（带中文名称的十六进制）必须能解析 */
    char disp[] = "@V1,M,000C,DISPLAY2,1,1,1,1,1,"
                  "E7BAA2E889B2E6ADA3E696B9E4BD9341*E284";
    if (proto_parse(disp, &fr) != PROTO_OK)                    return 18;
    if (fr.id != MSG_DISPLAY2 || fr.nf != 6)                   return 19;

    return 0;
}
