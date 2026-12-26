#include <stdint.h>
#include "uart.h"

#define UART0_BASE 0x09000000UL

#define UART_DR   (*(volatile uint32_t *)(UART0_BASE + 0x000))
#define UART_FR   (*(volatile uint32_t *)(UART0_BASE + 0x018))
#define UART_IBRD (*(volatile uint32_t *)(UART0_BASE + 0x024))
#define UART_FBRD (*(volatile uint32_t *)(UART0_BASE + 0x028))
#define UART_LCRH (*(volatile uint32_t *)(UART0_BASE + 0x02C))
#define UART_CR   (*(volatile uint32_t *)(UART0_BASE + 0x030))
#define UART_ICR  (*(volatile uint32_t *)(UART0_BASE + 0x044))

#define UART_FR_TXFF (1U << 5)

void uart_init(void)
{
    UART_CR = 0x00000000;
    UART_ICR = 0x7FF;

    // QEMU virt PL011 baseline configuration.
    // Assumes a 24 MHz UART reference clock.
    // 115200 baud: integer divisor 13, fractional divisor 1.
    UART_IBRD = 13;
    UART_FBRD = 1;

    // 8-bit words, FIFO enabled.
    UART_LCRH = (3U << 5) | (1U << 4);

    // UART enabled, transmitter enabled, receiver enabled.
    UART_CR = (1U << 0) | (1U << 8) | (1U << 9);
}

void uart_putc(char c)
{
    if (c == '\n') {
        uart_putc('\r');
    }

    while (UART_FR & UART_FR_TXFF) {
        // Wait until the transmit FIFO has space.
    }

    UART_DR = (uint32_t)c;
}

void uart_puts(const char *str)
{
    if (str == (const char *)0) {
        return;
    }
    while (*str) {
        uart_putc(*str++);
    }
}

void uart_put_hex64(uint64_t value)
{
    static const char hex[] = "0123456789ABCDEF";
    int started = 0;

    uart_puts("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        unsigned int digit = (unsigned int)((value >> shift) & 0xFU);
        if (digit != 0U || started || shift == 0) {
            uart_putc(hex[digit]);
            started = 1;
        }
    }
}

void uart_put_u64(uint64_t value)
{
    char buf[21];
    int i = 0;

    if (value == 0ULL) {
        uart_putc('0');
        return;
    }

    while (value > 0ULL && i < 20) {
        buf[i++] = (char)('0' + (value % 10ULL));
        value /= 10ULL;
    }

    while (i > 0) {
        uart_putc(buf[--i]);
    }
}
