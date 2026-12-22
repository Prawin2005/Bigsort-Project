#include "uart.h"

void ros_kernel_main(void)
{
    uart_puts("[R-OS][KERNEL] Kernel startup reached\n");

    uart_puts("[R-OS][KERNEL] ARM64 execution confirmed\n");

    uart_puts("[R-OS][KERNEL] Microkernel initialization checkpoint\n");

    uart_puts("[R-OS][KERNEL] Boot handoff complete; kernel ready\n");

    while (1) {
        __asm__ volatile("wfe");
    }
}
