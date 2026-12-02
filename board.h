#ifndef MOTIONRIG_BOARD_H
#define MOTIONRIG_BOARD_H

#include <stdbool.h>
#include <stdint.h>
#include "ti_msp_dl_config.h"

static inline void board_drive(uint16_t duty_permille, bool enabled)
{
    if (!enabled) {
        DL_GPIO_clearPins(MOTOR_PORT, MOTOR_STBY_PIN);
        DL_Timer_overrideCCPOut(MOTOR_PWM_INST, DL_TIMER_FORCE_OUT_LOW,
            DL_TIMER_FORCE_CMPL_OUT_DISABLED, GPIO_MOTOR_PWM_C1_IDX);
        DL_GPIO_clearPins(MOTOR_PORT, MOTOR_IN1_PIN | MOTOR_IN2_PIN);
        return;
    }

    if (duty_permille == 0U) {
        /* TB6612: PWM low with STBY high applies short braking. */
        DL_Timer_overrideCCPOut(MOTOR_PWM_INST, DL_TIMER_FORCE_OUT_LOW,
            DL_TIMER_FORCE_CMPL_OUT_DISABLED, GPIO_MOTOR_PWM_C1_IDX);
    } else if (duty_permille >= 1000U) {
        DL_Timer_overrideCCPOut(MOTOR_PWM_INST, DL_TIMER_FORCE_OUT_HIGH,
            DL_TIMER_FORCE_CMPL_OUT_DISABLED, GPIO_MOTOR_PWM_C1_IDX);
    } else {
        /* The down-counter sets PWM high at LOAD and low on compare. */
        const uint32_t period = DL_TimerA_getLoadValue(MOTOR_PWM_INST) + 1U;
        const uint32_t high_ticks = (period * duty_permille + 500U) / 1000U;
        DL_TimerA_setCaptureCompareValue(MOTOR_PWM_INST,
            period - 1U - high_ticks, GPIO_MOTOR_PWM_C1_IDX);
        DL_Timer_overrideCCPOut(MOTOR_PWM_INST, DL_TIMER_FORCE_OUT_DISABLED,
            DL_TIMER_FORCE_CMPL_OUT_DISABLED, GPIO_MOTOR_PWM_C1_IDX);
    }
    DL_GPIO_setPins(MOTOR_PORT, MOTOR_IN1_PIN);
    DL_GPIO_setPins(MOTOR_PORT, MOTOR_STBY_PIN);
}

static inline void board_init(void)
{
    SYSCFG_DL_init();
    board_drive(0U, false);
    DL_TimerA_startCounter(MOTOR_PWM_INST);
}

#define ENCODER_PINS (ENCODER_EA_PIN | ENCODER_EB_PIN)

static inline uint8_t board_encoder_phase(void)
{
    const uint32_t pins = DL_GPIO_readPins(ENCODER_PORT, ENCODER_PINS);
    return (uint8_t)(((pins & ENCODER_EA_PIN) != 0U) |
                     (((pins & ENCODER_EB_PIN) != 0U) << 1));
}

static inline bool board_uart_read(uint8_t *byte)
{
    return DL_UART_Main_receiveDataCheck(WIRELESS_UART_INST, byte);
}

static inline bool board_uart_try_write(uint8_t byte)
{
    return DL_UART_Main_transmitDataCheck(WIRELESS_UART_INST, byte);
}

#endif
