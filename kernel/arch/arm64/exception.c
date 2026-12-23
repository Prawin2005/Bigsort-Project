#include <stdint.h>
#include "exception.h"
#include "uart.h"

extern void exception_vectors(void);

static volatile int g_expect_test_brk = 0;

static inline uint64_t read_esr(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, ESR_EL1" : "=r"(value));
    return value;
}

static inline uint64_t read_elr(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, ELR_EL1" : "=r"(value));
    return value;
}

static inline uint64_t read_spsr(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, SPSR_EL1" : "=r"(value));
    return value;
}

static inline uint64_t read_far(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, FAR_EL1" : "=r"(value));
    return value;
}

uint64_t exception_read_current_el(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, CurrentEL" : "=r"(value));
    return value;
}

uint64_t exception_read_vbar(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, VBAR_EL1" : "=r"(value));
    return value;
}

static const char *decode_exception_class(unsigned int ec)
{
    switch (ec) {
    case 0x00U: return "Unknown reason";
    case 0x0EU: return "Illegal execution state";
    case 0x15U: return "SVC instruction (AArch64)";
    case 0x20U: return "Instruction abort (lower EL)";
    case 0x21U: return "Instruction abort (current EL)";
    case 0x22U: return "PC alignment fault";
    case 0x24U: return "Data abort (lower EL)";
    case 0x25U: return "Data abort (current EL)";
    case 0x26U: return "SP alignment fault";
    case 0x3CU: return "Breakpoint";
    default:    return "Unclassified synchronous exception";
    }
}

void exception_init(void)
{
    uint64_t address = (uint64_t)(uintptr_t)exception_vectors;

    uart_puts("[R-OS] Exception vector initialization\n");

    __asm__ volatile(
        "msr VBAR_EL1, %0"
        :
        : "r"(address)
        : "memory"
    );
    __asm__ volatile("isb");

    uart_puts("[R-OS] VBAR_EL1 configured: ");
    uart_put_hex64(exception_read_vbar());
    uart_puts("\n");

    uart_puts("[R-OS] Exception vectors installed\n");
}

static void print_exception_registers(uint64_t esr, uint64_t elr, uint64_t spsr, uint64_t far)
{
    unsigned int ec = (unsigned int)((esr >> 26) & 0x3FU);

    uart_puts("[R-OS] ESR_EL1 captured: ");
    uart_put_hex64(esr);
    uart_puts("\n");

    uart_puts("[R-OS] ELR_EL1 captured: ");
    uart_put_hex64(elr);
    uart_puts("\n");

    uart_puts("[R-OS] SPSR_EL1 captured: ");
    uart_put_hex64(spsr);
    uart_puts("\n");

    uart_puts("[R-OS] FAR_EL1 captured: ");
    uart_put_hex64(far);
    uart_puts("\n");

    uart_puts("[R-OS] Exception EC: ");
    uart_put_hex64((uint64_t)ec);
    uart_puts("\n");

    uart_puts("[R-OS] Classification: ");
    uart_puts(decode_exception_class(ec));
    uart_puts("\n");
}

void ros_sync_handler(struct trap_frame *tf)
{
    uint64_t esr  = read_esr();
    uint64_t elr  = read_elr();
    uint64_t spsr = read_spsr();
    uint64_t far  = read_far();
    unsigned int ec = (unsigned int)((esr >> 26) & 0x3FU);

    uart_puts("[R-OS] Synchronous exception received\n");
    print_exception_registers(esr, elr, spsr, far);

    /* Only recover from the intentionally armed BRK #0 test instruction. */
    if (ec == 0x3CU && g_expect_test_brk != 0) {
        g_expect_test_brk = 0;
        tf->elr += 4ULL;
        uart_puts("[R-OS] Exception handled\n");
        return;
    }

    uart_puts("[R-OS] Fatal unhandled synchronous exception; halting.\n");
    while (1) {
        __asm__ volatile("wfe");
    }
}

void ros_unsupported_handler(struct trap_frame *tf, uint64_t slot_id)
{
    (void)tf;
    uart_puts("[R-OS] Exception detected on unsupported vector slot: ");
    uart_put_u64(slot_id);
    uart_puts("\n");
    print_exception_registers(read_esr(), read_elr(), read_spsr(), read_far());

    while (1) {
        __asm__ volatile("wfe");
    }
}

int exception_trigger_test_brk(void)
{
    g_expect_test_brk = 1;
    uart_puts("[R-OS] Test exception triggered\n");

    __asm__ volatile("brk #0");

    return (g_expect_test_brk == 0) ? 1 : 0;
}
