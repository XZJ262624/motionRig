#include "../../speed_control.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    unsigned i;
    const uint16_t expected_limits[] = {100, 100};
    assert(speed_limit_permille == 250U && SPEED_GEAR_COUNT == 2 && speed_control_step(0, 0) == 0);
    for (i = 0; i < SPEED_GEAR_COUNT; ++i) {
        assert(speed_targets_cps[i] == (i + 1) * 250.0f);
        assert(speed_gear_limits_permille[i] == expected_limits[i]);
        assert(speed_control_step((uint8_t)(i + 1), 0) > 0);
        assert(speed_target_cps == speed_targets_cps[i] && speed_gear == i + 1);
        assert(speed_duty_permille <= expected_limits[i]);
    }
    assert(speed_control_step(6, 0) == 0 && speed_gear == 0);
    assert(!speed_control_active);
    assert(speed_control_step(1, 100) == 0 && speed_control_active);
    assert(speed_control_step(0, 0) == 0 && !speed_control_active);
    for (i = 3; i <= 5; ++i) {
        assert(speed_control_step((uint8_t)i, 0) == 0 && speed_gear == 0);
    }
    speed_kp = 0; speed_ki = 10;
    for (i = 0; i < 60; ++i) speed_control_step(2, 0);
    assert(speed_duty_permille == expected_limits[1]);
    assert(speed_control_step(1, 0) == 100);
    speed_limit_permille = 70;
    assert(speed_control_step(2, 5) == 70);
    assert(speed_control_step(0, 0) == 0);
    assert(speed_control_step(2, 5) == 0);
    puts("Two target mappings, removed gears, global/gear PWM limits, downshift, stop and restart verified");
    return 0;
}
