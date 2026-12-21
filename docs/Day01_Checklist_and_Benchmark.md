# R OS Day 01 — Execution Checklist & Benchmark Log

**Date:** 2026-12-21  
**Spec Reference:** [new.txt](file:///c:/Users/sukun/Desktop/Documentation/new.txt)

---

## 1. Current Workstation Environment Status (Verified 2026-12-21)

| Tool | Observed Status | Path / Version |
| :--- | :--- | :--- |
| **Git** | Installed | `C:\Program Files\Git\cmd\git.exe` |
| **Winget** | Installed | `C:\Users\sukun\AppData\Local\Microsoft\WindowsApps\winget.exe` |
| **LLVM (`clang`, `ld.lld`, `llvm-readelf`, `llvm-objdump`)** | **MISSING (Next step to install)** | `C:\Program Files\LLVM\bin` absent |
| **QEMU (`qemu-system-aarch64`)** | **MISSING (Next step to install)** | `C:\Program Files\qemu` absent |

**Earliest Pending Step:** Install native Windows LLVM (`LLVM.LLVM`) and QEMU (`qemu-system-aarch64`), record real outputs in `docs/tool-versions.txt`, then run `.\scripts\build.ps1` and QEMU boot capture.

---

## 2. Execution Checklist

### Environment
- [x] Git installed
- [ ] LLVM/Clang installed
- [ ] LLD available
- [ ] QEMU installed
- [ ] PowerShell can find all required commands
- [ ] Tool versions recorded (`docs/tool-versions.txt`)

### Source Implementation
- [x] R OS repository created
- [x] Directory structure created
- [x] ARM64 startup assembly written (`boot/entry.S`)
- [x] UART driver written (`drivers/uart/uart.h`, `drivers/uart/uart.c`)
- [x] Kernel boot routine written (`kernel/core/boot.c`)
- [x] ARM64 linker script written (`arch/arm64/linker.ld`)
- [x] Windows PowerShell build script written (`scripts/build.ps1`)

### Build and Boot (Pending Tool Installation)
- [ ] ARM64 object files compiled
- [ ] ELF image linked (`build/ros.elf`)
- [ ] ELF architecture verified (`llvm-readelf -h .\build\ros.elf`)
- [ ] QEMU `virt` machine launched
- [ ] Kernel entry reached
- [ ] Serial milestones captured
- [ ] Serial log saved (`logs/boot-01.serial.log`)

### Evidence and Handover
- [x] Initial Git commit created (`boot`, `kernel`, `drivers`, `arch`, `scripts`, `docs`, `README.md`, `.gitignore`)
- [ ] Final commit hash saved (`docs/build-revision.txt`)
- [ ] Tool versions saved (`docs/tool-versions.txt`)
- [x] Build command documented
- [x] QEMU command documented
- [x] First failure/blocker documented (`LLVM` and `QEMU` not yet installed on Windows host)

---

## 3. Cold-Boot Benchmark Policy Table (Up to 10 Attempts)

> **Rule:** Begin measurements **only after** one verified successful boot and serial log capture.

| Attempt | Boot result | Serial milestone reached | Host-observed time | Failure notes |
| :---: | :--- | :--- | :--- | :--- |
| 1 | Pending | Pending | Pending | Pending |
| 2 | Pending | Pending | Pending | Pending |
| 3 | Pending | Pending | Pending | Pending |
| 4 | Pending | Pending | Pending | Pending |
| 5 | Pending | Pending | Pending | Pending |
| 6 | Pending | Pending | Pending | Pending |
| 7 | Pending | Pending | Pending | Pending |
| 8 | Pending | Pending | Pending | Pending |
| 9 | Pending | Pending | Pending | Pending |
| 10 | Pending | Pending | Pending | Pending |
