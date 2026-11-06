/**
 * @file  test_boxmap.c
 * @brief 动态分箱测试
 */
#include "test_util.h"
#include "box_map.h"

int test_boxmap(void)
{
    box_map_t bm;

    /* 1) 同一特征必须始终拿到同一个盒 */
    boxmap_init(&bm);
    uint8_t b1 = boxmap_pick(&bm, 0x01);
    CHECK_EQ(b1, 1);
    CHECK_EQ(boxmap_pick(&bm, 0x01), 1);

    /* 2) 不同特征必须拿到不同盒 */
    uint8_t b2 = boxmap_pick(&bm, 0x02);
    CHECK_EQ(b2, 2);
    CHECK(b1 != b2);

    /* 3) 盒满 4 件后同类再来必须返回 0（跳过），不能塞第 5 件 */
    boxmap_init(&bm);
    CHECK_EQ(boxmap_pick(&bm, 3), 1);
    for (int i = 0; i < BOX_CAPACITY; i++) boxmap_commit(&bm, 1);
    CHECK_EQ(boxmap_count(&bm, 1), BOX_CAPACITY);
    CHECK_EQ(boxmap_pick(&bm, 3), 0);
    CHECK_EQ(bm.skipped, 1);

    /* 4) 六个盒被 6 类占满后，第 7 类必须返回 0 */
    boxmap_init(&bm);
    for (uint8_t f = 0; f < BOX_COUNT; f++) {
        uint8_t box = boxmap_pick(&bm, f);
        CHECK_EQ(box, (uint8_t)(f + 1));
        boxmap_commit(&bm, box);
    }
    CHECK_EQ(boxmap_pick(&bm, 6), 0);
    CHECK_EQ(boxmap_pick(&bm, 7), 0);
    CHECK_EQ(bm.skipped, 2);
    CHECK_EQ(bm.feat_used, BOX_COUNT);

    /* 5) 特征号越界要安全返回 0 */
    CHECK_EQ(boxmap_pick(&bm, FEATURE_SLOTS), 0);
    CHECK_EQ(boxmap_pick(&bm, 200), 0);

    /* 6) 空盒优先：第 2 类先来，应该进 1 号盒（第一个空盒） */
    boxmap_init(&bm);
    CHECK_EQ(boxmap_pick(&bm, 5), 1);
    CHECK_EQ(boxmap_pick(&bm, 9), 2);

    /* 7) 越界的 commit / count 不能崩 */
    boxmap_commit(&bm, 0);
    boxmap_commit(&bm, 99);
    CHECK_EQ(boxmap_count(&bm, 0), 0);
    CHECK_EQ(boxmap_count(&bm, 99), 0);
    CHECK_EQ(boxmap_count(&bm, 1), 0);

    /* 8) BOXMAP_FEATURE 宏编码 */
    CHECK_EQ(BOXMAP_FEATURE(3, 5), 0x35);
    CHECK_EQ(BOXMAP_FEATURE(0, 0), 0x00);
    CHECK_EQ(BOXMAP_FEATURE(1, 0), 0x10);

    return 0;
}
