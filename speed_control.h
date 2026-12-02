#ifndef MOTIONRIG_SPEED_CONTROL_H
#define MOTIONRIG_SPEED_CONTROL_H

#include <stdint.h>
#include <stdbool.h>

#define SPEED_CONTROL_HZ 100U
#define SPEED_GEAR_COUNT 2U

/* Writable CCS Expressions. PWM is expressed in parts per thousand. */
extern volatile float speed_kp;
extern volatile float speed_ki;
extern volatile float speed_kd;
/* Gear 1 (250 counts/s) tuning, independent of the 500 counts/s gains above. */
extern volatile float speed_kp_250;
extern volatile float speed_ki_250;
extern volatile float speed_kd_250;
/* Gear 1 maps to index 0. The lower of the gear and global PWM limits applies. */
extern volatile float speed_targets_cps[SPEED_GEAR_COUNT];
extern volatile uint16_t speed_gear_limits_permille[SPEED_GEAR_COUNT];
extern volatile uint16_t speed_limit_permille;

/* Tick snapshots. A positive encoder delta denotes the commanded direction. */
extern volatile uint8_t speed_gear;
extern volatile float speed_target_cps;
extern volatile float speed_measured_cps;
extern volatile uint16_t speed_duty_permille;
extern volatile bool speed_control_active;

/* Called once per hardware tick from a single owner. Gear 0 stops the motor.
 * encoder_delta is the signed quadrature count since the previous tick. */
uint16_t speed_control_step(uint8_t gear, int32_t encoder_delta);

#endif
