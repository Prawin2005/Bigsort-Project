# R OS Day 07 — Deterministic Preemptive CPU Scheduling Report

**Date:** 2026-12-28  
**Project:** R OS — Independent ARM64 Microkernel Operating System  
**Milestone:** Agentic OS E02 — Microkernel CPU, Memory and IPC (Day 07)  
**Spec Reference:** `day7.txt`  
**Status:** **PASSED (10 ms Preemptive Round-Robin, Idle Thread, Telemetry, Policy Gate & 5-Run Benchmark Verified)**

---

## 1. Existing Day 01–06 Modules Reused & Extended (Step 1 Map)

| Existing Component | Reuse / Day 07 Extension |
| :--- | :--- |
| [thread.h](../thread/thread.h) / [thread.c](../thread/thread.c) | Extended `thread_t` with `irq_frame` (272 B), `has_irq_frame`, `is_idle`, and `thread_meta_t` (`workload_type_t`, `base_priority`, runtime/wait/preemption counters, `wake_at_tick`); added `thread_create_workload()`, `thread_alloc_idle()`, `thread_sleep_ticks()`, `thread_check_timed_wakeups()` |
| [thread_queue.h](../thread/thread_queue.h) / [thread_queue.c](../thread/thread_queue.c) | Added `scheduler_remove()`, `scheduler_queue_empty()`, idle exclusion, and IRQ-safe `irq_save_disable()` / `irq_restore()` critical sections |
| [scheduler.h](../include/scheduler.h) / [scheduler.c](../kernel/scheduler.c) | Added dedicated idle thread, `scheduler_start_preemptive()`, `scheduler_irq_tick()`, `timer_rearm()` on run start & voluntary switch, and two-way cooperative ↔ IRQ frame switching |
| [context_switch.S](../arch/arm64/context_switch.S) | Preserved Day 06 `context_switch` (96 B) and added `coop_to_irq_switch` (272 B `eret` path with `scheduler_finish_switch` on `.exc_stack`) and `preempt_sentinel_spin` (checks `x19–x28`, `x9–x13`, `NZCV` with zero yields) |
| [timer.h](../include/timer.h) / [timer.c](../kernel/arch/arm64/timer.c) | Reused verified Day 03 Virtual Timer PPI `#27` (`CNTVCT_EL0` / `CNTV_TVAL_EL0` / `CNTV_CTL_EL0`); added `timer_set_quantum_ms(10)` (`625,000` ticks @ `62.5 MHz`), `timer_ticks_to_us()`, quiet mode |
| [interrupt.h](../include/interrupt.h) / [interrupt.c](../kernel/arch/arm64/interrupt.c) | Added `irq_save_disable()` / `irq_restore()`; re-arms timer and sends GIC EOI **before** `scheduler_irq_tick(tf)` so GIC never stalls; suppresses UART output inside preemptive IRQs |
| **New Day 07 Modules** | [scheduler_policy.h](../kernel/scheduler_policy.h), [scheduler_policy.c](../kernel/scheduler_policy.c), [scheduler_telemetry.h](../kernel/scheduler_telemetry.h), [scheduler_telemetry.c](../kernel/scheduler_telemetry.c), [day07_tests.h](../tests/day07_tests.h), [scheduler_test.c](../tests/scheduler_test.c), [preemption_test.c](../tests/preemption_test.c), [workload_test.c](../tests/workload_test.c) |

> **Timer Selection Note:** Day 07 reuses Day 03's hardware-verified ARM Generic **Virtual** Timer (`CNTVCT_EL0` / `CNTV_TVAL_EL0` / `CNTV_CTL_EL0`, PPI `#27`) rather than switching to the Non-Secure Physical Timer (`CNTP_*`, PPI `#30`), avoiding potential `EL2` hypervisor trapping differences across ARM64 boards while maintaining full compatibility with Day 03 regression checks.

---

## 2. Architecture & Frame Compatibility

- **Scheduling Policy Separation:** `scheduler_policy.c` owns FIFO Round-Robin selection (`scheduler_policy_pick_next()`) and a bounded hint validation gate (`scheduler_policy_validate_hint()`) that rejects `NULL`, unauthorized, real-time-protected, expired, out-of-range priority/quantum, invalid thread/state, and baseline-locked hints (`HINT_ERR_POLICY_FIXED`).
- **Two-Way Context Frame Safety:**
  - Cooperative frame: 96 bytes (`x19–x28`, `x29`, `x30`, `SP`).
  - Preemptive interrupt frame: 272 bytes (`x0–x30`, `ELR_EL1`, `SPSR_EL1`, `orig_sp`) stored per-thread inside `thread_t.irq_frame` so `.exc_stack` (`0x40258000–0x40268000`) is never overwritten by subsequent IRQs.
  - All 4 transitions verified cleanly: Coop → Coop (`context_switch`), Coop → IRQ-preempted (`coop_to_irq_switch`), IRQ-preempted → IRQ-preempted (`irq_el1h_entry`), IRQ-preempted → Coop (`unpack_coop_to_trap_frame` with `SPSR=0x3C5` so `scheduler_finish_switch()` stays atomic before `irq_restore()`).
- **Quantum Determinism Fix:** Calling `timer_rearm()` on `scheduler_start_preemptive()` and on voluntary switches eliminated inherited leftover countdowns from prior tests, tightening `T2` first-response latency from `140–8158 us` to **`10,272–11,616 us`** across all 5 runs (`4` preemptions on every run).

---

## 3. Correctness & Verification Results ([day07_scheduler_trace.log](../logs/day07_scheduler_trace.log))

- **Build:** 32 sources compiled with `-O2 -Wall -Wextra -Werror` (**0 warnings, 0 errors**).
- **Artifact:** `build/ros.elf` (`129,808` bytes, `0x40200000–0x4026C000`), **SHA-256:** `FC94DF75C97DF6BDBD0D56DCB5B5734006F7957E9D349E34F7EB53DF16A67C7A`.
- **Key Symbols (`llvm-nm -n build/ros.elf`):**
  - `scheduler_irq_tick`: `0x40200840`
  - `scheduler_policy_pick_next`: `0x40200f08`
  - `sched_telemetry_on_switch`: `0x40201100`
  - `coop_to_irq_switch`: `0x40202e60`
  - `preempt_sentinel_spin`: `0x40202efc`
  - `exception_vectors`: `0x40208800`
  - `__exc_stack_bottom` / `__exc_stack_top`: `0x40258000` / `0x40268000`
  - `__page_tables_start` / `__image_end`: `0x40268000` / `0x4026c000`

| Check | Observed Result | Status |
| :--- | :--- | :---: |
| Day 01–06 regressions | Memory `ALL PASS`, `EL0` isolation verified, Day 06 cooperative threads verified, active `.exc_stack` (`tf=0x40267EF0`) on `EL0 trap`/`IRQ`/`Sync`, Day 03 ticks `1–8` + `brk #0` (`ELR=0x40202804`) | **PASS** |
| Scheduler init, FIFO, remove, idle & hint gate | Unit tests verified `enqueue`/`dequeue`/`remove`/duplicate rejection, idle excluded from ready queue, all 7 invalid/locked hint codes | **PASS** |
| Timer quantum setup | `625000` ticks (`10 ms @ 62500000 Hz`); spin calibrated at `75380 iters/ms` | **PASS** |
| Dedicated idle thread & timed wake | `idle_ticks=2`, `free=130708` | **PASS** |
| Preemption & register preservation (no yield) | `preemptions=4`, `switches=7`, `reg_mismatches=0`, `free=130708` | **PASS** |
| 5-run concurrent workload benchmark | All 15/15 thread rows `PASS`, zero leaks (`free=130708`) | **PASS** |

---

## 4. Five-Run Baseline Benchmark Results ([day07_baseline_results.csv](../logs/day07_baseline_results.csv))

Measured with identical QEMU settings (`-machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512M -accel tcg`), 10 ms quantum, and three concurrent workloads:
- **T1 (`INTERACTIVE`):** `2 × 12 ms` calibrated bursts separated by a `10 ms` timed sleep (`thread_sleep_ticks`).
- **T2 (`CPU_BOUND`):** `~55 ms` pure CPU loop with **zero voluntary yields**.
- **T3 (`BACKGROUND`):** `~45 ms` batch computation with **zero voluntary yields**.

| Run | Successful? | T1 1st Resp (`us`) | T2 1st Resp (`us`) | T3 1st Resp (`us`) | T2 Preemptions | Total Switches | Avg Wait (`us`) | Max Wait (`us`) |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **1** | PASS | `229` | `10,816` | `21,262` | `4` | `12` | `62,681` | `66,746` |
| **2** | PASS | `87` | `11,616` | `22,957` | `4` | `14` | `68,790` | `79,684` |
| **3** | PASS | `98` | `10,272` | `21,381` | `4` | `14` | `64,455` | `74,451` |
| **4** | PASS | `82` | `10,498` | `20,729` | `4` | `12` | `55,560` | `68,973` |
| **5** | PASS | `75` | `11,071` | `21,714` | `4` | `12` | `58,046` | `69,424` |

*(Wait times reflect total cumulative READY queue wait time over each thread's full lifetime inside `day07_baseline_results.csv`; `T2` logged `4` timer preemptions in **5/5** runs.)*

### Sample Round-Robin Rotation (Run 5 Compact Trace)
- `t=106 us`: `SELECT tid=22` (`T1`)
- `t=11,102 us`: `BLOCK tid=22`, `SELECT tid=23` (`T2`)
- `t=21,777 us`: `WAKE tid=22`, `PREEMPT tid=23`, `SELECT tid=24` (`T3`)
- `t=32,835 us`: `PREEMPT tid=24`, `SELECT tid=22` (`T1`)
- `t=43,817 us`: `PREEMPT tid=22`, `SELECT tid=23` (`T2`)
- `t=57,206 us`: `PREEMPT tid=23`, `SELECT tid=24` (`T3`)
- `t=68,792 us`: `PREEMPT tid=24`, `SELECT tid=22` (`T1`) → `t=69,879 us`: `EXIT tid=22`

---

## 5. Section 12 Acceptance Checklist (13 / 13 PASSED)

- [x] Existing Day 01–Day 06 implementation remains functional.
- [x] Scheduler initialises successfully.
- [x] FIFO ready queue operates correctly.
- [x] Timer-based preemption works.
- [x] Context switching preserves execution state (`reg_mismatches=0`).
- [x] Thread block, wake and termination transitions work.
- [x] Idle thread runs when no normal thread is ready (`idle_ticks=2`).
- [x] Interactive, CPU-bound and background workloads execute.
- [x] CPU-bound workload is preempted without voluntary yield (`4` preemptions/run × 5 runs).
- [x] Scheduler telemetry is collected (outside IRQ critical path).
- [x] Five repeatable benchmark runs are recorded.
- [x] Serial traces (`day07_scheduler_trace.log`) and CSV (`day07_baseline_results.csv`) are saved.
- [x] Implementation notes and test evidence are committed.

---

## 6. Known Limitations & Next Milestones

- **Single-core kernel threads only:** `EL0` user-thread preemption (switching `TTBR0_EL1`, `SP_EL0`, and per-process trap frames) and SMP scheduling are planned for later milestones.
- **No dynamic adaptive policy yet:** `scheduler_policy_validate_hint()` intentionally returns `HINT_ERR_POLICY_FIXED`; automated workload classification is scheduled for Day 18 (E04).
- **QEMU TCG timing variance:** Software emulation adds ~0.3–3 ms host jitter around the 10 ms quantum; final real-time jitter must be measured on physical Raspberry Pi 5 hardware (E06).
- **Next task:** **Day 08 — Implement typed IPC endpoints (E02)**.
