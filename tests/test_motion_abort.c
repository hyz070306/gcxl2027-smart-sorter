/* Host test of the real motion scheduler with fake actuator IO.
 * Built separately with BSP_STUB_MOTION=0; no HAL or physical motor is used. */
#include "bsp_motion.h"
#include "bsp_motor.h"
#include "bsp_servo.h"
#include "bsp_stepper.h"
#include "bsp_sensor.h"
#include "bsp_light.h"
#include "bsp_time.h"
#include <stdio.h>
static uint32_t now;
static unsigned opens, closes, starts, stops;
void bsp_motor_set(uint8_t idx, int16_t pwm)
{ (void)idx; (void)pwm; starts++; }
void bsp_motor_stop(uint8_t idx) { (void)idx; stops++; }
void bsp_motor_stop_all(void) { stops++; }
void bsp_servo_set(uint8_t idx, uint16_t pulse)
{
    (void)idx;
    if (pulse == 2000) opens++;
    if (pulse == 1100) closes++;
}
void bsp_stepper_enable(uint8_t en) { (void)en; }
void bsp_stepper_move(int32_t steps, uint16_t hz) { (void)steps; (void)hz; }
void bsp_stepper_stop(void) { stops++; }
uint8_t bsp_sensor_limit_home(void) { return 1; }
void bsp_light_off(void) {}
uint32_t bsp_now_ms(void) { return now; }
int main(void)
{
    bsp_motion_init();
    bsp_motion_drop_to_box(3);
    unsigned started = starts;
    unsigned stopped = stops;
    if (!started || bsp_motion_done()) return 1;
    bsp_motion_abort();
    unsigned held = closes;
    if (stops <= stopped || !held) return 2;
    for (now = 0; now < 20000; now += 100) bsp_motion_tick(now);
    if (opens || starts != started || closes != held || bsp_motion_done()) return 3;
    puts("motion_abort: PASS (held claw, no late drop, no motion restart)");
    return 0;
}
