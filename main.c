#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "board.h"
#include "speed_control.h"

static volatile uint8_t requested_gear;
static volatile bool stop_pending;
static uint8_t previous_phase;
static uint16_t previous_count;
volatile uint16_t encoder_count_raw;
volatile uint32_t encoder_invalid_transitions;

#define TELEMETRY_HZ 10U

typedef struct {
    float target_cps;
    int32_t measured_cps;
    uint16_t duty_permille;
} Telemetry;

static volatile Telemetry latest_sample;
static volatile bool sample_ready;

/* Only the foreground uses the TX queue. Records are enqueued whole. */
static uint8_t tx_queue[128];
static unsigned tx_head, tx_used;

static void queue_record(const char *data, unsigned length)
{
    if (length > sizeof(tx_queue) - tx_used) {
        return;
    }
    for (unsigned i = 0; i < length; ++i) {
        tx_queue[(tx_head + tx_used + i) % sizeof(tx_queue)] = (uint8_t)data[i];
    }
    tx_used += length;
}

static char *append_unsigned(char *out, uint32_t number)
{
    char digits[10];
    char *end = digits + sizeof(digits);
    char *p = end;
    do {
        *--p = (char)('0' + number % 10U);
        number /= 10U;
    } while (number != 0U);
    while (p != end) {
        *out++ = *p++;
    }
    return out;
}

/* Human-readable counts/s, rounded to tenths, without floating-point printf. */
static char *append_target(char *out, float value)
{
    if (value < 0.0f) {
        *out++ = '-';
        value = -value;
    }
    if (!(value < 4294967296.0f)) {
        memcpy(out, "nan", 3);
        return out + 3;
    }
    uint32_t whole = (uint32_t)value;
    unsigned tenth = (unsigned)((value - (float)whole) * 10.0f + 0.5f);
    if (tenth == 10U) {
        ++whole;
        tenth = 0;
    }
    out = append_unsigned(out, whole);
    if (tenth != 0U) {
        *out++ = '.';
        *out++ = (char)('0' + tenth);
    }
    return out;
}

static void service_wireless_tx(void)
{
    char line[40];
    if (sample_ready && sizeof(tx_queue) - tx_used >= sizeof(line)) {
        const uint32_t irq_mask = __get_PRIMASK();
        __disable_irq();
        Telemetry sample = latest_sample;
        sample_ready = false;
        __set_PRIMASK(irq_mask);

        char *p = append_target(line, sample.target_cps);
        *p++ = ',';
        if (sample.measured_cps < 0) {
            *p++ = '-';
        }
        const uint32_t magnitude = (uint32_t)(sample.measured_cps < 0 ?
            -sample.measured_cps : sample.measured_cps);
        p = append_unsigned(p, magnitude);
        *p++ = ',';
        p = append_unsigned(p, sample.duty_permille);
        *p++ = '\r';
        *p++ = '\n';
        queue_record(line, (unsigned)(p - line));
    }

    if (tx_used != 0U && board_uart_try_write(tx_queue[tx_head])) {
        tx_head = (tx_head + 1U) % sizeof(tx_queue);
        --tx_used;
    }
}

void GROUP1_IRQHandler(void)
{
    /* EA leading EB: 0 -> 1 -> 3 -> 2 -> 0. */
    static const int8_t step[4][4] = {
        { 0,  1, -1,  0},
        {-1,  0,  0,  1},
        { 1,  0,  0, -1},
        { 0, -1,  1,  0}
    };
    const uint32_t pending = DL_GPIO_getEnabledInterruptStatus(ENCODER_PORT, ENCODER_PINS);
    if (pending == 0U) {
        return;
    }

    /* Acknowledge first so later edges can request another interrupt. */
    DL_GPIO_clearInterruptStatus(ENCODER_PORT, pending);
    const uint8_t phase = board_encoder_phase();
    if ((previous_phase ^ phase) == 3U) {
        ++encoder_invalid_transitions;
    } else {
        encoder_count_raw = (uint16_t)(encoder_count_raw + step[previous_phase][phase]);
    }
    previous_phase = phase;
}

/* Confirm both edges over three 10 ms samples. Start latched so a held
 * button at power-up must be released before it can select a gear. */
static bool new_gear_press(bool stop_requested)
{
    static bool stable_pressed = true;
    static uint8_t changed_samples;
    const bool pressed = (DL_GPIO_readPins(BUTTON_PORT, BUTTON_S2_PIN) == 0U);

    if (stop_requested && pressed) {
        stable_pressed = true;
    }
    if (pressed == stable_pressed) {
        changed_samples = 0U;
        return false;
    }
    if (++changed_samples < 3U) {
        return false;
    }
    changed_samples = 0U;
    stable_pressed = pressed;
    return pressed;
}

void SysTick_Handler(void)
{
    const uint16_t count = encoder_count_raw;
    const uint16_t change = (uint16_t)(count - previous_count);
    const int32_t delta = change <= INT16_MAX ? (int32_t)change : (int32_t)change - 65536;
    const bool stop = stop_pending;
    const bool advance = new_gear_press(stop);
    uint8_t gear = requested_gear;
    previous_count = count;

    /* Preserve a stop even when the next gear arrives within the same tick. */
    if (stop) {
        gear = 0U;
        stop_pending = false;
    } else if (advance) {
        gear = (gear >= SPEED_GEAR_COUNT) ? 0U : (uint8_t)(gear + 1U);
        requested_gear = gear;
    }
    const uint16_t duty = speed_control_step(gear, delta);
    board_drive(duty, speed_control_active);

    /* Include every encoder edge in the 100 ms report, including at standstill. */
    static uint8_t window_ticks;
    static int32_t window_counts;
    window_counts += delta;
    if (++window_ticks == SPEED_CONTROL_HZ / TELEMETRY_HZ) {
        latest_sample.target_cps = speed_target_cps;
        latest_sample.measured_cps = window_counts * (int32_t)TELEMETRY_HZ;
        latest_sample.duty_permille = speed_duty_permille;
        sample_ready = true;
        window_ticks = 0;
        window_counts = 0;
    }
}

int main(void)
{
    uint8_t byte;
    board_init();
    DL_GPIO_clearInterruptStatus(ENCODER_PORT, ENCODER_PINS);
    NVIC_ClearPendingIRQ(ENCODER_INT_IRQN);
    previous_phase = board_encoder_phase();
    /* Sample edges even during the lower-priority SysTick PID calculation. */
    NVIC_SetPriority(ENCODER_INT_IRQN, 0U);
    NVIC_EnableIRQ(ENCODER_INT_IRQN);
    if (SysTick_Config(CPUCLK_FREQ / SPEED_CONTROL_HZ) != 0U) {
        for (;;) { /* Board stays in standby if the tick cannot be started. */ }
    }

    for (;;) {
        if (board_uart_read(&byte) && byte >= '0' && byte <= '0' + SPEED_GEAR_COUNT) {
            /* Commit the UART selection before SysTick can advance the gear. */
            const uint32_t irq_mask = __get_PRIMASK();
            __disable_irq();
            requested_gear = (uint8_t)(byte - '0');
            if (byte == '0') {
                stop_pending = true;
            }
            __set_PRIMASK(irq_mask);
            const char echo[] = {(char)byte, '\r', '\n'};
            queue_record(echo, sizeof(echo));
        }
        service_wireless_tx();
    }
}
