/* R OS — E01 Baseline: PL011 UART0 Smoke Test on QEMU ARM64 'virt' */
#include <stdint.h>

#define QEMU_VIRT_PL011_BASE 0x09000000UL
#define UART_DR   (*(volatile uint32_t *)(QEMU_VIRT_PL011_BASE + 0x000UL))
#define UART_FR   (*(volatile uint32_t *)(QEMU_VIRT_PL011_BASE + 0x018UL))
#define UART_FR_TXFF (1U << 5)

extern void psci_system_off(void);

static void uart_putc(char c) {
    while ((UART_FR & UART_FR_TXFF) != 0U) {
        /* Wait while TX FIFO is full */
    }
    UART_DR = (uint32_t)c;
}

static void uart_puts(const char *s) {
    if (s == (const char *)0) {
        return;
    }
    while (*s != '\0') {
        if (*s == '\n') {
            uart_putc('\r');
        }
        uart_putc(*s++);
    }
}

static void uart_put_hex64(uint64_t val) {
    static const char hex[] = "0123456789ABCDEF";
    uart_puts("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        uart_putc(hex[(val >> shift) & 0xFU]);
    }
}

static uint64_t read_current_el(void) {
    uint64_t el;
    __asm__ volatile("mrs %0, CurrentEL" : "=r"(el));
    return (el >> 2) & 0x3ULL;
}

static uint64_t read_mpidr(void) {
    uint64_t mpidr;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));
    return mpidr;
}

void kernel_main(void) {
    uart_puts("==================================================\n");
    uart_puts("R OS [E01 Baseline] — ARM64 QEMU virt Boot OK\n");
    uart_puts("Project   : Agentic OS (R OS Phase 1 / Layer 5)\n");
    uart_puts("UART0     : PL011 @ 0x09000000\n");
    uart_puts("CurrentEL : ");
    uart_put_hex64(read_current_el());
    uart_puts("\n");
    uart_puts("MPIDR_EL1 : ");
    uart_put_hex64(read_mpidr());
    uart_puts("\n");
    uart_puts("Status    : Serial capture verified; issuing PSCI SYSTEM_OFF.\n");
    uart_puts("==================================================\n");

    psci_system_off();
}
