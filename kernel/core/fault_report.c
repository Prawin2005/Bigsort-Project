#include <stdint.h>
#include "fault_report.h"
#include "uart.h"

void ros_report_fault_event(const char *event_type,
                            const char *subsystem,
                            const char *fault_class,
                            const char *case_id,
                            uint64_t addr,
                            uint64_t reg_val,
                            const char *action,
                            const char *detail)
{
    uart_puts("[R-OS][FAULT_EVENT] event=");
    uart_puts((event_type != (const char *)0) ? event_type : "UNKNOWN");
    uart_puts(" subsystem=");
    uart_puts((subsystem != (const char *)0) ? subsystem : "UNKNOWN");
    uart_puts(" class=");
    uart_puts((fault_class != (const char *)0) ? fault_class : "UNKNOWN");
    uart_puts(" id=");
    uart_puts((case_id != (const char *)0) ? case_id : "UNKNOWN");
    uart_puts(" addr=");
    uart_put_hex64(addr);
    uart_puts(" reg=");
    uart_put_hex64(reg_val);
    uart_puts(" action=");
    uart_puts((action != (const char *)0) ? action : "SAFE_HALT");
    uart_puts(" detail=");
    uart_puts((detail != (const char *)0) ? detail : "");
    uart_puts("\n");
}