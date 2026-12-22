#include "uart.h"

void ros_kernel_main(void);

void ros_boot_entry_main(void)
{
    uart_init();

    uart_puts("\n");
    uart_puts("[R-OS][BOOT] Entry reached\n");

    uart_puts("[R-OS][BOOT] Stack initialized\n");

    uart_puts("[R-OS][BOOT] BSS initialized\n");

    uart_puts("[R-OS][BOOT] Serial console initialized\n");

    uart_puts("[R-OS][BOOT] Handoff to kernel startup\n");

    ros_kernel_main();

    while (1) {
        __asm__ volatile("wfe");
    }
}
