/**
 * @file  test_integration.c
 * @brief 集成路径测试：原始报文 -> proto_parse -> display_model_fill
 *
 * 由 05_通信链路审查与协作清单.md P0-1 催生：原 471 项测试里，
 * display 测试直接调 display_hex_to_utf8()，绕过了 proto_parse() 的
 * 字段截断，导致"单元测试绿、集成路径红"。本文件走真实路径：
 * 文档原报文一字不改进来，端到端断言。
 */
#include "test_util.h"
#include "protocol.h"
#include "display_model.h"
#include <string.h>

/* Parse the historical protocol examples to check their full field width. */
static int to_u16(const char *p, uint16_t *out)
{
    uint32_t v = 0;
    if (p == NULL || *p == '\0') return -1;
    while (*p) {
        if (*p < '0' || *p > '9') return -1;
        v = v * 10u + (uint32_t)(*p - '0');
        if (v > 65535u) return -1;
        p++;
    }
    *out = (uint16_t)v;
    return 0;
}

int test_integration(void)
{
    /* ------------------------------------------------------------------
     * 用例 1（P0-1 回归主用例）：视觉文档附录的 DISPLAY2 原报文，
     * 名称 = 5 汉字 + 1 个 ASCII 字母 = 16 字节 = 32 hex 字符。
     * 旧代码 PROTO_FIELD_LEN=24 会截断，本用例曾在真实路径上失败。
     * ------------------------------------------------------------------ */
    {
        char line[] = "@V1,M,000C,DISPLAY2,1,1,1,1,1,E7BAA2E889B2E6ADA3E696B9E4BD9341*E284";
        proto_frame_t fr;

        CHECK_EQ(proto_parse(line, &fr), PROTO_OK);
        CHECK_EQ(fr.id, MSG_DISPLAY2);
        CHECK_EQ(fr.nf, 6);
        CHECK_EQ((int)strlen(fr.f[5]), 32);            /* 完整 32 字符，未被截断 */

        /* Check the legacy payload before passing display data to the model. */
        vision_display_t in;
        memset(&in, 0, sizeof(in));
        uint16_t v = 0;
        CHECK_EQ(to_u16(fr.f[3], &v), 0); in.image_id = (uint8_t)v;
        CHECK_EQ(to_u16(fr.f[4], &v), 0); in.total = v;
        CHECK(display_hex_to_utf8(fr.f[5], in.name_utf8, sizeof(in.name_utf8)) > 0);

        CHECK_EQ(in.total, 1);
        CHECK_EQ(in.image_id, 1);
        in.image_id = 2; /* X5 reserves 1 for the waiting image. */

        display_item_t it;
        display_model_init(&it);
        CHECK_EQ(display_model_fill(&it, &in, in.total), 1);   /* 真实路径必须成功 */
        CHECK_EQ(it.index, 1);
        CHECK(strcmp(it.name, "红色正方体A") == 0);

        const char *missing = NULL;
        CHECK_EQ(display_model_check(&it, &missing), 1);
        CHECK(missing == NULL);

        char txt[96];
        CHECK(display_format_line(&it, txt, sizeof(txt)) > 0);
        CHECK(strstr(txt, "红色正方体A") != NULL);
    }

    /* ------------------------------------------------------------------
     * 用例 2：全 6 类货物名称（A–F）都过一遍真实路径。
     * 红色正方体A/B、蓝色圆柱体C/D、绿色三棱柱E/F，均 5 汉字 + 1 ASCII = 32 hex。
     * ------------------------------------------------------------------ */
    {
        static const char *names[6] = {
            "\xe7\xba\xa2\xe8\x89\xb2\xe6\xad\xa3\xe6\x96\xb9\xe4\xbd\x93" "A",
            "\xe7\xba\xa2\xe8\x89\xb2\xe6\xad\xa3\xe6\x96\xb9\xe4\xbd\x93" "B",
            "\xe8\x93\x9d\xe8\x89\xb2\xe5\x9c\x86\xe6\x9f\xb1\xe4\xbd\x93" "C",
            "\xe8\x93\x9d\xe8\x89\xb2\xe5\x9c\x86\xe6\x9f\xb1\xe4\xbd\x93" "D",
            "\xe7\xbb\xbf\xe8\x89\xb2\xe4\xb8\x89\xe6\xa3\xb1\xe6\x9f\xb1" "E",
            "\xe7\xbb\xbf\xe8\x89\xb2\xe4\xb8\x89\xe6\xa3\xb1\xe6\x9f\xb1" "F",
        };
        static const char *hexes[6] = {
            "E7BAA2E889B2E6ADA3E696B9E4BD9341",
            "E7BAA2E889B2E6ADA3E696B9E4BD9342",
            "E8939DE889B2E59C86E69FB1E4BD9343",
            "E8939DE889B2E59C86E69FB1E4BD9344",
            "E7BBBFE889B2E4B889E6A3B1E69FB145",
            "E7BBBFE889B2E4B889E6A3B1E69FB146",
        };
        for (int i = 0; i < 6; i++) {
            char payload[176];
            snprintf(payload, sizeof(payload),
                     "V1,M,0010,DISPLAY2,1,%d,1,%d,%d,%s",
                     i + 1, i + 2, i + 1, hexes[i]);
            uint16_t crc = proto_crc16((const uint8_t *)payload, (uint32_t)strlen(payload));

            char line[192];
            snprintf(line, sizeof(line), "@%s*%04X\r\n", payload, crc);

            proto_frame_t fr;
            CHECK_EQ(proto_parse(line, &fr), PROTO_OK);

            vision_display_t in;
            memset(&in, 0, sizeof(in));
            uint16_t v = 0;
            CHECK_EQ(to_u16(fr.f[3], &v), 0); in.image_id = (uint8_t)v;
            CHECK_EQ(to_u16(fr.f[4], &v), 0); in.total = v;
            CHECK(display_hex_to_utf8(fr.f[5], in.name_utf8, sizeof(in.name_utf8)) > 0);

            display_item_t it;
            display_model_init(&it);
            CHECK_EQ(display_model_fill(&it, &in, in.total), 1);
            CHECK(strcmp(it.name, names[i]) == 0);       /* 六类名称逐一比对 */
        }
    }

    /* ------------------------------------------------------------------
     * 用例 3：SCAN 组帧的 timeout_ms 字段必须是 2500（P0-4 回归）。
     * 用文档示例对照：@V1,C,0002,SCAN,1,1,2500*FE4D（不含 CRLF）
     * ------------------------------------------------------------------ */
    {
        char out[96];
        char tmo[8];
        snprintf(tmo, sizeof(tmo), "%u", (unsigned)T_SCAN_TIMEOUT_MS);
        const char *fields[] = { "1", "1", tmo };
        int n = proto_build(out, sizeof(out), 'C', 0x0002, "SCAN", fields, 3);
        CHECK_EQ(n, 31);                                    /* 29 字符 + CR + LF */
        CHECK_EQ((int)strncmp(out, "@V1,C,0002,SCAN,1,1,2500*FE4D", 29), 0);
        CHECK_EQ((unsigned char)out[29], '\r');
        CHECK_EQ((unsigned char)out[30], '\n');
    }

    /* ------------------------------------------------------------------
     * 用例 4：proto_selftest 连续调用两次都必须通过。
     * 防止示例报文被改成 static 后遭 proto_parse 就地改写，第二次失败。
     * ------------------------------------------------------------------ */
    {
        CHECK_EQ(proto_selftest(), 0);
        CHECK_EQ(proto_selftest(), 0);
    }

    return g_fails ? 1 : 0;
}
