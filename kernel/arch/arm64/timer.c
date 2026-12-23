#include <stdint.h>
#include "timer.h"
#include "uart.h"

static unsigned long g_timer_interval = 0UL;

unsigned long timer_frequency(void)
{
    unsigned long frequency;
    __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(frequency));
    return frequency;
}

uint64_t timer_read_counter(void)
{
    uint64_t count;
    __asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(count));
    return count;
}

void timer_set(unsigned long ticks)
{
    __asm__ volatile("msr CNTV_TVAL_EL0, %0" : : "r"(ticks));
    __asm__ volatile("isb");
}

void timer_rearm(void)
{
    timer_set(g_timer_interval);
}

unsigned long timer_interval_ticks(void)
{
    return g_timer_interval;
}

static inline void timer_enable(void)
{
    /* Bit 0: ENABLE=1, Bit 1: IMASK=0 (interrupt unmasked). */
    unsigned long control = 1UL;
    __asm__ volatile("msr CNTV_CTL_EL0, %0" : : "r"(control));
    __asm__ volatile("isb");
}

void timer_init(void)
{
    unsigned long freq;

    uart_puts("[R-OS] Generic Timer initialization\n");

    freq = timer_frequency();
    uart_puts("[R-OS] Timer frequency detected: ");
    uart_put_u64((uint64_t)freq);
    uart_puts(" Hz\n");

    /* 1-second interval for clear first interrupt verification. */
    g_timer_interval = freq;
    uart_puts("[R-OS] Timer interval configured: ");
    uart_put_u64((uint64_t)g_timer_interval);
    uart_puts(" ticks (1 s)\n");

    timer_set(g_timer_interval);
    timer_enable();

    uart_puts("[R-OS] Virtual Timer enabled\n");
}
