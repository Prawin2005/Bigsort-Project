# R OS Day 08 — Typed IPC Endpoints Report

**Date:** 2026-12-29  
**Project:** R OS — Independent ARM64 Microkernel Operating System  
**Milestone:** Agentic OS E02 — Microkernel CPU, Memory and IPC (Day 08)  
**Spec Reference:** `day8.txt`  
**Interface Contract:** [ipc_interface.md](./ipc_interface.md)  
**Status:** **PASSED (20/20 Functional + Isolation + 3-Thread Concurrency + 5×1,000 & 5×100 Benchmarks)**

---

## 1. Day 01–07 Dependency Reuse Map (Step 1)

| Earlier Subsystem | Exact Reused Interface | Day 08 Usage |
| :--- | :--- | :--- |
| Day 03 Timer | `timer_read_counter()`, `timer_frequency()`, `timer_ticks_to_us()` | Absolute monotonic deadlines & round-trip timing |
| Day 04 Allocator | `page_alloc()`, `page_free()`, `page_free_count()` | 2 non-contiguous 4 KB pages per endpoint queue (zero leak verified) |
| Day 05 Address Spaces | `address_space_t`, `pt_translate()`, `USER_CODE_VA`, `USER_DATA_VA` | Full per-page `EL0` caller-buffer validation |
| Day 06 Threads | `thread_t`, `thread_wake_checked()`, `thread_exit()` (`ipc_cleanup_thread`) | Blocking, wake-up, and safe exit cleanup |
| Day 07 Scheduler | `scheduler_irq_tick()`, `scheduler_schedule()`, `irq_save_disable()`/`irq_restore()` | `ipc_check_timeouts(now)` hook + `scheduler_set_rearm_on_voluntary(0)` so 10 ms ticks stay periodic under tight IPC ping-pong |

---

## 2. Functional, Isolation & Concurrency Test Matrix ([day08_ipc_functional_tests.csv](../logs/day08_ipc_functional_tests.csv))

| Test ID | Test Case | Result |
| :--- | :--- | :---: |
| `IPC-01` | Create endpoint (`CREATED` → `ACTIVE`) | **PASS** |
| `IPC-02` | Valid client sends request (`10, 20`) | **PASS** |
| `IPC-03` | Server receives request | **PASS** |
| `IPC-04` | Server replies (`result=30`, `status=0`) | **PASS** |
| `IPC-05` | Request ID validation (`request_id=1001`) | **PASS** |
| `IPC-06` | Payload at 256-byte limit (plus tiny destination buffer rejection) | **PASS** |
| `IPC-07` | Payload exceeds limit (`MESSAGE_TOO_LARGE`) | **PASS** |
| `IPC-08` | Unsupported version (`UNSUPPORTED_VERSION`) | **PASS** |
| `IPC-09` | Unknown message type (`INVALID_MESSAGE`) | **PASS** |
| `IPC-10` | Unauthorized sender (`PERMISSION_DENIED`) | **PASS** |
| `IPC-11` | Unauthorized receiver (`PERMISSION_DENIED`) | **PASS** |
| `IPC-12` | Queue full at 16 messages (`QUEUE_FULL`) | **PASS** |
| `IPC-13` | Queue empty non-blocking (`WOULD_BLOCK`) | **PASS** |
| `IPC-14` | Request exceeds 20 ms deadline (`TIMEOUT`) | **PASS** |
| `IPC-15` | Cancel pending request (cross-thread denied + owner `CANCELLED`) | **PASS** |
| `IPC-16` | Endpoint closes during wait (`ENDPOINT_CLOSED` + full reclaim) | **PASS** |
| `IPC-17` | Wrong response request ID rejected (`INVALID_MESSAGE`) | **PASS** |
| `IPC-18` | Repeated transactions (40 concurrent + 5,500 benchmark RPCs) | **PASS** |
| `IPC-19` | Client/server block and wake | **PASS** |
| `IPC-20` | Message arrival races timeout (both orderings, single winner) | **PASS** |
| `IPC-ISO` | `EL0` buffer, page-boundary, non-canonical, RO-write & cross-process validation | **PASS** |
| `IPC-CONC` | 3-thread concurrency (`Client A`, `Client B`, `Server`, 40 correlated txns) | **PASS** |

---

## 3. Round-Trip Benchmark Results ([day08_ipc_benchmark.csv](../logs/day08_ipc_benchmark.csv))

Measured with `CNTVCT_EL0` on QEMU `virt,gic-version=2` (`cortex-a57`, 1 CPU, 512 MiB, TCG).

### 8-byte `ADD` Request/Reply (`5 runs × 1,000 transactions = 5,000 total`)

| Run | Min (`us`) | p50 (`us`) | p95 (`us`) | Max (`us`) | OK / Fail | Switches |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **1** | `22` | `32` | `58` | `303` | `1000 / 0` | `2003` |
| **2** | `22` | `32` | `50` | `303` | `1000 / 0` | `2003` |
| **3** | `22` | `30` | `54` | `589` | `1000 / 0` | `2003` |
| **4** | `22` | `30` | `42` | `336` | `1000 / 0` | `2003` |
| **5** | `18` | `32` | `47` | `279` | `1000 / 0` | `2003` |

### 256-byte Max-Payload `ECHO` Request/Reply (`5 runs × 100 transactions = 500 total`)

| Run | Min (`us`) | p50 (`us`) | p95 (`us`) | Max (`us`) | OK / Fail | Switches |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **1** | `28` | `41` | `56` | `488` | `100 / 0` | `203` |
| **2** | `36` | `41` | `101` | `259` | `100 / 0` | `203` |
| **3** | `23` | `37` | `46` | `93` | `100 / 0` | `203` |
| **4** | `28` | `38` | `58` | `95` | `100 / 0` | `203` |
| **5** | `28` | `41` | `120` | `259` | `100 / 0` | `203` |

*(Raw transaction samples are preserved in [day08_ipc_benchmark.csv](../logs/day08_ipc_benchmark.csv). `max_queue_depth=16` reflects the global high-water mark retained from `IPC-12` queue-full saturation; timeout/idle-receiver tests ran separately from latency samples.)*

---

## 4. Build, Symbols & Regressions ([day08_ipc_serial.log](../logs/day08_ipc_serial.log))

- **Build:** 39 sources compiled with `-O2 -Wall -Wextra -Werror` (**0 warnings, 0 errors**, empty QEMU `stderr`).
- **Artifact:** `build/ros.elf` (`160,224` bytes, `0x40200000–0x40277000`), **SHA-256:** `DF86343FFBF306302EC8532BD83D0C8C96DDF283EC67DFF023F8BDCF70569838`.
- **Key Symbols (`llvm-nm -n build/ros.elf`):**
  - `ipc_validate_user_buffer`: `0x402022a0`
  - `ipc_check_timeouts`: `0x402028d0`
  - `ros_ipc_endpoint_create`: `0x40202f40`
  - `ros_ipc_send`: `0x402036c0`
  - `ros_ipc_receive`: `0x402039e0`
  - `ros_ipc_call`: `0x40203d50`
  - `ros_ipc_receive_request`: `0x40204410`
  - `ros_ipc_reply`: `0x402044d0`
  - `exception_vectors`: `0x4020d800`
  - `__exc_stack_bottom` / `__exc_stack_top`: `0x40263000` / `0x40273000`
  - `__page_tables_start` / `__image_end`: `0x40273000` / `0x40277000`
- **All Day 01–07 Regressions Passed:** `free=130697` (zero leaks across Days 04–08), active `.exc_stack` (`tf=0x40272EF0`) on `EL0 trap`/`IRQ`/`Sync`, Day 07 scheduler verified, Day 03 ticks `1–13` + `brk #0` (`ELR_EL1=0x402059E4`).

---

## 5. Issues Caught & Fixed During Day 08 Implementation

1. **`thread->address_space` vs `address_space_t *`:** Kernel threads store the kernel `L1` PA directly in `thread->address_space`, not an `address_space_t *` pointer. Fixed `ipc_validate_user_buffer()` to recognize kernel `L1` PAs directly while continuing full per-page `pt_translate()` checks for `EL0` `address_space_t *` objects.
2. **Timer starvation under tight IPC ping-pong:** Added `scheduler_set_rearm_on_voluntary(0)` during IPC runs so 30 us client/server ping-pong never resets the periodic 10 ms deadline timer.
3. **Owner-checked cancellation (`IPC-15`):** Verified cross-thread `ros_ipc_cancel_request()` returns `ROS_IPC_PERMISSION_DENIED`, then tested authorized owner cancellation and drained the cancelled request before concurrency tests.
4. **Honest raw CSV status & compiler hygiene:** Removed unused `g_srv_stop`, added `#include "scheduler.h"` in `ipc_permission.c`, and recorded per-sample `tx_ok` status.

---

## 6. Section 11 Acceptance Checklist (16 / 16 PASSED)

- [x] Existing Day 01–07 interfaces inspected and reused
- [x] Versioned IPC message header and typed payloads defined
- [x] Endpoint creation and lifecycle implemented (`CREATED`/`ACTIVE`/`CLOSING`/`CLOSED`)
- [x] Bounded message queue implemented (16 slots, 2 non-contiguous 4 KB pages)
- [x] Maximum message size enforced (256-byte limit)
- [x] Send and receive permissions validated in the kernel
- [x] Send and receive APIs implemented (blocking & non-blocking)
- [x] Thread blocking and waking integrated with Days 06–07
- [x] Deadline and timeout handling implemented (`CNTVCT_EL0`)
- [x] Cancellation and endpoint closure handled safely
- [x] Request/reply works with matching request IDs & reply tokens
- [x] Invalid-message and unauthorized-access tests executed
- [x] Memory-isolation and concurrency tests executed
- [x] Functional test results recorded as `PASS`/`FAIL`/`BLOCKED`
- [x] Five benchmark runs completed and recorded (`5×1,000` + `5×100`)
- [x] IPC interface documentation and source revision delivered

---

## 7. Next Milestone

- **Day 09 (E01):** Run repeatable custom boot benchmark.
- Future IPC evolution: `EL0` syscall wrapper (`SVC`) exposing typed IPC directly to user-space processes, optional zero-copy shared-memory rings for large telemetry buffers, and SMP-safe spinlocks.
