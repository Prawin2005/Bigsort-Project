# R OS Day 05 — Protected User Address Spaces Report

**Date:** 2026-12-26  
**Project:** R OS — Custom Microkernel Development  
**Milestone:** Agentic OS E02 — Microkernel CPU, Memory and IPC (Day 05)  
**Spec Reference:** [day5.txt](file:///c:/Users/sukun/Desktop/Documentation/day5.txt)  
**Status:** **PASSED (Real Hardware EL0/EL1 Isolation, All Tests A–G & Permission Checks Verified)**

---

## 1. Completed Isolation Verification Matrix (Section 14)

| Test | Expected | Observed (QEMU `virt`, Live MMU + `EL0`) | Status |
| :--- | :--- | :--- | :---: |
| **A accesses A memory** | Allow | `EL0` wrote & read `0xAAAA111122223333` at `0x500000` (`pa=0x40104000`) + heap/stack R/W via `SVC #0` | **PASS** |
| **B accesses B memory** | Allow | `EL0` saw clean `0x0` at `0x500000`, wrote & read `0xBBBB444455556666` (`pa=0x4010C000`) + heap/stack R/W via `SVC #0` | **PASS** |
| **A reads B private memory** | Deny | `EL0` read `0x4010C000` trapped: `EC=0x24`, `ESR_EL1=0x9200000E` (`DFSC=0x0E`, L2 Permission Fault, `WnR=0`), `FAR=0x4010C000` | **PASS (DENIED)** |
| **B writes A private memory** | Deny | `EL0` write `0x40104000` trapped: `EC=0x24`, `ESR_EL1=0x9200004E` (`DFSC=0x0E`, L2 Permission Fault, `WnR=1`), `FAR=0x40104000` | **PASS (DENIED)** |
| **A writes kernel memory** | Deny | `EL0` write `0x40200000` trapped: `EC=0x24`, `ESR_EL1=0x9200004E` (`DFSC=0x0E`, L2 Permission Fault, `WnR=1`), `FAR=0x40200000` | **PASS (DENIED)** |
| **Execute data region** | Deny | `EL0` jumped to `svc #0` in `0x500000` (`UXN=1`) trapped: `EC=0x20`, `ESR_EL1=0x8200000F` (`IFSC=0x0F`, L3 Permission Fault), `FAR=0x500000` | **PASS (DENIED)** |
| **Write user code page** *(extra)* | Deny | `EL0` write `0x400000` (`AP_EL0_RO`) trapped: `EC=0x24`, `ESR_EL1=0x9200004F` (`DFSC=0x0F`, L3 Permission Fault, `WnR=1`), `FAR=0x400000` | **PASS (DENIED)** |
| **Switch A to B** | Allow | Switched `TTBR0_EL1` (`ASID=3 → 4`), read `0x500000` returned B's `0xBBBB444455556666` | **PASS** |
| **Switch B to A** | Allow | Switched `TTBR0_EL1` (`ASID=4 → 3`), read `0x500000` retained A's `0xAAAA111122223333` | **PASS** |
| **Page table & frame cleanup** | Zero leak | `address_space_destroy` reclaimed all user frames & private `L1`/`L2`/`L3` tables (`free=130716 == initial`) | **PASS** |

---

## 2. Address-Space & Translation Table Architecture

- **Kernel Base Space (`ASID=0`):** `L1=0x40260000` (`L1[0]` = MMIO `EL1-only`, `L1[1]` = `L2_ram` 512 MiB `AP_EL1_RW` / `UXN=1`).
- **Process A (`id=3, ASID=3, L1=0x40100000`):** Own private `L2_low` and `L3` tables + own physical frames (`data_pa=0x40104000`); shares `L1[1]` (`L2_ram`) as `EL1`-only (`AP=0b00`, `UXN=1`).
- **Process B (`id=4, ASID=4, L1=0x40108000`):** Own private `L2_low` and `L3` tables + own physical frames (`data_pa=0x4010C000`); shares `L1[1]` (`L2_ram`) as `EL1`-only (`AP=0b00`, `UXN=1`).
- **Note on `id`/`ASID` numbering:** `test_address_space_suite()` ran first and allocated/destroyed `AS_T1` (`ASID=1`) and `AS_T2` (`ASID=2`), verifying lifecycle & invalid-switch rejection cleanly before creating Process A (`ASID=3`) and Process B (`ASID=4`).
- **User Virtual Layout (Identical in Both A & B):**
  - Code: `0x00400000` (`AP_EL0_RO`, `UXN=0`, `PXN=1`, `nG=1`)
  - Data: `0x00500000` (`AP_EL0_RW`, `UXN=1`, `PXN=1`, `nG=1`)
  - Heap: `0x00600000` (`AP_EL0_RW`, `UXN=1`, `PXN=1`, `nG=1`)
  - Stack: `0x00700000` (`AP_EL0_RW`, `UXN=1`, `PXN=1`, `nG=1`, `SP_EL0=0x00701000`)

---

## 3. Privilege Boundary & Fault Handling

- **Entry to `EL0` ([user_mode.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/user_mode.S)):** Saves `EL1` callee-saved state + kernel `sp`, sets `SP_EL0`, `ELR_EL1`, `SPSR_EL1=0x3C0` (`EL0t`, `DAIF` masked), scrubs unused GPRs, and executes `eret`.
- **Return to `EL1` ([vectors.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/vectors.S) slot `+0x400`, [exception.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/exception.c)):**
  - `EC=0x15` (`SVC #0`): stores return value and resumes kernel caller with status `0`.
  - `EC=0x20` / `EC=0x24` (`Instruction Abort` / `Data Abort` from `EL0`): logs faulting process, `EC`, `ESR_EL1`, `FAR_EL1`, marks `space->faulted = true`, and stops offending user run cleanly (status `1`) without corrupting kernel state.
- **Post-Isolation Regressions:** GICv2 Timer PPI `#27` ticks `1, 2, 3, 4` and controlled `EL1` `brk #0` (`EC=0x3C`, `ELR=0x40200DD4`) all passed.

---

## 4. Known Issues & Pending Work (Next Milestones)

1. **Higher-Half Kernel (`TTBR1_EL1`):** Currently kernel RAM stays identity-mapped in `L1[1]` of `TTBR0_EL1` (protected from `EL0` by `AP=0b00`). Moving the kernel to `TTBR1_EL1` eliminates copying kernel `L1[1]` entries per process and cleanly enables `ASID`-scoped user TLB invalidation (`tlbi aside1is`) without full `tlbi vmalle1`.
2. **Fine-Grained Kernel `L3` W^X:** Day 04's `L2` 2 MiB block for kernel RAM should be split into `L3` 4 KB pages so kernel `.rodata` and `.data` aren't in an executable block.
3. **ASID Reuse / Recycling:** Currently `g_next_asid` increments monotonically (`1..255`). Add an ASID pool/bitmap allocator and rollover handling for long-running process churn.
4. **Full Scheduler & Multi-Tasking:** `user_mode_run` currently saves a single kernel resume `sp` (single-core synchronous test model). Replace with per-thread `TCB` context switching, timer-preemptive scheduling, and `EL0` IRQ vector (`+0x480`) handling.
5. **User-Mode Interrupts During Tests:** `SPSR_EL1=0x3C0` masks `DAIF` during the deterministic isolation suite; enable `EL0` IRQs once the scheduler & `+0x480` IRQ return path are implemented.

---

## 5. Key Files & Evidence

- **Memory / Address-Space Modules:** [memory_types.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/memory_types.h), [paging.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/paging.h), [paging.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/paging.c), [page_table.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/page_table.h), [page_table.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/page_table.c), [address_space.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/address_space.h), [address_space.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/address_space.c), [virtual_memory.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/virtual_memory.h), [virtual_memory.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/virtual_memory.c)
- **EL0 / Fault Boundary:** [user_mode.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/user_mode.h), [user_mode.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/user_mode.S), [vectors.S](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/vectors.S), [exception.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/exception.h), [exception.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/arch/arm64/exception.c)
- **Test Harness:** [day05_tests.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/tests/day05_tests.h), [test_address_space.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/tests/test_address_space.c), [test_memory_permissions.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/tests/test_memory_permissions.c), [test_process_isolation.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/tests/test_process_isolation.c)
- **Captured Serial Log:** [day05_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day05_serial.log)
- **Git Revision:** Recorded in [build-revision.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/build-revision.txt) (tag `day05-baseline`)
