/**
 * @file  test_display.c
 * @brief 屏显四项模型测试（含中文名十六进制解码）
 */
#include "test_util.h"
#include "display_model.h"
#include <string.h>

int test_display(void)
{
    char out[64];

    /* 1) 视觉文档里那条 DISPLAY2 的中文名，必须解出"红色正方体A" */
    {
        int n = display_hex_to_utf8("E7BAA2E889B2E6ADA3E696B9E4BD9341",
                                    out, sizeof(out));
        CHECK_EQ(n, 16);                       /* 红(3)色(3)正(3)方(3)体(3)A(1) */
        CHECK(strcmp(out, "红色正方体A") == 0);
    }

    /* 2) 非法输入 */
    CHECK(display_hex_to_utf8(NULL, out, sizeof(out)) < 0);
    CHECK(display_hex_to_utf8("ABC", out, sizeof(out)) < 0);      /* 奇数长度 */
    CHECK(display_hex_to_utf8("E7ZZ", out, sizeof(out)) < 0);     /* 非十六进制 */
    CHECK(display_hex_to_utf8("", out, sizeof(out)) < 0);         /* 空串 */
    CHECK(display_hex_to_utf8("4100", out, sizeof(out)) < 0);     /* 内嵌 NUL */
    CHECK(display_hex_to_utf8("E7BAA2E889B2E6ADA3E696B9E4BD9341",
                              out, 4) < 0);                       /* 缓冲不够 */

    /* 3) 完整填装：四项齐全 */
    {
        sm_input_t in;
        memset(&in, 0, sizeof(in));
        in.total = 3;
        in.image_id = 2;
        strcpy(in.name_hex, "E7BAA2E889B2E6ADA3E696B9E4BD9341");

        display_item_t it;
        display_model_init(&it);
        CHECK_EQ(display_model_fill(&it, &in, 3), 1);
        CHECK_EQ(it.index, 3);
        CHECK_EQ(it.total, 3);
        CHECK_EQ(it.image_id, 2);
        CHECK(strcmp(it.name, "红色正方体A") == 0);

        const char *missing = NULL;
        CHECK_EQ(display_model_check(&it, &missing), 1);
        CHECK(missing == NULL);

        CHECK(display_format_line(&it, out, sizeof(out)) > 0);
        CHECK(strstr(out, "红色正方体A") != NULL);
    }

    /* 4) 缺项必须判为不完整，并指出缺哪项 */
    {
        display_item_t it;
        sm_input_t in;
        memset(&in, 0, sizeof(in));
        in.total = 1;
        in.image_id = 0;                        /* 缺图片 */
        strcpy(in.name_hex, "41");

        display_model_init(&it);
        CHECK_EQ(display_model_fill(&it, &in, 1), 0);

        const char *missing = NULL;
        CHECK_EQ(display_model_check(&it, &missing), 0);
        CHECK(strcmp(missing, "图片") == 0);
    }

    /* 5) 序号为 0 也要判不合法（序号从 1 开始） */
    {
        display_item_t it;
        sm_input_t in;
        memset(&in, 0, sizeof(in));
        in.total = 1;
        in.image_id = 1;
        strcpy(in.name_hex, "41");

        display_model_init(&it);
        CHECK_EQ(display_model_fill(&it, &in, 0), 0);
    }

    return 0;
}
