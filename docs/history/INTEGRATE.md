# 接入工程步骤

> 历史存档：下文包含旧复制路径及过期配置状态，不作为当前操作步骤。日常开发见 [现行说明](../日常开发.md)。

> 前提：`E:\STM32_VSCode_workplace\SmartSorter_F407` 是 CubeMX 生成的 CMake 工程。
> **本文件里的命令和补丁都由你执行**，我只提供内容。

---

## 第 0 步：先在 CubeMX 里配好外设（不做这步，编不过）

当前 `.ioc` 是 HSI 16 MHz、无 PLL，且只开了 GPIO/EXTI/DMA/RCC。需要补：

| # | 外设 | 配置 | 引脚 |
|---|---|---|---|
| 1 | RCC | HSE 25 MHz 晶振 → PLL → **SYSCLK 168 MHz**、AHB 168、APB1 42、APB2 84、Flash Latency 5 | PH0/PH1 |
| 2 | USART6 | Asynchronous, **115200 8N1**, 开 NVIC | PC6(TX)/PC7(RX) |
| 3 | UART5 | Asynchronous, 115200 8N1（**淘晶驰出厂默认 9600，需在 USART 屏工程里改成 115200**）, 开 NVIC | PC12(TX)/PD2(RX) 板载串口屏接口 |
| 4 | TIM4 | PWM Generation CH1/CH2，**PSC=83, ARR=19999**（1 MHz 计数 → 50 Hz） | PD12/PD13 |
| 5 | TIM1 | PWM Generation **CH1/CH3**，**PSC=0, ARR=11199**（15 kHz）。**PA9 不配成 TIM 通道** | PA8/PA10 |
| 6 | TIM8 | PWM Generation CH1（PI5），PSC=83；**打开 TIM8 更新中断** | PI5 |
| 7 | ADC1 | IN1，12 bit，软件触发；**采样时间选 480 cycles**（高阻分压） | PA1 |
| 8 | GPIO 输出 | **PA9（M1 方向）**、PG12（M2 方向）、PE1（步进 DIR）、PE0（步进 nEN，**默认高**）、PB12（补光，**默认低**） | — |
| 9 | GPIO 输入 | 启动键 PE2、原点/末端限位 PB0/PB1、夹取确认 PB2、入盒检测 PC8（上拉；按 `bsp_sensor.c` 里的宏改） | 见代码 |
| 10 | SYS | Debug = **Serial Wire**（别选 JTAG，会占 PB3/PB4） | PA13/PA14 |

> **更正（2026-11-04，按 `bsp_motor.c` 代码核对）**：v2 资源分配文档写"PA9 = TIM1_CH2 PWM"，但代码里 PA9 是 **M1 的 GPIO 方向脚**（DRV8871 PH/EN 接法），CubeMX 里必须配成 **GPIO_Output**，TIM1 只开 CH1/CH3。

> 配置完记得 **Generate Code**，之后 `cmake/stm32cubemx/CMakeLists.txt` 会自动把
> `stm32f4xx_hal_uart.c / hal_tim.c / hal_adc.c` 加进编译列表。

---

## 第 1 步：把源码复制进工程

```powershell
$src = 'E:\2027工创赛\电控\firmware'
$dst = 'E:\STM32_VSCode_workplace\SmartSorter_F407'
robocopy $src\App  $dst\App  /E /XC /XN /XO
robocopy $src\Comm $dst\Comm /E /XC /XN /XO
robocopy $src\Bsp  $dst\Bsp  /E /XC /XN /XO
```

复制后工程根目录应该有 `App/  Comm/  Bsp/` 三个文件夹。

---

## 第 2 步：改顶层 `CMakeLists.txt`

打开工程根目录的 `CMakeLists.txt`，把下面两段分别贴到
`# Add sources to executable` 和 `# Add user defined include paths` 的位置（原文件里已经有这两行注释）。

历史片段见 [`integration/CMakeLists.snippet.txt`](integration/CMakeLists.snippet.txt)。

> 只改**顶层** `CMakeLists.txt`。`cmake/stm32cubemx/CMakeLists.txt` 是 CubeMX 生成的，
> 每次 Generate Code 都会被覆盖。

---

## 第 3 步：改 `Core/Src/main.c`（3 行，都在 USER CODE 区）

历史片段见 [`integration/main_patch.txt`](integration/main_patch.txt)。

---

## 第 4 步：让 `printf` 有输出

CubeMX 生成的 `syscalls.c` 里 `_write()` 是空实现。在 `Core/Src/syscalls.c` 的
`/* USER CODE BEGIN */` 区加一个重定向（或者直接改 `_write`）：

```c
/* 放在 syscalls.c 顶部 */
extern int bsp_uart_write(bsp_uart_t *u, const uint8_t *buf, uint16_t len);
extern bsp_uart_t *bsp_uart_screen(void);

int _write(int file, char *ptr, int len)
{
    (void)file;
    return bsp_uart_write(bsp_uart_screen(), (const uint8_t *)ptr, (uint16_t)len) == 0 ? len : -1;
}
```

这样 `printf` 从屏幕口出来，用 USB-TTL 接上看日志。

---

## 第 5 步：编译

```powershell
cd E:\STM32_VSCode_workplace\SmartSorter_F407
cmake --preset Debug
cmake --build build/Debug
```

或者直接用 VSCode 的 CMake Tools 状态栏 Build。

**预期**：能编过并生成 `.elf`。第一次大概率会有几处 `huart6/htim1/...` 名字对不上——
那些名字取决于你在 CubeMX 里给外设起的名字，改 `bsp_*.c` 顶部的 `extern` 即可。

---

## 常见坑

| 现象 | 原因 | 处理 |
|---|---|---|
| `undefined reference to huart6` | CubeMX 里没启用 USART6 | 回第 0 步 |
| `HAL_UART_MODULE_ENABLED` 未定义 | 同上，`hal_conf.h` 是生成的 | 同上 |
| 编译通过但串口没数据 | `_write` 没重定向 | 第 4 步 |
| `printf` 卡死 | `_write` 里用阻塞发送且长度过大 | 改成超时 50 ms（`bsp_uart_write` 已带） |
| 电机不动 | TIM1 通道没 Start 或 DIR 脚没配 | 看 `bsp_motor_init()` |
| 步进只响不走 | 共阳/共阴接反，脉冲极性要反相 | 见 `bsp_stepper.h` 注释 |
