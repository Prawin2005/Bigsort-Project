# R OS Day 04 — Kernel Memory Foundations Report

**Date:** 2026-12-26  
**Project:** R OS — Custom Microkernel Development  
**Milestone:** Agentic OS E02 — Microkernel CPU, Memory and IPC (Day 04)  
**Spec Reference:** [day4.txt](file:///c:/Users/sukun/Desktop/Documentation/day4.txt)  
**Status:** **PASSED (All Memory Tests A–F + Live MMU + Timer IRQ & BRK #0 Verified)**

---

## 1. Test Results Table (Section 12)

| Test | Expected Result | Actual Result | Status |
| :--- | :--- | :--- | :---: |
| **RAM detection** | Correct RAM size (`512 MB`) | `0x40000000`, `512 MB` (`0x20000000`), `131,072` 4 KB pages | **PASS** |
| **Memory map** | Correct regions | 8 regions registered (RAM, DTB, Kernel, Boot Stack, Exc Stack, Page Tables, GICv2 MMIO, UART0 MMIO) | **PASS** |
| **Reserved memory** | Excluded from allocation | `353` pages reserved (`256` DTB + `13` kernel + `64` stack + `16` exc stack + `4` page tables); skipped during alloc & protected from `page_free` | **PASS** |
| **Page allocation** | Successful | 5 sequential 4 KB pages (`0x40100000`–`0x40104000`) allocated & verified via live MMU read/write pattern test | **PASS** |
| **Page release** | Successful | Released 5 pages; free count returned cleanly to `130,719` | **PASS** |
| **Reallocation** | Successful | Reallocated released page `0x40100000`, then freed cleanly | **PASS** |
| **Exhaustion** | Failure handled safely | Allocated all `130,719` pages (`0x40100000` → `0x5FFFF000`), next `page_alloc()` returned `0`, free count `0`, restored cleanly via `page_allocator_init()` | **PASS** |
| **Invalid release** | Rejected | Rejected unaligned (`0x40400001`), low (`0x30000000`), high (`0x60000000`), DTB (`0x40000000`), kernel (`0x40200000`), and double-free without corrupting count | **PASS** |
| **Kernel mappings** | Correct mappings | 4 KB granule `L1`/`L2` identity map active (`TTBR0_EL1/L1=0x4025D000`, `SCTLR_EL1=0xC5183D`, `M=1, C=1, I=1`); MMIO Device-nGnRnE, RAM Normal WB-WA | **PASS** |
| **QEMU boot** | Successful | Booted cleanly with live MMU, then serviced GICv2 Timer PPI `#27` ticks `1 & 2` and controlled `brk #0` (`EC=0x3C`, `ELR=0x40200A14`) | **PASS** |

---

## 2. Verified Physical Memory Map (`-m 512M`)

| Start | End | Type | Pages (4 KB) | Description |
| :--- | :--- | :--- | :---: | :--- |
| `0x08000000` | `0x08020000` | `DEVICE` | — | GICv2 Distributor & CPU Interface MMIO (`Device-nGnRnE`, `PXN+UXN`) |
| `0x09000000` | `0x09001000` | `DEVICE` | — | PL011 UART0 MMIO (`Device-nGnRnE`, `PXN+UXN`) |
| `0x40000000` | `0x60000000` | `AVAILABLE` | `131,072` | System RAM (`512 MiB` total before reservations) |
| `0x40000000` | `0x40100000` | `BOOT` | `256` | Device Tree Blob (header magic `0xD00DFEED`, `totalsize=1048576` bytes verified live) |
| `0x40200000` | `0x4020D000` | `KERNEL` | `13` | Kernel image (`.text`, `.rodata`, `.data`, `.bss` incl. allocator bitmaps) |
| `0x4020D000` | `0x4024D000` | `BOOT` | `64` | Boot / Kernel stack (`256 KiB`) |
| `0x4024D000` | `0x4025D000` | `RESERVED` | `16` | Reserved exception stack (`64 KiB`) |
| `0x4025D000` | `0x40261000` | `RESERVED` | `4` | Page tables (`16 KiB`: `L1`, `L2_MMIO`, `L2_RAM`, 1 spare page) |

**Accounting Check:** `256 + 13 + 64 + 16 + 4 = 353` reserved pages → `131,072 − 353 = 130,719` allocatable free pages.

---

## 3. Initial ARM64 Kernel Paging Configuration ([paging.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/paging.c))

- **Granule & VA Range:** `4 KiB` granule (`TG0=0b00`), `T0SZ=25` (39-bit VA space starting at `L1`), `EPD1=1`, `IPS` capped to `min(ID_AA64MMFR0_EL1.PARange, 40-bit)`.
- **`MAIR_EL1`:** `Attr0 = 0x00` (`Device-nGnRnE`), `Attr1 = 0xFF` (`Normal Outer/Inner WB Non-Transient RW-Allocate`).
- **`L1[0]` → `L2_MMIO` (`0x4025E000`):** Maps `0x08000000` (2 MiB block, GICv2) and `0x09000000` (2 MiB block, UART0) as **Device-nGnRnE, EL1 RW, `PXN=1`, `UXN=1`, `AF=1`**.
- **`L1[1]` → `L2_RAM` (`0x4025F000`):** Maps `0x40000000–0x5FFFFFFF` (256 × 2 MiB blocks) as **Normal WB-WA, Inner Shareable, EL1 RW, `UXN=1`, `AF=1`**; `PXN=0` only on block `1` (`0x40200000–0x403FFFFF` containing kernel `.text`), `PXN=1` on DTB and free RAM blocks.
- **MMU Enable:** `dsb ishst` → `MAIR_EL1`/`TCR_EL1`/`TTBR0_EL1` → `isb` → `tlbi vmalle1` → `dsb ish; isb` → `SCTLR_EL1 |= (M | C | I)` → verified `SCTLR_EL1 = 0xC5183D`.

---

## 4. Known Issues & Pending Work (Future Milestones)

1. **Coarse 2 MiB RAM Blocks:** `L2` 2 MiB block descriptors currently group kernel `.text` (RX), `.rodata` (RO), and `.data`/`.bss`/`.stack` (RW) inside block `0x40200000–0x403FFFFF` with `RWX` at EL1. Future step: split into **`L3` 4 KB page tables** to enforce strict W^X (`.text` RO+X, `.rodata` RO+NX, `.data`/`.bss`/`.stack` RW+NX, plus unmapped stack guard pages).
2. **DTB Memory Node Parsing:** Currently validates DTB header magic (`0xD00DFEED`) and `totalsize`, while using explicit `ROS_RAM_BASE=0x40000000` / `ROS_RAM_SIZE=512M` matched to QEMU `-m 512M`. Future step: parse the FDT `/memory` and `/reserved-memory` nodes dynamically for multi-board portability (including Raspberry Pi 5).
3. **Physical Hardware Cache Maintenance:** On physical Cortex-A76 (Raspberry Pi 5), add explicit `dc civac` / `ic iallu` before enabling `SCTLR_EL1.M/C`.
4. **Exception Stack Switching:** The 64 KiB `.exc_stack` region is reserved in the memory map but not yet switched to on exception entry.
5. **User-Space (`EL0`) Isolation:** Separate `TTBR0_EL1` / `TTBR1_EL1` higher-half kernel and per-process address spaces are deferred to upcoming scheduler/IPC milestones.

---

## 5. Key Files & Evidence

- **Headers:** [memory_types.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/include/memory_types.h), [memory_map.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/memory_map.h), [page_allocator.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/page_allocator.h), [paging.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/paging.h), [memory_test.h](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/memory_test.h)
- **Implementation:** [memory_map.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/memory_map.c), [page_allocator.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/page_allocator.c), [paging.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/paging.c), [memory_test.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/memory/memory_test.c)
- **Updated:** [linker.ld](file:///c:/Users/sukun/Desktop/Documentation/R-OS/arch/arm64/linker.ld), [main.c](file:///c:/Users/sukun/Desktop/Documentation/R-OS/kernel/core/main.c), [build.ps1](file:///c:/Users/sukun/Desktop/Documentation/R-OS/scripts/build.ps1), [README.md](file:///c:/Users/sukun/Desktop/Documentation/R-OS/README.md)
- **Captured Serial Log:** [day04_serial.log](file:///c:/Users/sukun/Desktop/Documentation/R-OS/logs/day04_serial.log)
- **Git Revision:** Recorded in [build-revision.txt](file:///c:/Users/sukun/Desktop/Documentation/R-OS/docs/build-revision.txt) (tag `day04-baseline`)
