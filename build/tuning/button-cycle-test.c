#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../telemetry-host/ti_msp_dl_config.h"

#define BUTTON_PORT ENCODER_PORT
#define BUTTON_S2_PIN (1U << 21)
static uint32_t drive_pins;
static unsigned pwm_override;
#undef DL_GPIO_clearPins
#undef DL_GPIO_setPins
#undef DL_Timer_overrideCCPOut
#define DL_GPIO_clearPins(p,n) ((void)(p),drive_pins &= ~(n))
#define DL_GPIO_setPins(p,n) ((void)(p),drive_pins |= (n))
#define DL_Timer_overrideCCPOut(p,v,c,i) ((void)(p),(void)(c),(void)(i),pwm_override=(v))
#define main firmware_main
#include "../../main.c"
#undef main

typedef struct {
    bool pressed;
    unsigned ticks;
    uint8_t gear;
    const char *uart_before_tick;
} Step;

/* Each entry checks the controller on every 10 ms tick. UART bytes are
 * consumed by the real foreground loop, all before the first tick of a step. */
static const Step steps[] = {
    {true, 12, 0, ""},  /* S2 was already pressed at power up. */
    {false, 1, 0, ""}, {true, 2, 0, ""}, {false, 3, 0, ""},
    {true, 2, 0, ""}, {false, 1, 0, ""}, {true, 1, 0, ""}, {false, 1, 0, ""},
    {true, 2, 0, ""}, {true, 1, 1, ""}, {true, 100, 1, ""},
    {false, 1, 1, ""}, {true, 1, 1, ""}, {false, 2, 1, ""}, {true, 4, 1, ""},
    {false, 3, 1, ""}, {true, 2, 1, ""}, {true, 1, 2, ""},
    {false, 3, 2, ""}, {true, 2, 2, ""}, {true, 1, 0, ""},
    /* Mix UART selection and physical presses without separate gear counters. */
    {false, 3, 1, "1"}, {true, 2, 1, ""}, {true, 1, 2, ""},
    {false, 3, 2, "2"}, {true, 2, 2, ""}, {true, 1, 0, ""},
    /* STOP coincides with the tick that would accept a physical press. */
    {false, 3, 2, "2"}, {true, 2, 2, ""}, {true, 1, 0, "0"}, {true, 12, 0, ""},
    /* Original serial semantics: a queued STOP takes one tick even when
     * another valid gear is received before that tick. */
    {false, 3, 2, "2"}, {false, 1, 0, "01"}, {false, 3, 1, ""},
    {false, 1, 1, "3459"}, {false, 5, 0, "0"}
};
static size_t step_index, tx_len, echo_len, uart_offset;
static unsigned row_ticks, polls, total_ticks;
static char line[64], echoes[32];

static bool mock_tx(uint8_t byte)
{
    assert(!mock_mask && tx_len + 1 < sizeof line);
    line[tx_len++] = (char)byte;
    if (byte == '\n') {
        if (tx_len == 3 && line[1] == '\r') {
            assert(echo_len + 1 < sizeof echoes);
            echoes[echo_len++] = line[0];
        }
        tx_len = 0;
    }
    return true;
}

static bool mock_rx(uint8_t *byte)
{
    assert(!mock_mask);
    if (step_index == sizeof steps / sizeof steps[0]) {
        if (++polls == 80) longjmp(startup, 1);
        return false;
    }
    const Step *step = &steps[step_index];
    if (step->pressed) mock_pins &= ~BUTTON_S2_PIN;
    else mock_pins |= BUTTON_S2_PIN;
    if (step->uart_before_tick[uart_offset]) {
        *byte = (uint8_t)step->uart_before_tick[uart_offset++];
        return true;
    }
    if (++polls < 50) return false;
    polls = 0;
    ++total_ticks;
    SysTick_Handler();
    if (speed_gear != step->gear) {
        fprintf(stderr, "step %zu tick %u: got gear %u, expected %u\n",
                step_index, total_ticks, (unsigned)speed_gear, (unsigned)step->gear);
        assert(speed_gear == step->gear);
    }
    assert(speed_target_cps == (float)(250 * step->gear));
    if (step->gear == 0U) {
        assert(speed_duty_permille == 0U && !speed_control_active);
        assert(!(drive_pins & MOTOR_STBY_PIN) && pwm_override == DL_TIMER_FORCE_OUT_LOW);
    } else {
        assert(speed_control_active && (drive_pins & MOTOR_STBY_PIN));
    }
    if (++row_ticks == step->ticks) {
        ++step_index;
        row_ticks = 0;
        uart_offset = 0;
    }
    return false;
}

int main(void)
{
    mock_pins = 0; /* S2 active low at firmware entry. */
    if (!setjmp(startup)) firmware_main();
    assert(tick_period == CPUCLK_FREQ / SPEED_CONTROL_HZ);
    assert(strcmp(echoes, "12202010") == 0);
    board_drive(0, true);
    assert((drive_pins & MOTOR_STBY_PIN) && pwm_override == DL_TIMER_FORCE_OUT_LOW);
    board_drive(0, false);
    assert(!(drive_pins & MOTOR_STBY_PIN) && pwm_override == DL_TIMER_FORCE_OUT_LOW);
    printf("%u control ticks: held boot, bounce, hold, full gear cycle, UART interleave and STOP passed\n", total_ticks);
    return 0;
}
