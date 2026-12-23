#include <stdint.h>
#include "gic.h"
#include "uart.h"

#define GICD_REG(off) (*(volatile uint32_t *)(GIC_DIST_BASE + (off)))
#define GICC_REG(off) (*(volatile uint32_t *)(GIC_CPU_BASE  + (off)))

#define GICD_CTLR       0x000UL
#define GICD_ISENABLER0 0x100UL
#define GICD_ICENABLER0 0x180UL
#define GICD_IPRIORITYR 0x400UL

#define GICC_CTLR       0x000UL
#define GICC_PMR        0x004UL
#define GICC_IAR        0x00CUL
#define GICC_EOIR       0x010UL

void gic_init(void)
{
    uart_puts("[R-OS] GIC initialization started\n");

    /* Disable distributor while configuring. */
    GICD_REG(GICD_CTLR) = 0x0U;

    /* Clear any stale enable on virtual timer PPI #27 before configuring priority. */
    GICD_REG(GICD_ICENABLER0) = (1U << GIC_TIMER_PPI_ID);

    /* Set PPI #27 priority to 0x80 (higher priority than PMR mask 0xFF). */
    uint32_t prio_off = GICD_IPRIORITYR + (GIC_TIMER_PPI_ID & ~3U);
    uint32_t shift    = (GIC_TIMER_PPI_ID & 3U) * 8U;
    uint32_t prio_val = GICD_REG(prio_off);
    prio_val &= ~(0xFFU << shift);
    prio_val |= (0x80U << shift);
    GICD_REG(prio_off) = prio_val;

    /* Enable GIC distributor (Group 0 forwarding). */
    GICD_REG(GICD_CTLR) = 0x1U;
    __asm__ volatile("dsb sy" ::: "memory");
    uart_puts("[R-OS] GIC distributor initialized\n");

    /* Configure CPU interface: allow all priorities, enable signaling. */
    GICC_REG(GICC_PMR)  = 0xFFU;
    GICC_REG(GICC_CTLR) = 0x1U;
    __asm__ volatile("dsb sy" ::: "memory");
    uart_puts("[R-OS] CPU interface initialized\n");

    /* Enable ARM Generic Virtual Timer PPI (#27). */
    GICD_REG(GICD_ISENABLER0) = (1U << GIC_TIMER_PPI_ID);
    __asm__ volatile("dsb sy; isb" ::: "memory");
    uart_puts("[R-OS] Virtual timer PPI enabled\n");

    uart_puts("[R-OS] GIC initialization completed\n");
}

unsigned int gic_acknowledge(void)
{
    return GICC_REG(GICC_IAR);
}

void gic_end_interrupt(unsigned int raw_iar)
{
    GICC_REG(GICC_EOIR) = raw_iar;
    __asm__ volatile("dsb sy" ::: "memory");
}
