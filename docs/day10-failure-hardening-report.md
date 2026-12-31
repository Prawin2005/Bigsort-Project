# R OS Day 10 — Harden Kernel Boot and Failure Handling Report

**Date:** 2026-12-31  
**Project:** R OS — Independent ARM64 Microkernel Operating System  
**Experiment:** Agentic OS E01 — Custom Boot and QEMU Baseline (Day 10)  
**Spec Reference:** `day10.txt`  
**Base Revision (Day 09 preserved):** `0052d3569be035d7df51be813da0ca3cd39aad48` (tag `day09-baseline`)  
**Status:** **PASSED (5 / 5 Executable Cases × 3 Runs = 15 / 15 PASS; `F-05` Honestly Marked `NOT IMPLEMENTED`)**

---

## 1. Inspected Boot & Runtime Path (Last Reliable Checkpoints)

| File | Function / Symbol | Last Reliable Checkpoint |
| :--- | :--- | :--- |
| [entry.S](../boot/entry.S) | `_start` | Masks `DAIF`, aligns `SP` to 16 B, zeroes `.bss`, branches to `ros_boot_entry_main` |
| [linker.ld](../arch/arm64/linker.ld) | `0x40200000–0x40277000` | Separate `.text`/`.rodata`/`.data`/`.bss`/`.stack`/`.exc_stack`/`.pagetables` |
| [uart.c](../drivers/uart/uart.c) | `uart_init`, `uart_puts` | PL011 `@ 0x09000000` (`115200`, 8N1, FIFO enabled) |
| [boot.c](../kernel/core/boot.c) | `ros_boot_entry_main` | Prints 5 ordered `[R-OS][BOOT]` markers and hands off to `ros_kernel_main` |
| [vectors.S](../kernel/arch/arm64/vectors.S) / [exception.c](../kernel/arch/arm64/exception.c) | `exception_init`, `ros_sync_handler` | `VBAR_EL1` installed; active `.exc_stack` pivot; structured `FAULT_EVENT` on unhandled `EL1` sync |
| [gic.c](../kernel/arch/arm64/gic.c) / [timer.c](../kernel/arch/arm64/timer.c) / [interrupt.c](../kernel/arch/arm64/interrupt.c) | `gic_init`, `timer_init`, `ros_irq_handler` | GICv2 PPI `#27`, `CNTFRQ_EL0 = 62.5 MHz`, EOI before IRQ preemption |
| [main.c](../kernel/core/main.c) | `ros_kernel_main` | Fail-stops on failed memory/isolation/thread/scheduler/IPC suites; emits final `subsystems ready` only if all pass |
| [fault_report.h](../include/fault_report.h) / [fault_report.c](../kernel/core/fault_report.c) | `ros_report_fault_event` | Compact structured single-line serial fault record (no dynamic allocation) |

---

## 2. Structured Fault-Report Format

```text
[R-OS][FAULT_EVENT] event=<TYPE> subsystem=<SUB> class=<CLASS> id=<ID> addr=<HEX> reg=<HEX> action=<ACTION> detail=<MSG>
```

- **Test-only build switch ([build.ps1](../scripts/build.ps1)):** `-FaultCase <NONE|F01|F02|F03|F04> -OutElf <path>`.
- Default `-FaultCase NONE` defines **no** `-DROS_FAULT_INJECT_*` macros and leaves the normal boot path completely unchanged (`safe_halt()` is also compiled out in normal builds).
- **Normal binary proof ([hashes.txt](../logs/day10/hashes.txt)):** Binary ASCII scan of `build/ros.elf` confirmed **`False`** for all 7 needles: `'F-01'`, `'F-02'`, `'F-03'`, `'F-04'`, `'ROS_FAULT_INJECT'`, `'Injecting F-02'`, and `'Timer not observed within deadline'`.

---

## 3. Environment & Build Hashes

- **Host OS & Shell:** Windows 10/11, PowerShell `5.1.26100.10248`
- **Toolchain:** `clang 23.1.7`, `LLD 23.1.7`, `QEMU emulator version 11.2.0 (v11.2.0-12142-g6a538989ad)`
- **Machine Config:** `-machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -no-reboot`

| Case | Build Flag | Output ELF | Size (bytes) | SHA-256 |
| :---: | :---: | :--- | :---: | :--- |
| `F-01` | `-FaultCase F01` | `build/ros_f01.elf` | `160,368` | `BC6F19D361FD9AADA065A6D6A73387DF2E6AAEEF681D5F90F70FC69A4C6C7FDD` |
| `F-02` | `-FaultCase F02` | `build/ros_f02.elf` | `160,368` | `8BCC6BC3AB519D18F5D3701CD01B6B786D099B9EB4EF22C412938F67ACEFFDCF` |
| `F-03` | `-FaultCase F03` | `build/ros_f03.elf` | `160,368` | `836B686D10AD3F43A887F4785A4FD78395B24507FF4476AEE208A80B9C128561` |
| `F-04` | `-FaultCase F04` | `build/ros_f04.elf` | `160,368` | `4C0FC62282D25AAC20702EBD54D2D5E1F2B77EBB1F49C9B33A5C6E17C08BA3C0` |
| `F-06` | `-FaultCase NONE` | `build/ros.elf` | `160,368` | `F0AF89FBCE7F9DDDC1E2DC272258925BE8A9561200814C21C26B009BEE884114` |

*(Temporary `build/ros_f01..f04.elf` binaries were deleted after evidence capture; `build/ros.elf` remains the clean normal image.)*

---

## 4. Required Failure Matrix (Section 5)

| ID / Case | Exact Reproduction Command (PowerShell) | Observed Key Serial Evidence | Expected Safe Behaviour | Runs / Status |
| :--- | :--- | :--- | :--- | :---: |
| **F-01** Startup stage failure | `.\scripts\build.ps1 -FaultCase F01 -OutElf build/ros_f01.elf`; `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial file:logs/day10/F-01-run1.log -no-reboot -device loader,file=build/ros_f01.elf,cpu-num=0` | `[R-OS][FAULT_EVENT] event=STARTUP_FAILURE subsystem=PLATFORM_MEMORY class=REQUIRED_INIT_FAILED id=F-01 addr=0x0 reg=0x0 action=SAFE_HALT detail=Required paging initialization unavailable` | Aborts startup via `safe_halt()`; **no** `MMU enabled` or `subsystems ready` emitted | `3/3` **PASS** ([logs](../logs/day10/F-01-run1.log)) |
| **F-02** Exception report | `.\scripts\build.ps1 -FaultCase F02 -OutElf build/ros_f02.elf`; same QEMU command with `build/ros_f02.elf` | `[R-OS][TEST] Injecting F-02 controlled unarmed EL1 breakpoint` → `[R-OS] Classification: Breakpoint` → `[R-OS][FAULT_EVENT] event=EXCEPTION subsystem=CPU_EL1 class=Breakpoint id=F-02 addr=0x4020026C reg=0xF2000000 action=SAFE_HALT detail=Controlled unarmed EL1 synchronous exception` | Enters trusted `ros_sync_handler`, logs `ELR`/`ESR`/`EC=0x3C`, halts safely; **no** recovery or `READY` | `3/3` **PASS** ([logs](../logs/day10/F-02-run1.log)) |
| **F-03** Timer missing / timeout | `.\scripts\build.ps1 -FaultCase F03 -OutElf build/ros_f03.elf`; same QEMU command with `build/ros_f03.elf` | `[R-OS][FAULT_EVENT] event=TIMER_TIMEOUT subsystem=TIMER class=MISSING_TICK id=F-03 addr=0x0 reg=0x0 action=SAFE_HALT detail=Timer not observed within deadline` (`CNTV_CTL_EL0=3` masked; 200 ms bounded wait) | Reports timeout with `reg=0x0` (zero fabricated ticks); halts safely; **no** `READY` | `3/3` **PASS** ([logs](../logs/day10/F-03-run1.log)) |
| **F-04** Service startup failure | `.\scripts\build.ps1 -FaultCase F04 -OutElf build/ros_f04.elf`; same QEMU command with `build/ros_f04.elf` | `[R-OS][TEST] F-04 dependent request status: INVALID_STATE` → `[R-OS][FAULT_EVENT] event=SERVICE_STARTUP_FAILURE subsystem=IPC_SERVICE class=SERVICE_INIT_FAILED id=F-04 addr=0x1 reg=0xC action=SERVICE_STOPPED_SAFE_HALT detail=ADD service failed startup; dependent request rejected` | Service stays `CREATED` (never healthy); dependent IPC request rejected (`INVALID_STATE`); halts safely; **no** `READY` | `3/3` **PASS** ([logs](../logs/day10/F-04-run1.log)) |
| **F-05** Service health / restart limit | N/A — no `service_supervisor` exists yet (planned for E03 Day 12) | Missing checkpoint: `service_supervisor` health-check loop, retry counter, backoff & quarantine | Bounded restart then quarantine/stop | **NOT IMPLEMENTED** |
| **F-06** Normal boot regression | `.\scripts\build.ps1 -FaultCase NONE -OutElf build/ros.elf`; same QEMU command with `build/ros.elf` | `Timer tick: 1`, `Timer tick: 2`, `Classification: Breakpoint`, `[R-OS][KERNEL] Microkernel memory, isolation, thread, scheduler, IPC, exception, and timer subsystems ready`, `Timer tick: 3, 4` | Normal boot completes cleanly with zero `[R-OS][FAULT_EVENT]` lines and zero test hooks compiled in | `3/3` **PASS** ([logs](../logs/day10/F-06-run1.log)) |

*(All 15 logs `F-01-run1..3.log`, `F-02-run1..3.log`, `F-03-run1..3.log`, `F-04-run1..3.log`, `F-06-run1..3.log` are saved in [logs/day10/](../logs/day10/) with empty QEMU `stderr`.)*

---

## 5. Results Summary Table (Section 10)

| Summary Field | Recorded Value | Evidence Reference |
| :--- | :--- | :--- |
| Cases planned / executed | `6` planned / `5` executed (`1` honestly `NOT IMPLEMENTED`) | Matrix above / [logs/day10/](../logs/day10/) |
| `PASS` / `FAIL` / `NOT IMPLEMENTED` | `5` / `0` / `1` (`F-05`) | Matrix above |
| `BLOCKED` / `INCONCLUSIVE` | `0` / `0` | Matrix above |
| Normal boot regression | **`PASS`** (`3/3`, zero fault events, `0/7` needles in ELF) | [F-06-run1.log](../logs/day10/F-06-run1.log), [hashes.txt](../logs/day10/hashes.txt) |
| Most important failure verified | `F-02` unarmed `EL1` `brk #0` (`ELR=0x4020026C`, `ESR=0xF2000000`) & `F-03` suppressed timer tick (`200 ms` bounded deadline, `reg=0x0`) | [F-02-run1.log](../logs/day10/F-02-run1.log), [F-03-run1.log](../logs/day10/F-03-run1.log) |
| Safe-stop behaviour verified | All `4` fault-injection cases (`F-01`..`F-04`) emitted structured `FAULT_EVENT`, never emitted `subsystems ready`, and entered `safe_halt()` (`disable_irq(); wfe`) | `logs/day10/F-01..04-run*.log` |
| Outstanding risks | No hardware watchdog yet, no `service_supervisor` retry/quarantine (`F-05`), and `F-02` leaves `FAR_EL1` UNKNOWN for non-abort `EC=0x3C` (mitigated by logging `ELR_EL1`/`ESR_EL1` in `FAULT_EVENT`) | Section 6 below |

---

## 6. Unfinished Items & Next Actions

| Item | Status | First Missing Checkpoint | Owner | Dependency / Next Action |
| :--- | :---: | :--- | :--- | :--- |
| **`F-05` Service health & bounded restart** | `NOT IMPLEMENTED` | `service_supervisor` health loop, retry limit, backoff & quarantine | Prawin Lakhman K | Implement in **E03 Day 12 (Service supervisor)** once E02 closes (Day 11) |
| **Hardware watchdog / board reset** | Deferred | Platform watchdog driver (not in QEMU `virt` E01 baseline) | E06 Hardware Team | Add during Raspberry Pi 5 integration (Days 24–26) |

---

## 7. Section 8 Acceptance Criteria (7 / 7 PASSED)

- [x] Completed failure matrix covers startup, exception/fault, timer timeout, service startup, and service restart/health (`F-05` explicitly `NOT IMPLEMENTED`).
- [x] Every executable case has an exact PowerShell reproduction command, build flag, and unique test ID.
- [x] Serial output identifies each injected failure and never falsely emits `READY`.
- [x] Observed safe-stop behaviour matches predeclared expectation on all executed cases (`15/15` runs).
- [x] Normal boot regression passes (`3/3`) with fault injection disabled (`0/7` needles in `build/ros.elf`).
- [x] Logs, image hashes, source revision, tool versions, QEMU config, and run counts are retained.
- [x] Unfinished items list owner, first missing checkpoint, and next action.

---

## 8. Next Milestone

- **Day 11 (E02):** Close microkernel acceptance checklist (Days 01–10 consolidation).
