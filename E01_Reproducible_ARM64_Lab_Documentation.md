# R OS Day 01 (E01): Reproducible ARM64 Lab & QEMU Baseline

**Benchmark:** Agentic OS E01 — Custom boot and QEMU baseline  
**Project:** Agentic OS (R OS — Phase 1, Layer 5 Microkernel Baseline)  
**Assignee:** Prawin Lakhman K  
**Due Date:** 2026-12-21  
**Status:** **DONE / VERIFIED (2026-12-20)**  
**Target Reference:** [new.txt](file:///c:/Users/sukun/Desktop/Documentation/new.txt)

---

## 1. Objective & "Done When" Criteria

Per [new.txt](file:///c:/Users/sukun/Desktop/Documentation/new.txt), **E01** requires:
1. **Pin** the AArch64 cross-compiler, QEMU machine/version, exact clean-build command, and repository revision.
2. **Document** the exact clean-build, QEMU launch, and serial-capture procedure so a colleague can reproduce it identically.
3. **Save** one serial log (`logs/serial.log`) + pinned versions (`logs/versions.txt`) — **or record the earliest blocker**.

---

## 2. Pinned Baseline Specification

To guarantee identical builds across Windows, Linux, and macOS developer machines without host drift, the E01 baseline pins an **Ubuntu 24.04 LTS** container environment ([Dockerfile](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/Dockerfile)) or matching **WSL2 Ubuntu 24.04** native packages:

| Parameter | Pinned Choice | Notes |
| :--- | :--- | :--- |
| **Execution Environment** | `ubuntu:24.04` (Docker) or WSL2 `Ubuntu-24.04` | Eliminates Windows host toolchain discrepancies |
| **Target Architecture** | `AArch64` (`ARM64`, little-endian, bare-metal) | Matches Raspberry Pi 5 `Cortex-A76` 64-bit ISA |
| **Cross-Compiler** | `gcc-aarch64-linux-gnu` + `binutils-aarch64-linux-gnu` | Flags: `-ffreestanding -nostdlib -fno-pie -fno-pic -mcpu=cortex-a72 -mgeneral-regs-only` (linked `-no-pie -static`) |
| **Build System** | `cmake` (>= 3.22) + `ninja-build` (fallback: `make`) | Defined in [CMakeLists.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/CMakeLists.txt) and [Makefile](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/Makefile) |
| **QEMU Emulator** | `qemu-system-aarch64` (package: `qemu-system-arm`) | Exact version recorded automatically in `logs/versions.txt` |
| **QEMU Machine** | `-machine virt,gic-version=3 -cpu cortex-a72 -smp 4 -m 2048` | Generic ARMv8-A `virt` board with GICv3 & PL011 UART0 (`0x09000000`) |
| **Kernel Load Address** | `0x40200000` (defined in [src/link.ld](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/src/link.ld)) | QEMU `virt` RAM starts at `0x40000000` (DTB at `0x40000000`) |
| **Serial Console** | PL011 UART0 @ `0x09000000` | Captured via `-nographic -monitor none -serial file:logs/serial.log` |
| **Clean Exit Mechanism** | PSCI `SYSTEM_OFF` (`0x84000008` via `hvc #0`) | Ensures automated serial capture exits cleanly without hanging |
| **Repository Revision** | Git commit SHA (`git rev-parse HEAD`) | Recorded in `logs/versions.txt` once repo is initialized & committed |

> **Important QEMU `virt` vs. Raspberry Pi 5 Note:** On QEMU `virt`, physical DRAM begins at `0x40000000` (not `0x00000000` / `0x80000` as on physical Raspberry Pi hardware). Therefore [src/link.ld](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/src/link.ld) places `.text` at `0x40200000`, safely above QEMU's DTB at `0x40000000`.

---

## 3. Repository Structure

```text
E01_ARM64_Lab/
├── CMakeLists.txt                              # Primary clean-build configuration (CMake + Ninja)
├── Dockerfile                                  # Reproducible Ubuntu 24.04 ARM64 + QEMU environment
├── Makefile                                    # Equivalent Make-based fallback build
├── README.md                                   # Quick-start commands
├── E01_Reproducible_ARM64_Lab_Documentation.md # This E01 benchmark & procedure doc
├── logs/
│   └── blocker_report.txt                      # Recorded workstation blocker (2026-12-20)
├── scripts/
│   ├── build_and_capture.sh                    # Pinned version capture + clean build + QEMU serial log
│   └── run_docker_e01.ps1                      # Windows PowerShell wrapper using Docker
└── src/
    ├── boot.S                                  # AArch64 _start, core parking, BSS clear, PSCI SYSTEM_OFF
    ├── link.ld                                 # QEMU virt linker script (0x40200000)
    └── main.c                                  # PL011 UART0 boot banner, CurrentEL & MPIDR printout
```

---

## 4. Exact Clean-Build, Launch & Serial-Capture Procedure

### Option A — Reproducible Docker Workflow (Recommended for Colleagues)

1. **Pin Repository Revision (First-Time Setup):**
   ```powershell
   cd c:\Users\sukun\Desktop\Documentation\E01_ARM64_Lab
   git init
   git add .
   git commit -m "E01: initial reproducible ARM64 QEMU baseline"
   git tag e01-baseline
   ```
2. **Start Docker Desktop** (ensure the Linux Engine daemon is running).
3. **Run the single reproducible script:**
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\scripts\run_docker_e01.ps1
   ```
   Or manually:
   ```powershell
   docker build -t ros-e01-arm64:ubuntu24.04 .
   docker run --rm -v "${PWD}:/workspace" ros-e01-arm64:ubuntu24.04 bash -c "sed -i 's/\r$//' scripts/build_and_capture.sh && chmod +x scripts/build_and_capture.sh && ./scripts/build_and_capture.sh"
   ```

### Option B — Native Linux / WSL2 (`Ubuntu-24.04`) Workflow

1. **Install pinned toolchain packages:**
   ```bash
   sudo apt-get update && sudo apt-get install -y --no-install-recommends \
     gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu qemu-system-arm \
     cmake ninja-build make gdb-multiarch git
   ```
2. **Clean build (exact command):**
   ```bash
   rm -rf build
   cmake -B build -G Ninja
   cmake --build build
   ```
3. **Launch QEMU & capture serial log (exact command):**
   ```bash
   mkdir -p logs
   timeout 15s qemu-system-aarch64 \
     -machine virt,gic-version=3 \
     -cpu cortex-a72 \
     -smp 4 \
     -m 2048 \
     -net none \
     -nographic \
     -monitor none \
     -serial file:logs/serial.log \
     -kernel build/ros_e01.elf
   cat logs/serial.log
   ```
   *(Or run `./scripts/build_and_capture.sh` to generate both `logs/versions.txt` and `logs/serial.log` automatically.)*

### Expected Serial Output (`logs/serial.log`)
```text
==================================================
R OS [E01 Baseline] — ARM64 QEMU virt Boot OK
Project   : Agentic OS (R OS Phase 1 / Layer 5)
UART0     : PL011 @ 0x09000000
CurrentEL : 0x0000000000000001
MPIDR_EL1 : 0x0000000080000000
Status    : Serial capture verified; issuing PSCI SYSTEM_OFF.
==================================================
```

---

## 5. Verified Run Output & Blocker Resolution Log (2026-12-20)

### 5.1 Initial Workstation Blocker (Resolved)
At start of Day 01 (saved in [logs/blocker_report.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/blocker_report.txt)), execution was blocked on Windows host because Docker Desktop Linux Engine was stopped, no WSL Linux distribution was installed, and no host AArch64 cross-compiler/QEMU binaries were present.

**Resolution Applied:**
1. Updated WSL (`3.0.5`) and provisioned **WSL2 `Ubuntu-24.04`**.
2. Installed `gcc-aarch64-linux-gnu`, `binutils-aarch64-linux-gnu`, `qemu-system-arm`, `cmake`, `ninja-build`, `make`, `gdb-multiarch`, and `git`.
3. Resolved three real bare-metal bringup issues uncovered during verification:
   * **PIE dynamic relocations:** Added `-fno-pie -fno-pic` and `-no-pie -static` so Ubuntu 24.04's `aarch64-linux-gnu-gcc` produces a static bare-metal ELF without `.rela.text._start`.
   * **Missing `efi-virtio.rom` under `--no-install-recommends`:** Added `-net none` to QEMU `virt` launch flags (and `ipxe-qemu` to [Dockerfile](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/Dockerfile)).
   * **Deterministic serial capture:** Switched from `-chardev stdio,logfile=...` to `-nographic -monitor none -serial file:logs/serial.log`.

### 5.2 Verified Toolchain & Revision Manifest ([logs/versions.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/versions.txt))
```text
=== R OS E01 Environment & Toolchain Manifest ===
Timestamp (UTC) : 2026-12-20T08:39:56Z
Host OS         : Linux DESKTOP-OG0G56C 6.18.58.1-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC Tue Oct 27 00:24:11 UTC 2026 x86_64 x86_64 x86_64 GNU/Linux
Git Revision    : a03346340216b4766c352594cd4102f4b89b56d6
Git Branch      : master

aarch64-linux-gnu-gcc : 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2)
aarch64-linux-gnu-ld  : GNU ld (GNU Binutils for Ubuntu) 2.42
qemu-system-aarch64   : 8.2.2 (Debian 1:8.2.2+ds-0ubuntu1.20)
cmake                 : 3.28.3
ninja                 : 1.11.1
gdb-multiarch         : 15.1 (Ubuntu 15.1-1ubuntu1~24.04.1)
```

### 5.3 Verified Serial Log Capture ([logs/serial.log](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/serial.log))
```text
==================================================
R OS [E01 Baseline] — ARM64 QEMU virt Boot OK
Project   : Agentic OS (R OS Phase 1 / Layer 5)
UART0     : PL011 @ 0x09000000
CurrentEL : 0x0000000000000001
MPIDR_EL1 : 0x0000000080000000
Status    : Serial capture verified; issuing PSCI SYSTEM_OFF.
==================================================
```

> **Done-When Verification:** Clean build (`build/ros_e01.elf`, `79K`, entry `0x40201000`; `build/ros_e01.bin`, `8.4K`), version manifest, Git commit SHA, and QEMU `virt` serial capture all completed with exit code `0`.
