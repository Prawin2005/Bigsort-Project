# R OS Day 03 — Exceptions, GICv2 & ARM Generic Timer Report

**Date:** 2026-12-23  
**Project:** R OS — Independent Agentic Operating System  
**Task:** Agentic OS E01 (Day 03 — Initialize Exceptions and Timer)  
**Spec Reference:** [day3.txt](file:///c:/Users/sukun/Desktop/Documentation/day3.txt)  
**Status:** **PASSED (Tests A, B, C, and D Verified)**

---

## 1. Recorded Evidence & Configuration (Section 17 Table)

| Information | Recorded Value |
| :--- | :--- |
| **Build revision** | Committed on branch `main` (see [build-revision.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/build-revision.txt)) |
| **Compiler version** | `clang version 23.1.7` / `LLD 23.1.7` (`--target=aarch64-none-elf`, via [build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1)) |
| **QEMU version** | `QEMU emulator version 11.2.0 (v11.2.0-12142-g6a538989ad)` |
| **Machine configuration** | `-machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial file:logs/day03_serial.log -no-reboot -device loader,file=build/ros.elf,cpu-num=0` |
| **CPU architecture** | `AArch64` (`ELF64`, little-endian, load/entry `0x40200000`) |
| **Current exception level** | `EL1` (`CurrentEL=0x4`) |
| **Vector base (`VBAR_EL1`)** | `0x40201000` (2 KB aligned, 16 slots × 128 bytes; `EL1h` Sync `+0x200`, `EL1h` IRQ `+0x280`) |
| **GIC version** | **GICv2** (`GICD_BASE=0x08000000`, `GICC_BASE=0x08010000`) |
| **Timer frequency (`CNTFRQ_EL0`)** | `62500000 Hz` (`62.5 MHz`) |
| **Timer interval** | `62500000 ticks` (`1 s`) via `CNTV_TVAL_EL0` / `CNTV_CTL_EL0 = 1` |
| **First timer tick** | Delivered cleanly (`[R-OS] Timer tick: 1`, followed by ticks 2, 3, 4, 5) |
| **Interrupt ID** | `27` (ARM Generic Virtual Timer PPI) |
| **Handler return (`eret`)** | **Pass** — main loop resumed cleanly after ticks 1, 2, and 3 |
| **Exception `EC`** | `0x3C` (`ESR_EL1=0xF2000000`, `ELR_EL1=0x402009F4`, `SPSR_EL1=0x600003C5`, `FAR_EL1=0x0`) |
| **Exception classification** | `Breakpoint` (`brk #0`, recovered via `tf->elr += 4` only when `g_expect_test_brk == 1`) |

---

## 2. Independent Test Verification (Section 15)

| Test | Verification Condition | Result |
| :--- | :--- | :---: |
| **Test A: Boot & Vectors** | Day 02 boot markers + `Current EL: 1` + `VBAR_EL1 = 0x40201000` + `Exception vectors installed` | **PASS** |
| **Test B: Timer** | Repeated virtual timer interrupts (`Timer tick: 1, 2, 3`, plus `4, 5` after Test D) | **PASS** |
| **Test C: IRQ Return** | `Timer handler executed` → `Timer rearmed` → `Interrupt acknowledged` → `Returning from IRQ` → `Kernel execution resumed (tick=1..3)` | **PASS** |
| **Test D: Exception** | Separate `brk #0` (IRQ masked during test) → `ESR_EL1=0xF2000000`, `EC=0x3C`, `Classification: Breakpoint`, `Exception handled`, `Kernel execution resumed` | **PASS** |

---

## 3. Repository Adaptations from Day 03 Outline

1. **Existing Toolchain & Layout Preserved:** Kept Day 01/02's `clang 23.1.7` / `ld.lld 23.1.7` / [build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1) and directory `kernel/arch/arm64/` (instead of creating a duplicate `kernel/arch/aarch64/` or `Makefile`).
2. **Load Address:** Kept `0x40200000` in [linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld) to stay above QEMU `11.2.0`'s reserved `dtb` region (`0x40000000–0x40100000`).
3. **Clean Terminal Output:** Replaced `"DAY 03 IMPLEMENTATION COMPLETE"` with `[R-OS][KERNEL] Exception and timer subsystems ready` while retaining all technical markers.
4. **Evidence Capture:** Serial trace is saved in [day03_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day03_serial.log); QEMU `stderr` was empty. Visual screenshots are not generated in headless CLI mode and can be captured directly from a live PowerShell run if needed.

---

## 4. Key Files Added / Updated

- **Headers:** [exception.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/exception.h), [gic.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/gic.h), [timer.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/timer.h), [interrupt.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/interrupt.h)
- **ARM64 Arch:** [vectors.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/vectors.S), [exception.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/exception.c), [gic.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/gic.c), [timer.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/timer.c), [interrupt.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/interrupt.c)
- **Updated:** [linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld) (`ALIGN(2048)` + `KEEP(*(.text.vectors))`), [uart.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/drivers/uart/uart.h) & [uart.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/drivers/uart/uart.c) (`uart_put_hex64`, `uart_put_u64`), [main.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/core/main.c), [build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1)
- **Serial Log:** [day03_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day03_serial.log)
