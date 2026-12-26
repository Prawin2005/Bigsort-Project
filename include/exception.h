#ifndef ROS_EXCEPTION_H
#define ROS_EXCEPTION_H

#include <stdint.h>

/* Must match vectors.S save/restore layout (272 bytes, 16-byte aligned). */
struct trap_frame {
    uint64_t x[31];   /* offset 0..240 (x0..x30) */
    uint64_t elr;     /* offset 248 (ELR_EL1) */
    uint64_t spsr;    /* offset 256 (SPSR_EL1) */
    uint64_t orig_sp; /* offset 264 (interrupted SP before pivoting to .exc_stack) */
};

void exception_init(void);
uint64_t exception_read_current_el(void);
uint64_t exception_read_vbar(void);
int exception_on_exc_stack(uint64_t addr);
void exception_verify_stack_once(const struct trap_frame *tf, const char *path_name);
int exception_trigger_test_brk(void);

void ros_sync_handler(struct trap_frame *tf);
void ros_lower_el_sync_handler(struct trap_frame *tf);
void ros_unsupported_handler(struct trap_frame *tf, uint64_t slot_id);

#endif
