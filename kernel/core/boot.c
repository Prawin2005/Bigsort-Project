#include "uart.h"

void ros_boot_main(void)
{
    uart_init();

    uart_puts("\n");
    uart_puts("====================================\n");
    uart_puts("             R OS BOOT              \n");
    uart_puts("====================================\n");

    uart_puts("[R-OS] ARM64 startup reached\n");
    uart_puts("[R-OS] UART initialized\n");
    uart_puts("[R-OS] Kernel entry reached\n");
    uart_puts("[R-OS] Microkernel initialization started\n");
    uart_puts("[R-OS] Day 01 boot baseline reached\n");

    while (1) {
        __asm__ volatile("wfe");
    }
}
