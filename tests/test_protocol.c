/**
 * @file  test_protocol.c
 * @brief 协议层测试：CRC、视觉文档 8 条示例逐字节比对、坏帧拒绝
 */
#include "test_util.h"
#include "protocol.h"
#include <string.h>

int test_protocol(void)
{
    /* 1) 内部自检（含 CRC 标准向量与文档报文） */
    CHECK_EQ(proto_selftest(), 0);

    /* 2) 逐条比对视觉文档给出的 8 帧（含中文名那条） */
    const uint16_t doc_seqs[] = { 0x0001, 0x000A, 0x0002, 0x000B,
                                  0x0003, 0x000C, 0x0004, 0x000D };
    const char *doc_frames[] = {
        "@V1,C,0001,BEGIN,1*C831\r\n",
        "@V1,M,000A,ACK,1,BEGIN*8640\r\n",
        "@V1,C,0002,SCAN,1,1,2500*FE4D\r\n",
        "@V1,M,000B,RESULT2,1,1,OK,1,A,100,200,-300,950*9851\r\n",
        "@V1,C,0003,DONE,1,1,1,OK*7B73\r\n",
        "@V1,M,000C,DISPLAY2,1,1,1,1,1,"
        "E7BAA2E889B2E6ADA3E696B9E4BD9341*E284\r\n",
        "@V1,C,0004,SHOWN,1,1*B24B\r\n",
        "@V1,M,000D,READY,IDLE*AC36\r\n",
    };

    for (unsigned i = 0; i < sizeof(doc_frames) / sizeof(doc_frames[0]); i++) {
        char buf[PROTO_LINE_MAX];
        strncpy(buf, doc_frames[i], sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';

        proto_frame_t fr;
        proto_status_t st = proto_parse(buf, &fr);
        CHECK_EQ(st, PROTO_OK);
        CHECK_EQ(fr.seq, doc_seqs[i]);
    }

    /* 3) 视觉侧 RESULT2 的字段必须按位对上 */
    {
        char buf[] = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,200,-300,950*9851";
        proto_frame_t fr;
        CHECK_EQ(proto_parse(buf, &fr), PROTO_OK);
        CHECK_EQ(fr.id, MSG_RESULT2);
        CHECK_EQ(fr.src, 'M');
        CHECK_EQ(fr.nf, 9);
        CHECK(strcmp(fr.f[2], "OK") == 0);
        CHECK(strcmp(fr.f[4], "A") == 0);
        CHECK(strcmp(fr.f[5], "100") == 0);
        CHECK(strcmp(fr.f[7], "-300") == 0);   /* 负数坐标必须保留符号 */
        CHECK(strcmp(fr.f[8], "950") == 0);
    }

    /* 4) CRC 错一个字符必须被拒 */
    {
        char bad[] = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,201,-300,950*9851";
        proto_frame_t fr;
        CHECK_EQ(proto_parse(bad, &fr), PROTO_ERR_CRC);
    }

    /* 5) 缺 CRC / 缺 '@' / 缺字段 */
    {
        proto_frame_t fr;
        char a[] = "@V1,C,0001,BEGIN,1";
        CHECK_EQ(proto_parse(a, &fr), PROTO_ERR_FORMAT);

        char b[] = "V1,C,0001,BEGIN,1*C831";
        CHECK_EQ(proto_parse(b, &fr), PROTO_ERR_FORMAT);

        /* CRC 错的优先级高于字段不足 */
        char c[] = "@V1,C,0001*ABCD";
        CHECK_EQ(proto_parse(c, &fr), PROTO_ERR_CRC);

        /* 字段不够但 CRC 正确 → 格式错 */
        char d[32];
        uint16_t crc = proto_crc16((const uint8_t *)"V1,C", 4);
        snprintf(d, sizeof(d), "@V1,C*%04X", (unsigned)crc);
        CHECK_EQ(proto_parse(d, &fr), PROTO_ERR_FORMAT);
    }

    /* 6) 组帧输出的字节数必须与 strlen 一致（含 \r\n） */
    {
        char out[PROTO_LINE_MAX];
        const char *f1[] = { "1", "1", "2500" };
        int n = proto_build(out, sizeof(out), 'C', 0x0002, "SCAN", f1, 3);
        CHECK(n > 0);
        CHECK_EQ((size_t)n, strlen(out));
        CHECK(strcmp(out, "@V1,C,0002,SCAN,1,1,2500*FE4D\r\n") == 0);
    }

    return 0;
}
