#ifndef MOCK_TI_H
#define MOCK_TI_H
#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#define MOTOR_PORT 1
#define MOTOR_STBY_PIN (1U<<17)
#define MOTOR_IN1_PIN (1U<<15)
#define MOTOR_IN2_PIN (1U<<16)
#define MOTOR_PWM_INST 1
#define GPIO_MOTOR_PWM_C1_IDX 1
#define DL_TIMER_FORCE_OUT_LOW 1
#define DL_TIMER_FORCE_OUT_HIGH 2
#define DL_TIMER_FORCE_OUT_DISABLED 0
#define DL_TIMER_FORCE_CMPL_OUT_DISABLED 0
#define WIRELESS_UART_INST 1
#define CPUCLK_FREQ 32000000U
#define ENCODER_EA_PIN (1U<<2)
#define ENCODER_EB_PIN (1U<<3)
#define ENCODER_PORT 1
#define ENCODER_INT_IRQN 1
static uint32_t mock_pending, mock_pins, tick_period, pin_reads, priority = 99U;
static bool irq_enabled;
static jmp_buf startup;
#define DL_GPIO_clearPins(p,n) ((void)(p),(void)(n))
#define DL_GPIO_setPins(p,n) ((void)(p),(void)(n))
#define DL_Timer_overrideCCPOut(p,v,c,i) ((void)(p),(void)(v),(void)(c),(void)(i))
#define DL_TimerA_getLoadValue(p) ((void)(p),1599U)
#define DL_TimerA_setCaptureCompareValue(p,v,i) ((void)(p),(void)(v),(void)(i))
#define DL_TimerA_startCounter(p) ((void)(p))
#define DL_UART_Main_transmitDataBlocking(p,v) ((void)(p),(void)(v))
#define SYSCFG_DL_init() ((void)0)
#define NVIC_ClearPendingIRQ(i) ((void)(i))
#define NVIC_SetPriority(i,v) ((void)(i), priority=(v))
#define NVIC_EnableIRQ(i) ((void)(i),irq_enabled=true)
#define SysTick_Config(t) (tick_period=(t),0)
static bool mock_rx(uint8_t *b);
static bool mock_tx(uint8_t b);
#define DL_UART_Main_receiveDataCheck(p,b) ((void)(p),mock_rx(b))
#define DL_UART_Main_transmitDataCheck(p,b) ((void)(p),mock_tx(b))
static unsigned mock_mask;
#define __get_PRIMASK() (mock_mask)
#define __disable_irq() (mock_mask=1U)
#define __set_PRIMASK(x) (mock_mask=(x))
static inline uint32_t DL_GPIO_getEnabledInterruptStatus(int p, uint32_t mask) {
    (void)p; return mock_pending & mask;
}
static inline void DL_GPIO_clearInterruptStatus(int p,uint32_t mask) {
    (void)p; mock_pending &= ~mask;
}
static inline uint32_t DL_GPIO_readPins(int p, uint32_t mask) {
    (void)p; assert((mock_pending & mask) == 0U); ++pin_reads; return mock_pins & mask;
}
#endif