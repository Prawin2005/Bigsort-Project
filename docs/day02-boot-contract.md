# R OS Day 02 — Boot Entry & Kernel Handoff Contract

**Date:** 2026-12-22  
**Project:** R OS — Independent Agentic Operating System  
**Task:** Agentic OS E01 (Day 02 — Custom Boot Entry & Kernel Handoff)  
**Spec Reference:** [day2.txt](file:///c:/Users/sukun/Desktop/Documentation/day2.txt)  
**Status:** **PASSED (9/9 Ordered Serial Markers Verified)**

---

## 1. ELF Format & Architecture (`llvm-readobj --elf-output-style=GNU -h -l`)

| Property | Verified Value |
| :--- | :--- |
| **ELF Class** | `ELF64` |
| **Endianness** | 2's complement, little endian |
| **OS/ABI** | `UNIX - System V` |
| **Type** | `EXEC` (Executable file) |
| **Machine** | `AArch64` |
| **Entry Symbol** | `_start` ([entry.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/boot/entry.S)) |
| **Entry Point Address** | `0x40200000` |

---

## 2. Linker Memory Layout & Program Headers ([linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld))

### Load Address Adjustment Note (`0x40080000` → `0x40200000`)
- Initial Day 02 table assumed `. = 0x40080000`.
- On this workstation's **QEMU `11.2.0`** (`-machine virt`), QEMU reserves **`0x40000000–0x40100000`** for its generated `dtb` and rejects loading an ELF at `0x40080000` with `Some ROM regions are overlapping`.
- Linking at **`0x40200000`** places the entire R OS image cleanly above the 1 MiB `dtb` region while keeping all Day 02 section boundaries intact.

### Program Headers (`PT_LOAD`)
| Segment | Type | VirtAddr / PhysAddr | FileSiz | MemSiz | Flags | Sections |
| :---: | :--- | :--- | :---: | :---: | :---: | :--- |
| `00` | `LOAD` | `0x40200000` | `0x00115e` | `0x00115e` | `R E` (`FLAGS(5)`) | `.text`, `.rodata` |
| `01` | `LOAD` | `0x40201160` | `0x000000` | `0x040000` | `RW` (`FLAGS(6)`) | `.bss`, `.stack` |

### Key Linker Symbols (`llvm-nm -n .\build\ros.elf`)
| Symbol | Address | Purpose |
| :--- | :---: | :--- |
| `__image_start` / `_start` | `0x40200000` | Start of kernel image & ELF entry point |
| `ros_boot_entry_main` | `0x40200050` | Early C boot routine ([boot.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/core/boot.c)) |
| `ros_kernel_main` | `0x402000c0` | Separated kernel startup routine ([main.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/core/main.c)) |
| `uart_init` / `uart_putc` / `uart_puts` | `0x40200110` / `0x40200150` / `0x402001a0` | PL011 early serial console ([uart.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/drivers/uart/uart.c)) |
| `__bss_start` / `__bss_end` | `0x40201160` / `0x40201160` | `.bss` boundaries (size `0x0` in Day 02 baseline; 8-byte zero loop verified in `_start`) |
| `__stack_bottom` | `0x40201160` | Bottom of reserved `256 KiB` (`0x40000`) boot stack |
| `__stack_top` / `__image_end` | `0x40241160` | Top of initial stack & end of image (`0x40000` bytes) |

---

## 3. Stack & BSS Boundaries and Startup Assembly Guarantees

Verified in `llvm-objdump -d .\build\ros.elf` at `0x40200000 <_start>`:
1. **Interrupts Masked:** `msr daifset, #0xf` masks `D`, `A`, `I`, `F` exceptions.
2. **Stack Initialization & Alignment:** `ldr x0, =__stack_top` (`0x40241160`), `and x0, x0, #-16` (16-byte aligned), `mov sp, x0`.
3. **Frame Pointer Cleared:** `mov x29, xzr`.
4. **BSS Cleared:** Loop between `__bss_start` and `__bss_end` (`str xzr, [x0], #8`) runs before entering C.
5. **Handoff Boundary:** `bl ros_boot_entry_main` → initializes PL011 UART & prints `[R-OS][BOOT]` markers → calls `ros_kernel_main()` → prints `[R-OS][KERNEL]` markers → halts in `wfe`.

---

## 4. UART Address & Configuration ([uart.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/drivers/uart/uart.c))

| Parameter | Value |
| :--- | :--- |
| **Device** | ARM PL011 UART0 (QEMU `virt`) |
| **Base Address** | `0x09000000` |
| **Baud Configuration** | `115200` (assumes 24 MHz reference clock: `UART_IBRD = 13`, `UART_FBRD = 1`) |
| **Line Control (`UART_LCRH`)** | `0x70` (8-bit word length, FIFO enabled) |
| **Control (`UART_CR`)** | `0x301` (UART enable, TX enable, RX enable) |

---

## 5. QEMU Command & Captured Serial Markers

### Build & QEMU Launch Commands
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1

qemu-system-aarch64 `
    -machine virt `
    -cpu cortex-a57 `
    -smp 1 `
    -m 512M `
    -accel tcg `
    -display none `
    -monitor none `
    -serial file:logs/day02-boot.serial.log `
    -no-reboot `
    -device loader,file=build/ros.elf,cpu-num=0
```

### Actual Captured Output ([day02-boot.serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day02-boot.serial.log))
```text

[R-OS][BOOT] Entry reached
[R-OS][BOOT] Stack initialized
[R-OS][BOOT] BSS initialized
[R-OS][BOOT] Serial console initialized
[R-OS][BOOT] Handoff to kernel startup
[R-OS][KERNEL] Kernel startup reached
[R-OS][KERNEL] ARM64 execution confirmed
[R-OS][KERNEL] Microkernel initialization checkpoint
[R-OS][KERNEL] Boot handoff complete; kernel ready
```

### Actual Result & Failure Notes
- **Result:** All 9 ordered markers appeared in the exact expected sequence with empty QEMU `stderr`; QEMU stayed running cleanly in the `wfe` idle state (`ExitedEarly: False`) until stopped after capture.
- **First Failure / Prior Adjustment:** None during Day 02 execution at `0x40200000` (the Day 01 `0x40080000` DTB overlap on QEMU `11.2.0` was proactively accounted for in [linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld)).
- **Revision Drift Note:** Section 2 addresses above (`0x40201160` / `0x40241160`, `FileSiz=0x00115e`) record the initial Day 02 snapshot (`8d2b036`). Commit `d6333f0` updated the final printed marker to `"Boot handoff complete; kernel ready"` (+10 bytes), and subsequent Day 03–06 subsystems expanded the integrated image to `0x40200000–0x40267000` (see [day01-06-audit.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day01-06-audit.md) for current section headers, symbol addresses, and artifact hash).
