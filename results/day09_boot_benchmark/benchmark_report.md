# R OS Day 09 — Repeatable Custom Boot Benchmark Report

**Date:** 2026-12-31  
**Project:** R OS — Independent ARM64 Microkernel Operating System  
**Experiment:** Agentic OS E01 — Custom Boot and QEMU Baseline (Authoritative 10-Run Dataset)  
**Spec Reference:** `day9.txt`  
**Status:** **PASSED — 10 / 10 (100%) Independent Cold Boots Verified, Image SHA-256 Unchanged**

---

## 1. Final Report Summary (Section 7 Template)

| Field | Actual Value |
| :--- | :--- |
| **Source revision** | `99712350bea6ad82e842020207035131934f8af3` (branch `main`, tag `day08-baseline`) |
| **Image path & size** | `build/ros.elf` (`160,224` bytes, `ELF64`, little-endian, `AArch64`, entry `0x40200000`) |
| **Image SHA-256** | `DF86343FFBF306302EC8532BD83D0C8C96DDF283EC67DFF023F8BDCF70569838` (matched before Run 01 and after Run 10 — [image_sha256.txt](./metadata/image_sha256.txt)) |
| **Toolchain** | `clang 23.1.7`, `LLD 23.1.7`, `git 2.49.0.windows.1` ([build_info.txt](./metadata/build_info.txt)) |
| **QEMU version/config** | `QEMU emulator version 11.2.0 (v11.2.0-12142-g6a538989ad)` — `-machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg -display none -monitor none` |
| **Launch command** | Verbatim command in [qemu_config.txt](./metadata/qemu_config.txt) |
| **Completion marker** | `[R-OS][KERNEL] Microkernel memory, isolation, thread, scheduler, IPC, exception, and timer subsystems ready` |
| **Timeout** | `20,000 ms` (`20 s`) |
| **Timing method** | Host monotonic `System.Diagnostics.Stopwatch` from fresh QEMU process launch until marker observed (`25 ms` poll interval; includes `<= 25 ms` serial-detection overhead) |
| **Cold boots attempted** | `10` (independent fresh QEMU processes; prior process exit confirmed before each launch) |
| **Successful boots** | **`10 / 10` (`100%`)** |
| **Failed boots** | `0` |
| **Invalid measurements** | `0` |
| **Minimum successful time** | `3,066.3 ms` |
| **Median successful time** | **`3,293.9 ms`** (exact midpoint `(3292.9 + 3294.8) / 2 = 3293.85 ms`) |
| **Worst successful time** | **`3,490.4 ms`** |
| **First failure checkpoint(s)** | None (`0` failures across all `10` trials) |
| **Log directory** | [logs/](./logs/) (`boot_01.log` .. `boot_10.log`) |
| **Raw CSV** | [boot_runs.csv](./boot_runs.csv) |
| **Known limitations** | Measures emulated QEMU TCG boot-to-full-subsystem-readiness (includes `2 × 1 s` virtual timer waits + E02 self-tests + Day 07/08 benchmarks), not bare-metal Raspberry Pi 5 hardware boot time; PowerShell 5.1 leaves `.ExitCode` empty when `Start-Process` is terminated via `Stop-Process -Force` after verified `wfi` heartbeat. |

---

## 2. Ten-Run Cold-Boot Table (Section 4 Step 7)

| Run | Status | Elapsed (`ms`) | Last Checkpoint | First Failure / Notes | Log |
| :---: | :---: | :---: | :--- | :--- | :--- |
| **01** | `SUCCESS` | `3,250.4` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_01.log](./logs/boot_01.log) |
| **02** | `SUCCESS` | `3,066.3` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_02.log](./logs/boot_02.log) |
| **03** | `SUCCESS` | `3,294.8` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_03.log](./logs/boot_03.log) |
| **04** | `SUCCESS` | `3,326.9` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_04.log](./logs/boot_04.log) |
| **05** | `SUCCESS` | `3,109.5` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_05.log](./logs/boot_05.log) |
| **06** | `SUCCESS` | `3,292.9` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_06.log](./logs/boot_06.log) |
| **07** | `SUCCESS` | `3,490.4` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_07.log](./logs/boot_07.log) |
| **08** | `SUCCESS` | `3,320.4` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_08.log](./logs/boot_08.log) |
| **09** | `SUCCESS` | `3,186.1` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_09.log](./logs/boot_09.log) |
| **10** | `SUCCESS` | `3,383.4` | `KERNEL_READY` | None — `stderr` empty; stopped cleanly in `wfi` | [boot_10.log](./logs/boot_10.log) |

**Sorted Successful Times (`ms`):** `3066.3, 3109.5, 3186.1, 3250.4, 3292.9, 3294.8, 3320.4, 3326.9, 3383.4, 3490.4` (total spread: `424.1 ms`).

*(For historical context only — **not mixed into this dataset**: the earlier Day 01 minimal boot-only image measured `10/10`, `min=685.6 ms`, `median=775.6 ms`, `max=1063.2 ms` in `logs/bench/`.)*

---

## 3. Consistency & Integrity Analysis (Step 9)

- **Ordered checkpoints:** Verified **all 15 ordered checkpoints** (`Entry reached` → `Stack initialized` → `BSS initialized` → `Serial console initialized` → `Handoff to kernel startup` → `Exception vectors installed` → `MMU enabled` → `User memory isolation verified` → `Thread lifecycle tests verified` → `Deterministic CPU scheduler verified` → `Typed IPC endpoints verified` → `Timer tick: 1` → `Timer tick: 2` → `Classification: Breakpoint` → `subsystems ready`) present **in strict order in 10 / 10 logs**.
- **Error / failure scan:** Regex `ERROR|FAIL` across all 10 logs returned **10 total matches** — all 10 are solely the Day 08 CSV column header `fail_count`. Zero actual runtime errors or failures occurred.
- **Image integrity:** SHA-256 `DF86343FFBF306302EC8532BD83D0C8C96DDF283EC67DFF023F8BDCF70569838` matched identically before Run 01 (`2026-12-31T07:01:35Z`) and after Run 10 (`2026-12-31T07:02:13Z`), and matched the Day 08 commit artifact hash bit-for-bit.
- **Log completeness:** `340–347` lines (`14,739–15,115` bytes) per log; small line-count variance arises only from variable Day 07 idle/trace lines under QEMU TCG scheduling jitter.

---

## 4. Section 6 Acceptance Criteria (14 / 14 PASSED)

- [x] One image revision selected and frozen for all ten runs (`9971235`)
- [x] Image SHA-256 recorded (verified pre-Run-01 and post-Run-10)
- [x] One QEMU configuration and exact launch command recorded ([qemu_config.txt](./metadata/qemu_config.txt))
- [x] Completion marker and timeout (`20,000 ms`) defined before measurement
- [x] Ten independent cold boots attempted using fresh QEMU processes
- [x] Ten run-specific serial logs preserved (`logs/boot_01.log` .. `boot_10.log`)
- [x] Each run classified `SUCCESS`, `FAILURE`, or `INVALID`
- [x] Ten-run table includes status, timing, and checkpoint evidence
- [x] Success count (`10/10`) and rate (`100%`) calculated
- [x] Median successful boot time calculated (`3,293.9 ms` / exact midpoint `3,293.85 ms`)
- [x] Worst successful boot time calculated (`3,490.4 ms`)
- [x] First failing step documented (`NONE` across all 10 runs)
- [x] No configuration/image changes mixed into dataset
- [x] Final report includes raw evidence references and limitations

---

## 5. Next Milestone

- **Day 10 (E01):** Harden kernel boot and failure handling using this baseline.
