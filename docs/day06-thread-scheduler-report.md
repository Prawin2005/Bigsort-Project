# R OS Day 06 — Thread Lifecycle and Context Switching Report

**Date:** 2026-12-26  
**Project:** R OS — Custom Microkernel Development  
**Milestone:** Agentic OS E02 — Microkernel CPU, Memory and IPC (Day 06)  
**Spec Reference:** [day6.txt](file:///c:/Users/sukun/Desktop/Documentation/day6.txt)  
**Status:** **PASSED (Cooperative Kernel-Thread Scheduler, ARM64 Context Switch, Lifecycle & Zero-Leak Reclamation Verified)**

---

## 1. Completed Scheduler & Lifecycle Verification Checklist (Section 19)

| Test | Expected Result | Actual Result (QEMU `virt`, Live MMU + `EL1`) | Status |
| :--- | :--- | :--- | :---: |
| **Thread creation** | `NEW -> READY` | `Thread A (id=1, sp=0x40100FA0)`, `Thread B (id=2, sp=0x40101FA0)`, and `Test thread (id=3, sp=0x40102FA0)` allocated 4 KB aligned stacks and transitioned `NEW -> READY` | **PASS** |
| **Thread selection** | `READY -> RUNNING` | FIFO round-robin scheduler selected `READY` threads in order (`switches=10`) | **PASS** |
| **Context save** | Registers preserved | `context_switch` saved `x19–x28`, `x29`, `x30`, and `SP` (96-byte frame); `switch_with_sentinels` verified all `x19–x28` preserved across `yield` and `block` (`Context save: PASS`) | **PASS** |
| **Context restore** | Execution resumes correctly | Restored context resumed exact return point after `yield` and `block` with zero register mismatches (`Context restore: PASS`) | **PASS** |
| **Thread yield** | `RUNNING -> READY` | `Thread A` and `Thread B` voluntarily transitioned `RUNNING -> READY` and re-entered the FIFO ready queue (`Thread yield: PASS`) | **PASS** |
| **Thread block** | `RUNNING -> BLOCKED` | `Thread A` transitioned `RUNNING -> BLOCKED` and was removed from runnable scheduling (`Thread block: PASS`) | **PASS** |
| **Thread wake** | `BLOCKED -> READY` | `Thread B` woke `Thread A` (`BLOCKED -> READY`), and `Thread A` subsequently resumed after wake (`Thread wake: PASS`) | **PASS** |
| **Thread exit** | `RUNNING -> TERMINATED` | `Test thread`, `Thread A`, and `Thread B` exited cleanly (`RUNNING -> TERMINATED`); deferred reclamation freed all stacks (`free=130713`) (`Thread exit: PASS`) | **PASS** |
| **Two-thread alternation** | Both execute | `Execution trace: ABCABABBAB (switches=10)` demonstrates alternating execution between `Thread A` and `Thread B` | **PASS** |
| **Blocked thread exclusion** | Not scheduled | While `Thread A` was `BLOCKED`, `Thread B` ran and yielded, re-selecting `Thread B` without selecting `Thread A` | **PASS** |
| **Terminated thread exclusion** | Never scheduled again | After `Test thread` (`C`) exited on its first run, it never reappeared in `ABCABABBAB`; invalid wake/enqueue transitions were rejected (`Invalid state transitions rejected: PASS`) | **PASS** |

---

## 2. Architecture & Design Summary

- **Thread Control Block ([thread.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread.h)):** Static pool of `MAX_THREADS = 16` TCBs storing `id`, `stack_pointer`, `stack_base`, `stack_size` (`4096` bytes / 1 page), `saved_registers[12]` (snapshot of `x19–x28`, `x29`, `x30`), `state`, `entry`, `address_space`, `next`, `in_use`, `in_ready_queue`, `is_bootstrap`, `reap_pending`, and `name[16]`.
- **Lifecycle States:** `THREAD_NEW`, `THREAD_READY`, `THREAD_RUNNING`, `THREAD_BLOCKED`, `THREAD_TERMINATED`.
- **Ready Queue ([thread_queue.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_queue.h), [thread_queue.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_queue.c)):** Single-core FIFO queue with head/tail pointers; rejects `NULL`, duplicate enqueue, and non-`READY` threads (`BLOCKED`/`TERMINATED`).
- **Context Frame & ARM64 Switch ([thread_context.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_context.h), [context_switch.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/context_switch.S), [thread_entry.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/thread_entry.S)):**
  - Frame size: `THREAD_CONTEXT_FRAME_SIZE = 96` bytes (16-byte aligned per AAPCS64).
  - Initial `sp` sits 96 bytes below the top of the 4 KB page (e.g., `0x40100FA0`, `0x40101FA0`, `0x40102FA0`), with `x30` pointing to `thread_entry_trampoline`.
  - `context_switch(uint64_t *old_sp, uint64_t new_sp)` saves `x19–x28`, `x29`, `x30`, stores `sp` to `*old_sp`, loads `new_sp`, restores registers, and executes `ret`.
  - `switch_with_sentinels(uint64_t seed, uint64_t is_block)` loads distinct values (`seed + 0..9`) into `x19–x28` across real `thread_yield()` / `thread_block()` calls and returns the mismatch count.
  - Because all Day 06 threads are kernel threads sharing the kernel address space, `TTBR0_EL1` is not rewritten on every switch; the `address_space` field is retained in `thread_t` for future `EL0` thread scheduling.
- **Bootstrap & Deferred Stack Reclamation ([thread.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread.c), [scheduler.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/scheduler.c)):**
  - `g_bootstrap` (`id=0`) represents `ros_kernel_main()` so `scheduler_start()` returns cleanly to kernel initialization once all runnable threads exit.
  - Exiting threads mark `state = THREAD_TERMINATED` and `reap_pending = true` without freeing their own active stack; `scheduler_finish_switch()` snapshots the outgoing thread's saved registers and calls `scheduler_reap_terminated()` after switching stacks.

---

## 3. Build Symbols & Regression Verification

- **Build:** 27 source files compiled cleanly with `clang` / `ld.lld` (`-O2 -Wall -Wextra -Werror`, zero warnings/errors) into `build/ros.elf`.
- **Key Symbol Addresses (`llvm-nm -n build/ros.elf`):**
  - `_start` / `__image_start` / `__kernel_start`: `0x40200000`
  - `ros_boot_entry_main`: `0x40200050`
  - `ros_kernel_main`: `0x402000c0`
  - `scheduler_init`: `0x40200240`
  - `scheduler_finish_switch`: `0x402002b0`
  - `scheduler_start`: `0x402002f0`
  - `scheduler_schedule`: `0x40200360`
  - `context_switch`: `0x40201acc`
  - `switch_with_sentinels`: `0x40201b18`
  - `thread_entry_trampoline`: `0x40201c10`
  - `thread_bootstrap_enter`: `0x40203db0`
  - `exception_vectors`: `0x40205800`
  - `__bss_start`: `0x40209020` (`g_exc_scratch_x1`: `0x40209040`)
  - `__bss_end`: `0x402121b0`
  - `__stack_bottom` / `__stack_top`: `0x40213000` / `0x40253000`
  - `__exc_stack_bottom` / `__exc_stack_top`: `0x40253000` / `0x40263000`
  - `__page_tables_start`: `0x40263000`
  - `__image_end`: `0x40267000`
- **Execution Trace Summary ([day06_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day06_serial.log)):**
  - `Thread A` (`id=1`), `Thread B` (`id=2`), `Test thread` (`id=3`) created with `free=130713` baseline.
  - `Execution trace: ABCABABBAB (switches=10)` (`A` -> `B` -> `C` exit -> `A` -> `B` -> `A` block -> `B` -> `B` self-select while `A` blocked -> `B` wakes `A` -> `A` exit -> `B` exit -> bootstrap resume).
  - Deferred reclamation confirmed zero page leak (`free=130713`).
- **Subsystem Regressions Passed in Same Boot:**
  - Day 04 memory map (`131072` total, `359` reserved, `130713` free), live MMU (`SCTLR_EL1=0xC5183D`), allocation/release/invalid-free/exhaustion tests.
  - Day 05 `EL0` user address spaces (`ASID=3, 4`), cross-process/kernel/execute/RO-code fault denials, `TTBR0_EL1` switching, and zero-leak cleanup (`free=130713`).
  - Active `.exc_stack` (`0x40253000–0x40263000`) verified on all three entry paths (`tf=0x40262EF0`, 16-byte aligned): `EL0 trap` (`orig_sp=0x40252EA0`), `IRQ` (`orig_sp=0x40252FC0`), and `Sync` (`orig_sp=0x40252FA0`).
  - Day 03 GICv2 Virtual Timer PPI `#27` ticks `1–7` and controlled `EL1` `brk #0` (`EC=0x3C`, `ESR_EL1=0xF2000000`, `ELR_EL1=0x40201774`).

---

## 4. Known Issues & Pending Tasks

1. **Cooperative Single-Core Only:** Timer-driven preemptive scheduling (rescheduling from GICv2 PPI `#27` IRQ) and SMP multi-core scheduling are not yet implemented.
2. **Kernel Threads Only:** `context_switch` preserves callee-saved `EL1` registers (`x19–x28`, `x29`, `x30`, `SP`). User-mode (`EL0`) threads will require saving/restoring the full exception trap frame (`x0–x30`, `SP_EL0`, `ELR_EL1`, `SPSR_EL1`) and switching `TTBR0_EL1` when `address_space` differs.
3. **Fixed Static TCB Pool:** `MAX_THREADS = 16` with 1 x 4 KB stack page per thread and no stack guard pages yet; dynamic scaling and guard pages should be added once virtual kernel heap/VM matures.
4. **No Event Wait Queues or IPC Blocking Yet:** `thread_block()` / `thread_wake()` are currently exercised directly by the test harness; IPC message queues and sleep/timer wait queues belong to upcoming milestones.
5. **No Priority Bands or Fairness Policies:** Scheduling is strictly FIFO round-robin without priority queues or CPU budget enforcement.

---

## 5. Key Files & Evidence

- **Scheduler & Thread Subsystem:** [scheduler.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/scheduler.h), [scheduler.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/scheduler.c), [thread.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread.h), [thread.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread.c), [thread_context.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_context.h), [thread_context.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_context.c), [thread_queue.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_queue.h), [thread_queue.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/thread/thread_queue.c)
- **ARM64 Assembly:** [context_switch.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/context_switch.S), [thread_entry.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/thread_entry.S)
- **Kernel Integration & Build:** [main.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/core/main.c), [build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1)
- **Test Suite:** [day06_tests.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/tests/day06_tests.h), [test_threads.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/tests/test_threads.c)
- **Captured Serial Log:** [day06_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day06_serial.log)
- **Git Revision:** Recorded in [build-revision.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/build-revision.txt) (tag `day06-baseline`)
