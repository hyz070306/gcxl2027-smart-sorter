/**
 * @file  bsp_uart.c
 * @brief 两路串口 + 环形缓冲（RX 中断逐字节）
 *
 * 依赖 CubeMX 生成的 huart6 / huart5。若你改了串口实例，只改这里的两个 extern。
 */
#include "bsp_uart.h"
#include "stm32f4xx_hal.h"
#include <string.h>

#define UART_RING 256

struct bsp_uart_s {
    UART_HandleTypeDef *h;
    uint8_t  rx[UART_RING];
    volatile uint16_t head;      /* 写指针（中断里改） */
    volatile uint16_t tail;      /* 读指针（主循环里改） */
    uint8_t  byte;               /* 单字节接收缓冲 */
    volatile uint32_t err_cnt;   /* 硬件错误次数（ORE/FE/NE 等），联调观测用 */
};

extern UART_HandleTypeDef huart6;
extern UART_HandleTypeDef huart5;

static bsp_uart_t s_vision;
static bsp_uart_t s_screen;

static void uart_start(bsp_uart_t *u, UART_HandleTypeDef *h)
{
    u->h = h;
    u->head = u->tail = 0;
    (void)HAL_UART_Receive_IT(u->h, &u->byte, 1);
}

void bsp_uart_init_all(void)
{
    memset(&s_vision, 0, sizeof(s_vision));
    memset(&s_screen, 0, sizeof(s_screen));
    uart_start(&s_vision, &huart6);
    uart_start(&s_screen, &huart5);
}

bsp_uart_t *bsp_uart_vision(void) { return &s_vision; }
bsp_uart_t *bsp_uart_screen(void) { return &s_screen; }

/* 中断里调用：入队一个字节 */
static void uart_push(bsp_uart_t *u, uint8_t b)
{
    uint16_t next = (uint16_t)((u->head + 1u) % UART_RING);
    if (next == u->tail) return;          /* 满了就丢，别覆盖未读数据 */
    u->rx[u->head] = b;
    u->head = next;
}

int bsp_uart_write(bsp_uart_t *u, const uint8_t *buf, uint16_t len)
{
    if (u == NULL || u->h == NULL || buf == NULL) return -1;
    return (HAL_UART_Transmit(u->h, (uint8_t *)buf, len, 50) == HAL_OK) ? 0 : -1;
}

uint16_t bsp_uart_read(bsp_uart_t *u, uint8_t *buf, uint16_t cap)
{
    if (u == NULL || buf == NULL) return 0;
    uint16_t n = 0;
    while (n < cap && u->tail != u->head) {
        buf[n++] = u->rx[u->tail];
        u->tail = (uint16_t)((u->tail + 1u) % UART_RING);
    }
    return n;
}

/* HAL 的弱函数，这里覆盖它 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == s_vision.h) {
        uart_push(&s_vision, s_vision.byte);
        (void)HAL_UART_Receive_IT(s_vision.h, &s_vision.byte, 1);
    } else if (huart == s_screen.h) {
        uart_push(&s_screen, s_screen.byte);
        (void)HAL_UART_Receive_IT(s_screen.h, &s_screen.byte, 1);
    }
}

/* HAL 的弱函数：ORE/FE/NE 等硬件错误时 HAL 会停掉 RX（RxState 回 READY）。
 * 没有这个回调的话，一次插拔毛刺就让这路串口永久失聪（P0-3）。
 * 这里清标志、立即重启接收，并计数供联调观测。 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == s_vision.h) {
        s_vision.err_cnt++;
        (void)HAL_UART_AbortReceive(s_vision.h);
        (void)HAL_UART_Receive_IT(s_vision.h, &s_vision.byte, 1);
    } else if (huart == s_screen.h) {
        s_screen.err_cnt++;
        (void)HAL_UART_AbortReceive(s_screen.h);
        (void)HAL_UART_Receive_IT(s_screen.h, &s_screen.byte, 1);
    }
}

uint32_t bsp_uart_err_count(bsp_uart_t *u)
{
    return (u != NULL) ? u->err_cnt : 0u;
}
