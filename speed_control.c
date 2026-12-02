#include "speed_control.h"

#include <math.h>
#include <stdbool.h>

volatile float speed_kp = 0.14f;
volatile float speed_ki = 3.2f;
volatile float speed_kd = 0.0f;
volatile float speed_kp_250 = 0.1f;
volatile float speed_ki_250 = 12.0f;
volatile float speed_kd_250 = 0.0f;
/* Previous presets for reference (counts/s, PWM permille):
 * 1000/140, 1500/170, 2000/200, 2500/250; shared PID: 0.14, 3.2, 0.
 * The new 250 counts/s preset starts with the 500 preset's 100 permille cap. */
volatile float speed_targets_cps[SPEED_GEAR_COUNT] = {250.0f, 500.0f};
volatile uint16_t speed_gear_limits_permille[SPEED_GEAR_COUNT] = {100U, 100U};
volatile uint16_t speed_limit_permille = 250U;

volatile uint8_t speed_gear;
volatile float speed_target_cps;
volatile float speed_measured_cps;
volatile uint16_t speed_duty_permille;
volatile bool speed_control_active;

static float integral;
static float previous_speed;
static float filtered_acceleration;
static bool running;

static float clamp(float value, float low, float high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

static uint16_t stop_output(void)
{
    speed_control_active = false;
    running = false;
    integral = 0.0f;
    filtered_acceleration = 0.0f;
    speed_duty_permille = 0U;
    return 0U;
}

uint16_t speed_control_step(uint8_t gear, int32_t encoder_delta)
{
    const float measured = (float)encoder_delta * (float)SPEED_CONTROL_HZ;
    speed_measured_cps = measured;
    if (gear == 0U || gear > SPEED_GEAR_COUNT) {
        speed_gear = 0U;
        speed_target_cps = 0.0f;
        return stop_output();
    }

    const float target = speed_targets_cps[gear - 1U];
    const float kp = (gear == 1U) ? speed_kp_250 : speed_kp;
    const float ki = (gear == 1U) ? speed_ki_250 : speed_ki;
    const float kd = (gear == 1U) ? speed_kd_250 : speed_kd;
    const uint16_t global_limit = speed_limit_permille;
    const uint16_t gear_limit = speed_gear_limits_permille[gear - 1U];
    const uint16_t limit = gear_limit < global_limit ? gear_limit : global_limit;
    const float ceiling = (float)limit;

    speed_gear = gear;
    speed_target_cps = target;
    if (!isfinite(target) || target <= 0.0f || limit == 0U ||
        global_limit > 1000U || gear_limit > 1000U ||
        !isfinite(kp) || kp < 0.0f || !isfinite(ki) || ki < 0.0f ||
        !isfinite(kd) || kd < 0.0f) {
        return stop_output();
    }

    /* Differentiate feedback to avoid a pulse when changing gear.
     * First-order filter: dt = 10 ms, time constant = 40 ms. */
    if (running) {
        const float acceleration = (measured - previous_speed) * (float)SPEED_CONTROL_HZ;
        filtered_acceleration += 0.2f * (acceleration - filtered_acceleration);
    }
    previous_speed = measured;
    running = true;

    const float error = target - measured;
    const float pd = kp * error - kd * filtered_acceleration;
    const float step = (ki / (float)SPEED_CONTROL_HZ) * error;
    if (!isfinite(pd) || !isfinite(step)) {
        return stop_output();
    }

    /* Only accumulate in a direction with available output range. Limit
     * the final increment as the controller reaches either rail. */
    integral = (ki > 0.0f) ? clamp(integral, 0.0f, ceiling) : 0.0f;
    const float before = pd + integral;
    if (step > 0.0f && before < ceiling) {
        integral += clamp(step, 0.0f, ceiling - before);
    } else if (step < 0.0f && before > 0.0f) {
        integral += clamp(step, -before, 0.0f);
    }
    integral = clamp(integral, 0.0f, ceiling);

    const float duty = clamp(pd + integral, 0.0f, ceiling);
    speed_control_active = true;
    speed_duty_permille = (uint16_t)(duty + 0.5f);
    return speed_duty_permille;
}
