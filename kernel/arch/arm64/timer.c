#include <stdint.h>
#include "timer.h"
#include "uart.h"

static unsigned long g_timer_interval = 0UL;
static unsigned long g_timer_freq = 0UL;
static int g_timer_quiet = 0;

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

uint64_t timer_ticks_to_us(uint64_t ticks)
{
    uint64_t freq = (g_timer_freq != 0UL) ? (uint64_t)g_timer_freq : (uint64_t)timer_frequency();
    if (freq == 0ULL) {
        return 0ULL;
    }
    uint64_t whole = ticks / freq;
    uint64_t rem = ticks % freq;
    return (whole * 1000000ULL) + ((rem * 1000000ULL) / freq);
}

void timer_set(unsigned long ticks)
{
    __asm__ volatile("msr CNTV_TVAL_EL0, %0" : : "r"(ticks));
    __asm__ volatile("isb");
}

void timer_set_interval_ticks(unsigned long ticks)
{
    if (ticks == 0UL) {
        return;
    }
    g_timer_interval = ticks;
    timer_set(g_timer_interval);
}

void timer_set_quantum_ms(uint32_t quantum_ms)
{
    unsigned long freq = (g_timer_freq != 0UL) ? g_timer_freq : timer_frequency();
    if (freq == 0UL || quantum_ms == 0U) {
        return;
    }
    g_timer_freq = freq;
    unsigned long ticks = (unsigned long)(((uint64_t)freq * (uint64_t)quantum_ms) / 1000ULL);
    if (ticks == 0UL) {
        ticks = 1UL;
    }
    g_timer_interval = ticks;
    timer_set(g_timer_interval);
}

void timer_quiet_mode(int enabled)
{
    g_timer_quiet = enabled;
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

    if (!g_timer_quiet) {
        uart_puts("[R-OS] Generic Timer initialization\n");
    }

    freq = timer_frequency();
    g_timer_freq = freq;
    if (!g_timer_quiet) {
        uart_puts("[R-OS] Timer frequency detected: ");
        uart_put_u64((uint64_t)freq);
        uart_puts(" Hz\n");
    }

    /* 1-second interval for clear first interrupt verification. */
    g_timer_interval = freq;
    if (!g_timer_quiet) {
        uart_puts("[R-OS] Timer interval configured: ");
        uart_put_u64((uint64_t)g_timer_interval);
        uart_puts(" ticks (1 s)\n");
    }

    timer_set(g_timer_interval);
    timer_enable();

    if (!g_timer_quiet) {
        uart_puts("[R-OS] Virtual Timer enabled\n");
    }
}
