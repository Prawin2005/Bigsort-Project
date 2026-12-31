#include <stdint.h>
#include "exception.h"
#include "fault_report.h"
#include "user_mode.h"
#include "address_space.h"
#include "uart.h"

extern void exception_vectors(void);
extern char __exc_stack_bottom[];
extern char __exc_stack_top[];

static volatile int g_expect_test_brk = 0;
static volatile int g_exc_stack_logged_mask = 0;
static volatile uint64_t g_last_user_result = 0ULL;
static volatile uint32_t g_last_fault_ec = 0U;
static volatile uint64_t g_last_fault_far = 0ULL;

uint64_t user_mode_last_result(void) { return g_last_user_result; }
uint32_t user_mode_last_fault_ec(void) { return g_last_fault_ec; }
uint64_t user_mode_last_fault_far(void) { return g_last_fault_far; }
void user_mode_set_last_result(uint64_t val) { g_last_user_result = val; }
void user_mode_set_last_fault(uint32_t ec, uint64_t far)
{
    g_last_fault_ec  = ec;
    g_last_fault_far = far;
}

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

int exception_on_exc_stack(uint64_t addr)
{
    uint64_t bot = (uint64_t)(uintptr_t)__exc_stack_bottom;
    uint64_t top = (uint64_t)(uintptr_t)__exc_stack_top;
    return (addr >= bot && addr < top) ? 1 : 0;
}

void exception_verify_stack_once(const struct trap_frame *tf, const char *path_name)
{
    int bit = 0;
    uint64_t frame_addr = (uint64_t)(uintptr_t)tf;

    if (path_name[0] == 'I') {
        bit = 1;
    } else if (path_name[0] == 'S') {
        bit = 2;
    } else if (path_name[0] == 'E') {
        bit = 4;
    }

    if (!exception_on_exc_stack(frame_addr) || (frame_addr & 0xFULL) != 0ULL ||
        tf->orig_sp == 0ULL || (tf->orig_sp & 0xFULL) != 0ULL) {
        uart_puts("[R-OS] ERROR: Exception stack check failed on ");
        uart_puts(path_name);
        uart_puts(" (tf=");
        uart_put_hex64(frame_addr);
        uart_puts(", orig_sp=");
        uart_put_hex64(tf->orig_sp);
        uart_puts(")\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    if (bit != 0 && (g_exc_stack_logged_mask & bit) == 0) {
        g_exc_stack_logged_mask |= bit;
        uart_puts("[R-OS] Exception stack active on ");
        uart_puts(path_name);
        uart_puts(" (tf=");
        uart_put_hex64(frame_addr);
        uart_puts(", orig_sp=");
        uart_put_hex64(tf->orig_sp);
        uart_puts(")\n");
    }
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

    exception_verify_stack_once(tf, "Sync");
    uart_puts("[R-OS] Synchronous exception received\n");
    print_exception_registers(esr, elr, spsr, far);

    /* Only recover from the intentionally armed BRK #0 test instruction. */
    if (ec == 0x3CU && g_expect_test_brk != 0) {
        g_expect_test_brk = 0;
        tf->elr += 4ULL;
        uart_puts("[R-OS] Exception handled\n");
        return;
    }

    /* Never treat kernel-mode page faults as ordinary user violations. */
#ifdef ROS_FAULT_INJECT_F02
    ros_report_fault_event("EXCEPTION", "CPU_EL1", decode_exception_class(ec),
                           "F-02", elr, esr, "SAFE_HALT",
                           "Controlled unarmed EL1 synchronous exception");
#else
    ros_report_fault_event("EXCEPTION", "CPU_EL1", decode_exception_class(ec),
                           "EL1_SYNC", elr, esr, "SAFE_HALT",
                           "Unhandled EL1 synchronous exception");
#endif
    uart_puts("[R-OS] Fatal unhandled kernel synchronous exception; halting.\n");
    while (1) {
        __asm__ volatile("wfe");
    }
}

void ros_lower_el_sync_handler(struct trap_frame *tf)
{
    uint64_t esr = read_esr();
    uint64_t far = read_far();
    uint32_t ec  = (uint32_t)((esr >> 26) & 0x3FU);

    exception_verify_stack_once(tf, "EL0 trap");

    if (ec == 0x15U) {
        /* Normal completion syscall (SVC #0) from EL0 test code. */
        user_mode_set_last_result(tf->x[0]);
        user_mode_set_last_fault(0U, 0ULL);
        user_mode_return_to_kernel(0);
    }

    /* Handle EL0 Data Abort (0x24) or Instruction Abort (0x20) as protection violation. */
    address_space_t *cur = address_space_current();
    const char *proc_name = (cur != (address_space_t *)0 && cur->name[0] != '\0') ? cur->name : "unknown";
    if (cur != (address_space_t *)0) {
        cur->faulted = true;
    }

    user_mode_set_last_fault(ec, far);

    uart_puts("[R-OS][FAULT] Memory access violation\n");
    uart_puts("[R-OS][FAULT] Process: ");
    uart_puts(proc_name);
    uart_puts("\n");
    uart_puts("[R-OS][FAULT] Type: ");
    uart_puts(decode_exception_class(ec));
    uart_puts(" (EC=");
    uart_put_hex64((uint64_t)ec);
    uart_puts(", ESR_EL1=");
    uart_put_hex64(esr);
    uart_puts(")\n");
    uart_puts("[R-OS][FAULT] Unauthorized address: ");
    uart_put_hex64(far);
    uart_puts("\n");
    uart_puts("[R-OS][FAULT] Process execution stopped\n");

    user_mode_return_to_kernel(1);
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
