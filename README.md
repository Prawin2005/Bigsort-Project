# R OS — Day 01: Windows Host Setup, ARM64 Build and QEMU Boot Baseline

**Project:** R OS — Independent Agentic Operating System  
**Task:** Agentic OS E01 — Custom Boot and QEMU Baseline  
**Host OS:** Windows 10/11 (64-bit) with native PowerShell + LLVM/Clang + LLD + QEMU  
**Target:** `aarch64-none-elf` on QEMU `virt` (`cortex-a57`, 1 CPU, 512 MB RAM, PL011 UART0 `@ 0x09000000`)

---

## 1. Prerequisites (Windows Native Toolchain)

Install Git (already present), LLVM (`clang`, `ld.lld`, `llvm-readelf`, `llvm-objdump`), and QEMU (`qemu-system-aarch64`):

```powershell
# 1. Install LLVM
winget install --id LLVM.LLVM -e

# 2. Download & install QEMU for Windows from https://www.qemu.org/download/
#    (or via winget if available: winget install --id SoftwareFreedomConservancy.QEMU -e)

# 3. Refresh PATH if needed in current PowerShell session:
$env:Path += ";C:\Program Files\LLVM\bin;C:\Program Files\qemu"
```

Record installed tool versions:
```powershell
New-Item -ItemType Directory -Force docs | Out-Null
clang --version | Out-File docs/tool-versions.txt
ld.lld --version | Out-File docs/tool-versions.txt -Append
qemu-system-aarch64 --version | Out-File docs/tool-versions.txt -Append
git --version | Out-File docs/tool-versions.txt -Append
```

---

## 2. Build & Verify ELF

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1

# On Windows LLVM 23.1.7 (which provides llvm-readobj instead of llvm-readelf):
llvm-readobj --elf-output-style=GNU -h -S -l .\build\ros.elf
llvm-nm -n .\build\ros.elf
llvm-objdump -d .\build\ros.elf
```

> **Note on Load Address (`0x40200000`):** QEMU `11.2.0` (`-machine virt`) reserves `0x40000000–0x40100000` for its generated DTB. [arch/arm64/linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld) links `R-OS` at `0x40200000` (above the 1 MiB DTB region) to prevent ROM overlap. See [docs/day02-boot-contract.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day02-boot-contract.md) for full Day 02 memory layout and boot handoff verification.

---

## 3. Boot in QEMU & Capture Serial Log

Foreground interactive check (press `Ctrl + C` after output appears):
```powershell
qemu-system-aarch64 `
    -machine virt `
    -cpu cortex-a57 `
    -smp 1 `
    -m 512M `
    -accel tcg `
    -display none `
    -monitor none `
    -serial stdio `
    -no-reboot `
    -device loader,file=build/ros.elf,cpu-num=0
```

Persistent serial capture (`logs/day06_serial.log` — memory map, bitmap allocator, live MMU, EL0 user address spaces A/B, cooperative thread lifecycle & context switching, GICv2 timer PPI #27, and `brk #0`):
```powershell
New-Item -ItemType Directory -Force logs | Out-Null
qemu-system-aarch64 `
    -machine virt,gic-version=2 `
    -cpu cortex-a57 `
    -smp 1 `
    -m 512M `
    -accel tcg `
    -display none `
    -monitor none `
    -serial file:logs/day06_serial.log `
    -no-reboot `
    -device loader,file=build/ros.elf,cpu-num=0
```
Wait ~4 seconds, stop QEMU (`Ctrl + C` or `Stop-Process -Name qemu-system-aarch64`), then read:
```powershell
Get-Content .\logs\day06_serial.log
```

See [docs/day01-06-audit.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day01-06-audit.md) for the consolidated Days 01–06 audit (artifact SHA-256, active `.exc_stack` verification, 10/10 cold-boot benchmarks in `logs/bench_day06/`, and 34/34 checklist status). Individual reports: [docs/day06-thread-scheduler-report.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day06-thread-scheduler-report.md), [docs/day05-address-space-report.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day05-address-space-report.md), [docs/day04-memory-report.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day04-memory-report.md), [docs/day03-exceptions-timer-report.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/day03-exceptions-timer-report.md).
