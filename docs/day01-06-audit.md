# R OS Days 01–06 — Consolidated Audit & Evidence Report

**Date:** 2026-12-26  
**Project:** R OS — Independent ARM64 Microkernel Operating System  
**Spec Reference:** [day1to6.txt](file:///c:/Users/sukun/Desktop/Documentation/day1to6.txt)  
**Status:** **PASSED — 34/34 Section 17 Items & 7/7 Critical Invariants Verified**

---

## 1. Build Artifact & Toolchain Evidence (Section 14)

| Item | Verified Value |
| :--- | :--- |
| **Artifact** | `build/ros.elf` (`113,800` bytes, `ELF64`, little-endian, `AArch64`, entry `0x40200000`) |
| **SHA-256** | `7AF833CDB1E366BCD210C214EBE603450B24EF08309F1FC5DDC6E7479BA45EC4` |
| **Build command** | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` (27 sources, `-O2 -Wall -Wextra -Werror`, exit code `0`) |
| **Toolchain** | `clang version 23.1.7`, `LLD 23.1.7`, `QEMU emulator version 11.2.0 (v11.2.0-12142-g6a538989ad)`, `git version 2.49.0.windows.1` ([tool-versions.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/tool-versions.txt)) |
| **QEMU config** | `-machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial file:logs/day06_serial.log -no-reboot -device loader,file=build/ros.elf,cpu-num=0` |
| **Primary serial log** | [day06_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day06_serial.log) (`STDERR: <empty>`, `ExitedEarly=False`, ticks `1–7`) |
| **Source revision** | Recorded in [build-revision.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/build-revision.txt) |

### Section Layout (`llvm-readobj --elf-output-style=GNU -S build/ros.elf`)

| Section | Address | Size | Flags | Purpose |
| :--- | :---: | :---: | :---: | :--- |
| `.text` | `0x40200000` | `0x006000` | `AX` | Boot entry, kernel, scheduler, context switch, `exception_vectors` (`0x40205800`) |
| `.rodata` | `0x40206000` | `0x00210b` | `AMS` | Read-only constants & log strings |
| `.data` | `0x40209000` | `0x00001c` | `WA` | Initialized data |
| `.bss` | `0x40209020` | `0x009190` | `WA` | Zeroed data, bitmaps, `g_exc_scratch_x1` (`0x40209040`) |
| `.stack` | `0x40213000` | `0x040000` | `WA` | 256 KiB boot/kernel stack (`__stack_top=0x40253000`) |
| `.exc_stack` | `0x40253000` | `0x010000` | `WA` | **64 KiB active EL1 exception stack** (`__exc_stack_top=0x40263000`) |
| `.pagetables` | `0x40263000` | `0x004000` | `WA` | 16 KiB kernel translation tables (`L1`, `L2_MMIO`, `L2_RAM`, spare) |

---

## 2. Full Line-by-Line Bug Audit & Fixes Applied

In addition to activating `.exc_stack` switching (`tf=0x40262EF0`), a full line-by-line review of all 27 sources identified and fixed these subtle edge cases and defensive gaps:

1. **Fail-stop suite checks & race-free `wfi` (`kernel/core/main.c`, `memory/memory_test.{h,c}`):** Checked return values of `kernel_memory_test()`, `test_process_isolation_suite()`, and `test_threads_suite()` so the kernel halts instead of printing `subsystems ready` on failure; masked IRQs across the `kernel_ticks == seen_ticks` check before `wfi` to eliminate missed-wakeup windows.
2. **NULL `prev` guard (`kernel/scheduler.c`):** Guarded `&prev->stack_pointer` when `prev == NULL` before calling `context_switch()`.
3. **Unchecked `scheduler_enqueue()` & TCB scrubbing (`thread/thread.c`):** Rolled back `cur->state` to `THREAD_RUNNING` if `scheduler_enqueue()` fails in `thread_yield()`; scrubbed `id`, `saved_registers`, `entry`, `address_space`, `stack_base`, and kept `state = THREAD_TERMINATED` in `thread_destroy_reaped()` and `thread_create_named()` failure path.
4. **39-bit canonical VA check & table rollback (`memory/page_table.c`):** Rejected `va >= (1ULL << 39)` (`T0SZ=25`) in `pt_map_page`, `pt_unmap_page`, and `pt_translate` to prevent `l1_index` aliasing; rolled back freshly allocated `L2`/`L3` tables if `pt_map_page` fails.
5. **64-bit overflow & DTB size validation (`memory/page_allocator.c`, `memory/memory_map.c`):** Added `size > UINT64_MAX - start` checks before computing `start + size`, and bounded DTB `totalsize` to `[40, ROS_RAM_SIZE]`.
6. **Hardware cache coherency & bounds (`tests/test_process_isolation.c`):** Added `dc cvau` cache-line cleaning (using `CTR_EL0.DminLine`) before `ic iallu` and `size <= PAGE_SIZE` bounds check before copying `EL0` test code.
7. **Direct `BLOCKED` enqueue & `TERMINATED` checks (`tests/test_threads.c`):** Verified `scheduler_enqueue()` directly rejects a live `BLOCKED && in_use` thread (`Thread A`) and verified `g_thread_c->state == THREAD_TERMINATED`.
8. **Exception stack alignment & restore safety (`kernel/arch/arm64/vectors.S`, `exception.c`, `drivers/uart/uart.c`):** Verified `orig_sp` is non-zero and 16-byte aligned; asserted `msr daifset, #0x2` before restoring `orig_sp` in `restore_frame_and_eret`; added `NULL` guard in `uart_puts()`.

> **Hardware Note on `FAR_EL1` during `brk #0`:** `logs/day06_serial.log` shows `FAR_EL1 captured: 0x400000` on `brk #0` (`EC=0x3C`). That value is the residual address from the earlier Day 05 RO-code write abort — ARMv8 leaves `FAR_EL1` architecturally UNKNOWN for non-abort exceptions such as `brk #0`.

### Active `.exc_stack` Runtime Proofs ([day06_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day06_serial.log))
- `EL0 trap`: `[R-OS] Exception stack active on EL0 trap (tf=0x40262EF0, orig_sp=0x40252EA0)`
- `IRQ`: `[R-OS] Exception stack active on IRQ (tf=0x40262EF0, orig_sp=0x40252FC0)`
- `Sync` (`brk #0`): `[R-OS] Exception stack active on Sync (tf=0x40262EF0, orig_sp=0x40252FA0)`
- In all three paths, `tf = 0x40263000 - 272 = 0x40262EF0` (16-byte aligned inside `.exc_stack`) while `orig_sp` remained 16-byte aligned inside the boot stack (`0x40213000–0x40253000`) and was restored cleanly on `eret`.

---

## 3. Cold-Boot Benchmarks (10/10 Samples Each)

### Day 01 Minimal Boot Baseline (`logs/bench/boot-01..10.serial.log`)
- **Result:** `10 / 10` passed (`Min=685.6 ms`, `Median=775.6 ms`, `Max=1063.2 ms`) — host-observed QEMU launch-to-serial time.

### Final Integrated Days 01–06 Image (`logs/bench_day06/boot-01..10.serial.log`)
> **Measurement Note:** Timings measure host-observed QEMU launch until `[R-OS][KERNEL] Microkernel memory, isolation, thread, exception, and timer subsystems ready` appeared (polled every `25 ms`). That path intentionally waits for **two 1-second virtual timer interrupts (`~2000 ms`)** before `brk #0` and the ready marker, so cold boot + MMU + full 130,713-page exhaustion test + EL0 isolation + thread scheduler completes in **~0.5 s**.

| Attempt | Result | Host-Observed Time | Attempt | Result | Host-Observed Time |
| :---: | :---: | :---: | :---: | :---: | :---: |
| 01 | PASS | `2521.8 ms` | 06 | PASS | `2479.3 ms` |
| 02 | PASS | `2648.6 ms` | 07 | PASS | `2502.2 ms` |
| 03 | PASS | `2482.9 ms` | 08 | PASS | `2547.0 ms` |
| 04 | PASS | `2499.8 ms` | 09 | PASS | `2599.6 ms` |
| 05 | PASS | `2475.6 ms` | 10 | PASS | `2577.7 ms` |

- **Integrated Summary:** `10 / 10` passed | **Min:** `2475.6 ms` | **Median:** `2512.0 ms` | **Max:** `2648.6 ms`

---

## 4. Section 17 Completion Checklist (34 / 34 PASSED)

### E01 – Boot and Execution Foundation (11 / 11)
- [x] Windows-host toolchain and QEMU versions recorded ([tool-versions.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/tool-versions.txt))
- [x] Fixed ARM64 QEMU configuration saved (`virt,gic-version=2`, `cortex-a57`, `512M`, `tcg`)
- [x] Reproducible build command documented ([build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1), [README.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/README.md))
- [x] Image/entry contract written ([day02-boot-contract.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day02-boot-contract.md))
- [x] Linker layout inspected (`llvm-readobj --elf-output-style=GNU -S build/ros.elf`)
- [x] Early stack initialized and verified (`0x40213000–0x40253000`, 16-byte aligned)
- [x] UART early output captured ([boot-01.serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/boot-01.serial.log), [day02-boot.serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day02-boot.serial.log))
- [x] Kernel handoff verified (`ros_boot_entry_main` -> `ros_kernel_main`)
- [x] Exception vectors & active `.exc_stack` installed and tested (`VBAR_EL1=0x40205800`, `EL0 trap`/`IRQ`/`Sync` all verified on `0x40262EF0`)
- [x] Generic Timer first tick captured (`62.5 MHz`, PPI `#27`, ticks `1–7`)
- [x] Cold-boot samples and boot-time summary recorded (10/10 Day 01 + 10/10 integrated image)

### E02 – Memory Foundation (7 / 7)
- [x] RAM and reserved-region map documented (`8` regions, DTB `0xD00DFEED` verified)
- [x] MMIO excluded from ordinary RAM allocator (`0x08000000`, `0x09000000` mapped `Device-nGnRnE`)
- [x] Page allocator initializes safely (`131072` total, `359` reserved, `130713` free)
- [x] Allocate/free tests pass (`0x40100000–0x40104000`, reallocated cleanly)
- [x] Double-free and invalid-free are rejected (`UNALIGNED`, `OUT_OF_RANGE`, `RESERVED`, `DOUBLE_FREE`)
- [x] Exhaustion returns a defined failure (`130713` pages exhausted cleanly, `0x40100000–0x5FFFF000`)
- [x] Initial kernel mappings verified (`SCTLR_EL1=0xC5183D`, `M=1,C=1,I=1`)

### E02 – Address-Space Protection (8 / 8)
- [x] Two independent address spaces created (`Process A ASID=3`, `Process B ASID=4`)
- [x] Separate page-table roots verified (`A L1=0x40100000`, `B L1=0x40108000`)
- [x] Same VA maps to distinct PAs (`0x500000` -> `0x40104000` vs `0x4010C000`)
- [x] EL0 user test executes successfully (via `eret` / `SVC #0`)
- [x] User-to-kernel write is denied by hardware (`EC=0x24`, `ESR_EL1=0x9200004E`)
- [x] Cross-process private access is denied (`A->B` `0x9200000E`, `B->A` `0x9200004E`)
- [x] NX execution test is denied (`EC=0x20`, `ESR_EL1=0x8200000F`, plus RO code write `0x9200004F`)
- [x] Address-space switching and TLB handling verified (`A->B->A`, zero-leak cleanup `free=130713`)

### E02 – Thread Management (8 / 8)
- [x] TCB and thread states implemented (`MAX_THREADS=16`, `NEW`/`READY`/`RUNNING`/`BLOCKED`/`TERMINATED`)
- [x] Ready queue operations tested (FIFO, duplicate/invalid-state rejection)
- [x] Initial thread context constructed (`96`-byte frame, `thread_entry_trampoline`)
- [x] Context-switch assembly matches C layout (`x19–x28, x29, x30, SP`, `switch_with_sentinels` zero mismatch)
- [x] Two test threads alternate (`Execution trace: ABCABABBAB (switches=10)`)
- [x] Yield transition verified (`RUNNING -> READY`, `PASS`)
- [x] Block and wake transitions verified (`RUNNING -> BLOCKED -> READY`, `B` self-selected while `A` blocked)
- [x] Exit and deferred stack reclamation verified (`RUNNING -> TERMINATED`, `C` excluded, `free=130713`)

---

## 5. Section 13.1 Critical Invariants (7 / 7 Verified)

1. Reserved memory & MMIO are never handed out as ordinary physical pages.
2. Kernel mappings remain valid across `EL0` address-space switches.
3. Only configured `EL0` mappings are reachable from user mode.
4. Scheduler never selects `BLOCKED` or `TERMINATED` threads.
5. Active thread stack is never freed while in use (deferred reclamation in `scheduler_finish_switch()`).
6. Interrupt handlers perform bounded work (increment tick, rearm, EOI, `eret`).
7. Exhaustion and invalid requests fail explicitly without silent corruption.

---

## 6. Post-Day-06 Scope Boundaries (Section 16)

Intentionally deferred to later milestones per [day1to6.txt](file:///c:/Users/sukun/Desktop/Documentation/day1to6.txt):
- **E03 – IPC:** Endpoints, message passing, capability checks, shared memory.
- **Preemptive scheduling & full `EL0` thread frames:** Timer-driven preemption, `x0–x30`/`SP_EL0`/`ELR_EL1`/`SPSR_EL1` per-thread trap frames, priorities.
- **Higher-half kernel & hardening:** `TTBR1_EL1`, `L3` kernel W^X split, dynamic FDT `/memory` parsing, ASID recycling, `process/` manager, SMP.
- **Drivers, security, Kernel Intelligence Layer, local AI/agents, and industrial hardware pilot.**
