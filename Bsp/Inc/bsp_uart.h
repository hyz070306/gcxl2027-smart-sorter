/**
 * @file  bsp_uart.h
 * @brief 两路串口：视觉口（USART6，PC6/PC7）、屏幕口（UART5，PC12/PD2 板载串口屏接口）
 *
 * 实现方式：每路一个环形缓冲，HAL_UART_RxCpltCallback 里逐字节入队，
 * 主循环用 bsp_uart_read() 取走。不做行切分——那是 link 层的事。
 */
#ifndef BSP_UART_H
#define BSP_UART_H

#include <stdint.h>

typedef struct bsp_uart_s bsp_uart_t;

void         bsp_uart_init_all(void);
bsp_uart_t  *bsp_uart_vision(void);   /* USART6 */
bsp_uart_t  *bsp_uart_screen(void);   /* UART5 */

int          bsp_uart_write(bsp_uart_t *u, const uint8_t *buf, uint16_t len);
uint16_t     bsp_uart_read(bsp_uart_t *u, uint8_t *buf, uint16_t cap);
uint32_t     bsp_uart_err_count(bsp_uart_t *u);   /* 硬件错误累计（ORE/FE/NE），联调观测用 */

#endif /* BSP_UART_H */
