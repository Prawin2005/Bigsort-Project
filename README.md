# R OS — E01 Reproducible ARM64 Lab

Minimal bare-metal ARM64 (`AArch64`) QEMU `virt` boot & serial-capture baseline for **Agentic OS E01** (**Status: Verified & Passed**).

## Quick Start (WSL2 Ubuntu 24.04 — Recommended)
```bash
sudo apt-get update && sudo apt-get install -y --no-install-recommends \
  gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu qemu-system-arm \
  cmake ninja-build make gdb-multiarch git

cd /mnt/c/Users/sukun/Desktop/Documentation/E01_ARM64_Lab
./scripts/build_and_capture.sh
```

## Quick Start (Docker on Windows)
1. Start **Docker Desktop** (Linux engine).
2. Run:
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\scripts\run_docker_e01.ps1
   ```

## Verified Artifacts & Documentation
- Report & Full Procedure: [E01_Reproducible_ARM64_Lab_Documentation.md](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/E01_Reproducible_ARM64_Lab_Documentation.md)
- Pinned Versions: [logs/versions.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/versions.txt)
- Serial Boot Log: [logs/serial.log](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/serial.log)
- Initial Blocker History: [logs/blocker_report.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/blocker_report.txt)
