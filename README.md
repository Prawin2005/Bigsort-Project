# R OS — Independent ARM64 Microkernel (Days 01–10 Verified)

**Project:** R OS — Security-First Independent Agentic Microkernel Operating System  
**Milestones Completed:** E01 (Boot, Exceptions, Timer, 10-Boot Benchmark & Failure Hardening) + E02 (Memory, EL0 Isolation, Threads, Preemptive Scheduling & Typed IPC)  
**Host OS:** Windows 10/11 (native PowerShell, LLVM/Clang 23.1.7, LLD 23.1.7, QEMU 11.2.0 — no WSL/Linux required)  
**Target:** `aarch64-none-elf` on QEMU `virt` (`gic-version=2`, `cortex-a57`, 1 CPU, 512 MiB RAM, PL011 UART0 `@ 0x09000000`)  
**Status:** **Days 01–10 Verified** (latest tag `day10-baseline`)

---

## 1. Completed Milestones (Days 01–06)

| Day | Milestone | Tag | Summary | Report & Serial Log |
| :---: | :--- | :--- | :--- | :--- |
| **01** | E01 — Boot Baseline | `day01-baseline` | Native Windows LLVM + QEMU setup, first ARM64 ELF boot, 10/10 cold boots (`685.6` / `775.6` / `1063.2 ms`) | [Day 01 Report](./docs/Day01_Checklist_and_Benchmark.md) · [Log](./logs/boot-01.serial.log) |
| **02** | E01 — Boot Contract | `day02-baseline` | Linker layout at `0x40200000`, 16-byte SP align, BSS clear, PL011 UART, `ros_boot_entry_main` → `ros_kernel_main` | [Day 02 Report](./docs/day02-boot-contract.md) · [Log](./logs/day02-boot.serial.log) |
| **03** | E01 — Exceptions & Timer | `day03-baseline` | `VBAR_EL1` vectors (2 KB aligned), GICv2 PPI `#27`, Generic Virtual Timer (`62.5 MHz`), controlled `brk #0` (`EC=0x3C`) | [Day 03 Report](./docs/day03-exceptions-timer-report.md) · [Log](./logs/day03_serial.log) |
| **04** | E02 — Memory Foundations | `day04-baseline` | Physical map (8 regions, DTB `0xD00DFEED`), bitmap allocator, live MMU (`SCTLR_EL1=0xC5183D`), alloc/free/exhaustion tests | [Day 04 Report](./docs/day04-memory-report.md) · [Log](./logs/day04_serial.log) |
| **05** | E02 — User Address Spaces | `day05-baseline` | Independent `EL0` spaces (`ASID=3, 4`), `TTBR0_EL1` switch, hardware-enforced cross-process/kernel/NX/RO denials | [Day 05 Report](./docs/day05-address-space-report.md) · [Log](./logs/day05_serial.log) |
| **06** | E02 — Threads & Scheduler | `day06-baseline` | TCB (`MAX_THREADS=16`), FIFO ready queue, 96-byte AAPCS64 `context_switch.S`, yield/block/wake/exit, deferred stack reap | [Day 06 Report](./docs/day06-thread-scheduler-report.md) · [Log](./logs/day06_serial.log) |
| **Audit** | E02 — Hardening & Full Audit | `day01-06-hardened` | Active `.exc_stack` (`EL0 trap`, `IRQ`, `Sync`), 10 edge-case hardening fixes, 10/10 integrated cold boots, SHA-256 | [Consolidated Audit](./docs/day01-06-audit.md) · [Versions](./docs/tool-versions.txt) |
| **07** | E02 — Deterministic CPU Scheduling | `day07-baseline` | 10 ms preemptive Round-Robin, idle thread, policy gate, telemetry ring, T1/T2/T3 5-run CSV benchmark | [Day 07 Report](./docs/day07-scheduler-report.md) · [Trace](./logs/day07_scheduler_trace.log) · [CSV](./logs/day07_baseline_results.csv) |
| **08** | E02 — Typed IPC Endpoints | `day08-baseline` | Versioned RPC, handles/rights, 16-slot queue, deadlines, cancel/close, `22/22` tests, `5×1,000` (`p50=30–32 us`) | [IPC Spec](./docs/ipc_interface.md) · [Day 08 Report](./docs/day08-ipc-report.md) · [Func CSV](./logs/day08_ipc_functional_tests.csv) · [Bench CSV](./logs/day08_ipc_benchmark.csv) |
| **09** | E01 — Repeatable Boot Benchmark | `day09-baseline` | Frozen `9971235` image (`10/10` cold boots, `min=3066.3`, `median=3293.9`, `worst=3490.4 ms`), SHA-256 unchanged | [Day 09 Report](./results/day09_boot_benchmark/benchmark_report.md) · [CSV](./results/day09_boot_benchmark/boot_runs.csv) · [Logs](./results/day09_boot_benchmark/logs/) |
| **10** | E01 — Boot & Failure Hardening | `day10-baseline` | Structured `FAULT_EVENT`, test-only `-FaultCase F01..F04`, `15/15` runs (`F-05` `NOT IMPLEMENTED`), clean normal ELF | [Day 10 Report](./docs/day10-failure-hardening-report.md) · [Logs](./logs/day10/) · [Hashes](./logs/day10/hashes.txt) |

---

## 2. Prerequisites (Windows Native Toolchain)

```powershell
# 1. Install LLVM (clang, ld.lld, llvm-readobj, llvm-nm, llvm-objdump)
winget install --id LLVM.LLVM -e

# 2. Install QEMU for Windows from https://www.qemu.org/download/
#    (or via winget: winget install --id SoftwareFreedomConservancy.QEMU -e)

# 3. Refresh PATH in current PowerShell session if needed:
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

## 3. Build & Inspect ELF

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1

# Windows LLVM 23.1.7 ships llvm-readobj (use --elf-output-style=GNU):
llvm-readobj --elf-output-style=GNU -h -S -l .\build\ros.elf
llvm-nm -n .\build\ros.elf
llvm-objdump -d .\build\ros.elf
```

- **Verified build:** 40 source files compiled with `-O2 -Wall -Wextra -Werror` (**0 warnings, 0 errors**).
- **Load address note:** QEMU `11.2.0` (`-machine virt`) reserves `0x40000000–0x40100000` for its generated DTB, so [arch/arm64/linker.ld](./arch/arm64/linker.ld) links `R-OS` at **`0x40200000`** (`0x40200000–0x40277000`).
- **Verified normal `build/ros.elf` (`day10-baseline`):** `160,368` bytes | SHA-256: `F0AF89FBCE7F9DDDC1E2DC272258925BE8A9561200814C21C26B009BEE884114` (`-FaultCase NONE`, zero test hooks compiled in).

---

## 4. Run in QEMU & Capture Serial Log

**One boot on `main` runs ALL Days 01–06 subsystems together** (boot → exceptions → MMU/memory tests → `EL0` isolation → cooperative threads → GICv2 timer ticks → `brk #0` → active `.exc_stack` checks).

**Interactive terminal output** (press `Ctrl + C` to stop):
```powershell
& "C:\Program Files\qemu\qemu-system-aarch64.exe" `
    -machine virt,gic-version=2 `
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

**QEMU GUI window:** Replace `-display none -serial stdio` with `-serial vc`, then select **View → serial0**.

**Persistent serial log capture** (`logs/day06_serial.log`):
```powershell
New-Item -ItemType Directory -Force logs | Out-Null
& "C:\Program Files\qemu\qemu-system-aarch64.exe" `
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
Wait ~8 seconds, stop QEMU (`Ctrl + C` or `Stop-Process -Name qemu-system-aarch64`), then inspect:
```powershell
Get-Content .\logs\day06_serial.log
```

### Per-Day Standalone Commands (Reproduce Any Individual Day)

Each day is tagged so your team can check out and run any single day independently, then return to `git checkout main`:

| Day | Checkout Tag | Build Command | QEMU Run Command | Saved Log |
| :---: | :--- | :--- | :--- | :--- |
| **Day 01** | `git checkout day01-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [boot-01.serial.log](./logs/boot-01.serial.log) |
| **Day 02** | `git checkout day02-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day02-boot.serial.log](./logs/day02-boot.serial.log) |
| **Day 03** | `git checkout day03-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day03_serial.log](./logs/day03_serial.log) |
| **Day 04** | `git checkout day04-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day04_serial.log](./logs/day04_serial.log) |
| **Day 05** | `git checkout day05-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day05_serial.log](./logs/day05_serial.log) |
| **Day 06** | `git checkout day06-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day06_serial.log](./logs/day06_serial.log) |
| **Day 07** | `git checkout day07-baseline` | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day07_scheduler_trace.log](./logs/day07_scheduler_trace.log) |
| **Day 08 / Final** | `git checkout main` (`day08-baseline`) | `powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` | `& "C:\Program Files\qemu\qemu-system-aarch64.exe" -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none -serial stdio -no-reboot -device loader,file=build/ros.elf,cpu-num=0` | [day08_ipc_serial.log](./logs/day08_ipc_serial.log) |

> **Archive Note:** An earlier WSL2/GCC E01 prototype lab (`E01_ARM64_Lab`) is preserved untouched under Git tag `archive-e01-wsl2-lab` (original tag `e01-baseline`). All active `R-OS` development lives on `main`.

---

## 5. Repository Structure

```text
R-OS/
├── arch/arm64/          # linker.ld, context_switch.S, thread_entry.S
├── boot/                # entry.S (DAIF mask, 16B SP align, BSS clear)
├── drivers/uart/        # PL011 UART0 driver (0x09000000)
├── include/             # exception, gic, interrupt, memory_types, scheduler, timer, user_mode
├── kernel/
│   ├── core/            # boot.c (early handoff), main.c (kernel init & suites)
│   ├── arch/arm64/      # vectors.S (active .exc_stack), exception.c, gic.c, timer.c, interrupt.c, user_mode.S
│   └── scheduler.c      # FIFO round-robin scheduler & deferred reap hook
├── memory/              # memory_map, page_allocator, paging, page_table, address_space, virtual_memory, memory_test
├── thread/              # thread, thread_context, thread_queue
├── tests/               # Day 05 EL0 isolation & Day 06 thread lifecycle suites
├── scripts/build.ps1    # Native Windows Clang/LLD build script (27 sources)
├── docs/                # Milestone reports, tool-versions.txt, consolidated audit
└── logs/                # Raw serial captures & 10-boot benchmarks (bench/, bench_day06/)
```

---

## 6. Verified Runtime Summary (`day01-06-hardened`)

- **Memory & MMU:** `131,072` total pages | `359` reserved | `130,713` free; `SCTLR_EL1=0xC5183D` (`M=1, C=1, I=1`); zero leaks after all tests.
- **Active `.exc_stack` (`0x40253000–0x40263000`):** Verified at `tf=0x40262EF0` on `EL0 trap`, `IRQ`, and `EL1 Sync` (`brk #0`).
- **EL0 Isolation:** Process A (`ASID=3`) & B (`ASID=4`) verified normal R/W + denied `A→B`, `B→A`, kernel write, `UXN` execute, and `RO` code write (`EC=0x24` / `0x20`).
- **Cooperative Threads:** `Execution trace: ABCABABBAB (switches=10)`, `x19–x28` sentinel preservation, invalid transition rejections, deferred stack reclamation (`free=130713`).
- **Cold-Boot Benchmarks:** Day 01 baseline `10/10` (`685.6 / 775.6 / 1063.2 ms`); integrated Days 01–06 image `10/10` (`2475.6 / 2512.0 / 2648.6 ms`, includes 2 × 1 s virtual timer waits).

---

## 7. Next Milestones (Roadmap)

- **E03 — IPC:** Capability-checked endpoints, synchronous/asynchronous message passing, shared memory.
- **Preemptive Scheduling & User Threads:** Timer-driven preemption, full `EL0` per-thread trap frames, priorities.
- **Hardening & Drivers:** `TTBR1_EL1` higher-half kernel, `L3` kernel W^X split, FDT `/memory` parsing, ASID recycling, `process/` manager, SMP, device drivers.
- **Intelligence Layer:** Telemetry, workload classification, policy-bounded resource management, constrained user-space AI/agent services.
