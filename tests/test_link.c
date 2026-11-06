/**
 * @file  test_link.c
 * @brief 链路层测试：半包、粘包、去重、超长行、重发
 */
#include "test_util.h"
#include "link.h"
#include <string.h>

/* ---- 假串口：把写出去的东西记下来 ---- */
static char  g_tx[4096];
static int   g_tx_len;

static int fake_write(const uint8_t *buf, uint16_t len, void *user)
{
    (void)user;
    if (g_tx_len + len >= (int)sizeof(g_tx)) return -1;
    memcpy(g_tx + g_tx_len, buf, len);
    g_tx_len += len;
    return 0;
}

/* ---- 收帧计数 ---- */
static int g_rx_count;
static proto_frame_t g_last;
static uint16_t g_seen_seqs[16];

static void on_frame(const proto_frame_t *fr, void *user)
{
    (void)user;
    if (g_rx_count < 16) g_seen_seqs[g_rx_count] = fr->seq;
    g_last = *fr;
    g_rx_count++;
}

int test_link(void)
{
    static link_t lk;
    link_io_t io = { fake_write, NULL };

    /* 1) 正常整帧 */
    g_rx_count = 0; g_tx_len = 0;
    link_init(&lk, &io, on_frame, NULL);
    {
        const char *s = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,200,-300,950*9851\r\n";
        link_feed(&lk, (const uint8_t *)s, (uint16_t)strlen(s));
    }
    CHECK_EQ(g_rx_count, 1);
    CHECK_EQ(g_last.id, MSG_RESULT2);
    CHECK_EQ(lk.rx_frames, 1);

    /* 2) 同一 SEQ 再来一次 → 必须被去重 */
    {
        const char *s = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,200,-300,950*9851\r\n";
        link_feed(&lk, (const uint8_t *)s, (uint16_t)strlen(s));
    }
    CHECK_EQ(g_rx_count, 1);
    CHECK_EQ(lk.rx_dup, 1);

    /* 3) 半包：分三次喂 */
    g_rx_count = 0;
    link_init(&lk, &io, on_frame, NULL);
    {
        const char *s1 = "@V1,M,00";
        const char *s2 = "0D,READY,IDLE*AC36";
        const char *s3 = "\r\n";
        link_feed(&lk, (const uint8_t *)s1, (uint16_t)strlen(s1));
        CHECK_EQ(g_rx_count, 0);
        link_feed(&lk, (const uint8_t *)s2, (uint16_t)strlen(s2));
        CHECK_EQ(g_rx_count, 0);
        link_feed(&lk, (const uint8_t *)s3, (uint16_t)strlen(s3));
    }
    CHECK_EQ(g_rx_count, 1);
    CHECK_EQ(g_last.id, MSG_READY);

    /* 4) 粘包：两帧连在一包里 */
    g_rx_count = 0;
    link_init(&lk, &io, on_frame, NULL);
    {
        const char *s =
            "@V1,M,000D,READY,IDLE*AC36\r\n"
            "@V1,M,000A,ACK,1,BEGIN*8640\r\n";
        link_feed(&lk, (const uint8_t *)s, (uint16_t)strlen(s));
    }
    CHECK_EQ(g_rx_count, 2);

    /* 5) 坏 CRC 必须被丢，且不计入成功帧 */
    g_rx_count = 0;
    link_init(&lk, &io, on_frame, NULL);
    {
        const char *s = "@V1,M,000B,RESULT2,1,1,OK,1,A,100,201,-300,950*9851\r\n";
        link_feed(&lk, (const uint8_t *)s, (uint16_t)strlen(s));
    }
    CHECK_EQ(g_rx_count, 0);
    CHECK_EQ(lk.rx_bad, 1);

    /* 6) 超长行不能把缓冲写爆，且下一帧仍能正常收 */
    g_rx_count = 0;
    link_init(&lk, &io, on_frame, NULL);
    {
        char big[600];
        memset(big, 'A', sizeof(big));
        big[sizeof(big) - 1] = '\n';
        link_feed(&lk, (const uint8_t *)big, (uint16_t)sizeof(big));

        const char *s = "@V1,M,000D,READY,IDLE*AC36\r\n";
        link_feed(&lk, (const uint8_t *)s, (uint16_t)strlen(s));
    }
    CHECK_EQ(g_rx_count, 1);
    CHECK_EQ(g_last.id, MSG_READY);

    /* 7) 发送：SEQ 自增，内容与文档一致；重发要拿到同样字节 */
    g_tx_len = 0;
    link_init(&lk, &io, on_frame, NULL);
    {
        const char *f1[] = { "1" };
        uint16_t seq = link_send(&lk, 'C', "BEGIN", f1, 1);
        CHECK_EQ(seq, 1);
        CHECK(strcmp(g_tx, "@V1,C,0001,BEGIN,1*C831\r\n") == 0);

        g_tx_len = 0;
        CHECK_EQ(link_retry(&lk, seq), 0);
        CHECK(strcmp(g_tx, "@V1,C,0001,BEGIN,1*C831\r\n") == 0);

        link_release(&lk, seq);

        g_tx_len = 0;
        const char *f2[] = { "1", "1", "2500" };
        uint16_t seq2 = link_send(&lk, 'C', "SCAN", f2, 3);
        CHECK_EQ(seq2, 2);
        CHECK(strcmp(g_tx, "@V1,C,0002,SCAN,1,1,2500*FE4D\r\n") == 0);
    }

    /* 8) 没有 io 时必须安全返回 0，不能崩 */
    {
        static link_t lk2;
        link_init(&lk2, NULL, NULL, NULL);
        const char *f[] = { "1" };
        CHECK_EQ(link_send(&lk2, 'C', "BEGIN", f, 1), 0);
        link_feed(&lk2, (const uint8_t *)"x\n", 2);
    }

    return 0;
}
