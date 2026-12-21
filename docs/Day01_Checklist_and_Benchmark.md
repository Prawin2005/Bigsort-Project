# R OS Day 01 — Execution Checklist & Benchmark Log

**Date:** 2026-12-21  
**Status:** **PASSED (10/10 Cold Boots Verified)**  
**Spec Reference:** [new.txt](file:///c:/Users/sukun/Desktop/Documentation/new.txt)

---

## 1. Verified Workstation Environment ([tool-versions.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/tool-versions.txt))

| Tool | Status | Observed Output / Path |
| :--- | :--- | :--- |
| **Git** | Verified | `git version 2.49.0.windows.1` (`C:\Program Files\Git\cmd\git.exe`) |
| **LLVM / Clang** | Verified | `clang version 23.1.7` (`x86_64-pc-windows-msvc`, `C:\Program Files\LLVM\bin\clang.exe`) |
| **LLD** | Verified | `LLD 23.1.7` (`C:\Program Files\LLVM\bin\ld.lld.exe`) |
| **LLVM Binary Tools** | Verified | `llvm-objdump.exe`, `llvm-readobj.exe` (`--elf-output-style=GNU`) |
| **QEMU** | Verified | `QEMU emulator version 11.2.0 (v11.2.0-12142-g6a538989ad)` (`C:\Program Files\qemu\qemu-system-aarch64.exe`) |

---

## 2. Debugging Note — Initial Failure & Resolution

Per Section 15 (*Record the first failing step*):
- **Initial Build Attempt (`0x40080000`):** QEMU `11.2.0` (`-machine virt -device loader,file=build/ros.elf,cpu-num=0`) aborted loading with:
  `Some ROM regions are overlapping: dtb (0x40000000 - 0x40100000) and build/ros.elf ELF program header segment 0 (0x40080000 - 0x400810f2)`.
- **Root Cause & Fix:** QEMU `11.2.0` reserves `0x40000000–0x40100000` (1 MiB) for the generated `dtb`. Updated [linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld) base address from `0x40080000` to **`0x40200000`**, cleanly eliminating the overlap.

---

## 3. Execution Checklist

### Environment
- [x] Git installed (`2.49.0.windows.1`)
- [x] LLVM/Clang installed (`23.1.7`)
- [x] LLD available (`23.1.7`)
- [x] QEMU installed (`11.2.0`)
- [x] PowerShell can find all required commands (with `C:\Program Files\LLVM\bin` and `C:\Program Files\qemu`)
- [x] Tool versions recorded ([tool-versions.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/tool-versions.txt))

### Source Implementation
- [x] R OS repository created
- [x] Directory structure created
- [x] ARM64 startup assembly written ([entry.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/boot/entry.S))
- [x] UART driver written ([uart.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/drivers/uart/uart.h), [uart.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/drivers/uart/uart.c))
- [x] Kernel boot routine written ([boot.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/core/boot.c))
- [x] ARM64 linker script written ([linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld))
- [x] Windows PowerShell build script written ([build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1))

### Build and Boot
- [x] ARM64 object files compiled (`entry.o`, `boot.o`, `uart.o`)
- [x] ELF image linked (`build/ros.elf`)
- [x] ELF architecture verified (`ELF64`, little-endian, `AArch64`, entry `0x40200000`, `PHDRS` `R E` / `RW`)
- [x] QEMU `virt` machine launched
- [x] Kernel entry reached (`ros_boot_main`)
- [x] Serial milestones captured
- [x] Serial log saved ([boot-01.serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/boot-01.serial.log))

### Evidence and Handover
- [x] Git commit created
- [x] Commit hash saved ([build-revision.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/build-revision.txt))
- [x] Tool versions saved ([tool-versions.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/tool-versions.txt))
- [x] Build command documented
- [x] QEMU command documented
- [x] First failure documented (initial `0x40080000` DTB overlap, fixed to `0x40200000`)

---

## 4. Captured Serial Output ([boot-01.serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/boot-01.serial.log))

```text

====================================
             R OS BOOT              
====================================
[R-OS] ARM64 startup reached
[R-OS] UART initialized
[R-OS] Kernel entry reached
[R-OS] Microkernel initialization started
[R-OS] Day 01 boot baseline reached
```

---

## 5. Cold-Boot Benchmark Results (10 Attempts)

> **Measurement Note:** Timings below are **host-observed QEMU launch-to-serial times** (from `Start-Process qemu-system-aarch64` on Windows until `[R-OS] Day 01 boot baseline reached` appeared in the serial log, polled at 25 ms intervals). These measure emulated QEMU startup + guest boot on the host, **not** physical Raspberry Pi 5 hardware boot time.

| Attempt | Boot result | Serial milestone reached | Host-observed time | Failure notes |
| :---: | :--- | :--- | :---: | :--- |
| 1 | Pass | `[R-OS] Day 01 boot baseline reached` | `685.6 ms` | None |
| 2 | Pass | `[R-OS] Day 01 boot baseline reached` | `976.8 ms` | None |
| 3 | Pass | `[R-OS] Day 01 boot baseline reached` | `773.8 ms` | None |
| 4 | Pass | `[R-OS] Day 01 boot baseline reached` | `1057.9 ms` | None |
| 5 | Pass | `[R-OS] Day 01 boot baseline reached` | `766.7 ms` | None |
| 6 | Pass | `[R-OS] Day 01 boot baseline reached` | `768.8 ms` | None |
| 7 | Pass | `[R-OS] Day 01 boot baseline reached` | `748.4 ms` | None |
| 8 | Pass | `[R-OS] Day 01 boot baseline reached` | `777.5 ms` | None |
| 9 | Pass | `[R-OS] Day 01 boot baseline reached` | `1063.2 ms` | None |
| 10 | Pass | `[R-OS] Day 01 boot baseline reached` | `1052.5 ms` | None |

**Observed Summary (10/10 Successful Cold Boots):**
- **Boot Count:** `10 / 10` passed
- **Minimum:** `685.6 ms`
- **Median:** `775.6 ms`
- **Worst-Case (Max):** `1063.2 ms`
