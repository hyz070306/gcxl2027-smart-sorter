/**
 * @file  bsp_sensor.c
 * @brief 传感器读取实现
 *
 * 电池采样：电池 → 分压 1:6（例：100k + 20k）→ PA1(ADC1_IN1)。
 * 3S 满电 12.6 V → ADC 端 2.10 V，安全。
 */
#include "bsp_sensor.h"
#include "app_config.h"

#if BSP_STUB_MOTION
/* ---------- 串口联调版：无 ADC/传感器硬件，读安全值 ---------- */

static volatile uint8_t s_inject_start;   /* 串口注入的一键启动 */

void bsp_sensor_init(void) { s_inject_start = 0; }
uint8_t bsp_sensor_limit_home(void) { return 1; }   /* 装作已回零 */
uint8_t bsp_sensor_limit_end(void)  { return 0; }
uint8_t bsp_sensor_grip_ok(void)    { return 1; }   /* 装作夹住了 */
uint8_t bsp_sensor_drop_ok(void)    { return 1; }   /* 装作入盒了 */
uint8_t bsp_sensor_start_pressed(void)             /* 联调：由串口 START 触发 */
{
    if (s_inject_start) {
        s_inject_start = 0;
        return 1;
    }
    return 0;
}
uint16_t bsp_sensor_batt_mv(void)   { return 12000; }/* 装作电压正常 */
uint8_t bsp_sensor_batt_ok(void)    { return 1; }
void bsp_sensor_inject_start(void)  { s_inject_start = 1; }

#else /* ---------- 完整版 ---------- */
#include "stm32f4xx_hal.h"

extern ADC_HandleTypeDef hadc1;

/* ---- 引脚定义（按实际接线改）---- */
#define BTN_PORT        GPIOE
#define BTN_PIN         GPIO_PIN_2      /* 启动键：外部按键或板上用户键 */
#define LIMIT_HOME_PORT GPIOB
#define LIMIT_HOME_PIN  GPIO_PIN_0
#define LIMIT_END_PORT  GPIOB
#define LIMIT_END_PIN   GPIO_PIN_1
#define GRIP_PORT       GPIOB
#define GRIP_PIN        GPIO_PIN_2
#define DROP_PORT       GPIOC
#define DROP_PIN        GPIO_PIN_8

#define BATT_MIN_MV     10500u          /* 3S 放到 10.5 V 就不允许再开新一轮 */
#define BATT_DIV_NUM    6u              /* 分压比 1:6 */
#define VREF_MV         3300u

static uint8_t s_btn_stable;            /* 消抖后的稳定电平 */
static uint8_t s_btn_last;              /* 上一次稳定电平（用于边沿） */

void bsp_sensor_init(void)
{
    /* 电池分压源阻抗 ≈16.7 kΩ，CubeMX 默认 3 周期采样会读偏低，这里强制 480 周期 */
    ADC_ChannelConfTypeDef cfg = {0};
    cfg.Channel      = ADC_CHANNEL_1;
    cfg.Rank         = 1;
    cfg.SamplingTime = ADC_SAMPLETIME_480CYCLES;
    (void)HAL_ADC_ConfigChannel(&hadc1, &cfg);

    s_btn_stable = 0;
    s_btn_last = 0;
    (void)HAL_ADC_Start(&hadc1);
}

static uint8_t read_pin(GPIO_TypeDef *port, uint16_t pin)
{
    return (uint8_t)(HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_SET);
}

uint8_t bsp_sensor_limit_home(void) { return read_pin(LIMIT_HOME_PORT, LIMIT_HOME_PIN); }
uint8_t bsp_sensor_limit_end(void)  { return read_pin(LIMIT_END_PORT,  LIMIT_END_PIN); }
uint8_t bsp_sensor_grip_ok(void)    { return read_pin(GRIP_PORT,       GRIP_PIN); }
uint8_t bsp_sensor_drop_ok(void)    { return read_pin(DROP_PORT,       DROP_PIN); }

uint8_t bsp_sensor_start_pressed(void)
{
    /* 主循环 5 ms 一次调用，连续 4 次（20 ms）一致才算稳定 */
    static uint8_t cnt;
    uint8_t raw = read_pin(BTN_PORT, BTN_PIN);

    if (raw != s_btn_stable) {
        if (++cnt >= 4u) {
            s_btn_stable = raw;
            cnt = 0;
        }
    } else {
        cnt = 0;
    }

    uint8_t pressed = (uint8_t)(s_btn_stable && !s_btn_last);
    s_btn_last = s_btn_stable;
    return pressed;
}

uint16_t bsp_sensor_batt_mv(void)
{
    (void)HAL_ADC_Start(&hadc1);
    if (HAL_ADC_PollForConversion(&hadc1, 5) != HAL_OK) return 0;

    uint32_t raw = HAL_ADC_GetValue(&hadc1);
    uint32_t mv = (raw * VREF_MV) / 4095u;          /* ADC 端 mV */
    return (uint16_t)(mv * BATT_DIV_NUM);
}

uint8_t bsp_sensor_batt_ok(void)
{
    return (uint8_t)(bsp_sensor_batt_mv() >= BATT_MIN_MV);
}

#endif /* BSP_STUB_MOTION */
