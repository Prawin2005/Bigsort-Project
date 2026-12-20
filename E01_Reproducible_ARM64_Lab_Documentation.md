# R OS Day 01 (E01): Reproducible ARM64 Lab & QEMU Baseline

**Benchmark:** Agentic OS E01 — Custom boot and QEMU baseline  
**Project:** Agentic OS (R OS — Phase 1, Layer 5 Microkernel Baseline)  
**Assignee:** Prawin Lakhman K  
**Due Date:** 2026-12-21  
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
| **Serial Console** | PL011 UART0 @ `0x09000000` | Captured via `-chardev stdio,id=char0,logfile=logs/serial.log,signal=off -serial chardev:char0` |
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
     -display none \
     -monitor none \
     -chardev stdio,id=char0,logfile=logs/serial.log,signal=off \
     -serial chardev:char0 \
     -kernel build/ros_e01.elf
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

## 5. Observed Environment Check & Earliest Blocker (2026-12-20)

During verification on the local Windows workstation (`c:\Users\sukun\Desktop\Documentation`), live environment probes revealed the following **blocking conditions** preventing local execution of the build and QEMU serial capture:

| Component Checked | Observed State | Status |
| :--- | :--- | :--- |
| `git` | `git version 2.49.0.windows.1` (`C:\Program Files\Git\cmd\git.exe`) | Installed |
| `c:\Users\sukun\Desktop\Documentation` Git repo | `fatal: not a git repository (or any of the parent directories): .git` | **Blocker (Repo revision not pinned)** |
| `aarch64-linux-gnu-gcc` / `aarch64-none-elf-gcc` / `clang` / `lld` / `rustc` / `cargo` | `MISSING` on host `PATH` and standard paths | **Blocker (No host AArch64 compiler)** |
| `cmake` / `ninja` / `make` / `gdb-multiarch` | `MISSING` on host `PATH` | **Blocker (No host build tools)** |
| `qemu-system-aarch64` | `MISSING` on host `PATH` (`C:\Program Files\qemu` absent) | **Blocker (No host QEMU)** |
| `wsl -l -v` | Only `docker-desktop` (`Stopped`, WSL 2); no Linux/Ubuntu distro installed | **Blocker (No WSL Linux distro)** |
| `docker` (`Docker version 29.5.2, build 79eb04c`) | Daemon not running (`failed to connect to the docker API at npipe:////./pipe/dockerDesktopLinuxEngine`) | **Earliest Actionable Blocker** |

### Earliest Blocker Summary
Execution is blocked at **container/WSL runtime startup**: Docker Desktop's Linux Engine daemon is stopped (`docker-desktop` state: `Stopped`), no Ubuntu WSL distribution is installed, and no native Windows AArch64 compiler or QEMU binary is installed. Full details are saved in [logs/blocker_report.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/blocker_report.txt).

### How to Unblock in 2 Minutes
1. **Launch Docker Desktop** on Windows and wait until the engine reports running (green icon).
2. Run:
   ```powershell
   cd c:\Users\sukun\Desktop\Documentation\E01_ARM64_Lab
   git init
   git add .
   git commit -m "E01: reproducible ARM64 QEMU baseline"
   powershell -ExecutionPolicy Bypass -File .\scripts\run_docker_e01.ps1
   ```
3. Attach the generated `logs/versions.txt`, `logs/serial.log`, and `git rev-parse HEAD` output to the E01 benchmark ticket, then change ticket status from **Blocked** to **Done**.
