# R OS — E01 Reproducible ARM64 Lab

Minimal bare-metal ARM64 (`AArch64`) QEMU `virt` boot & serial-capture baseline for **Agentic OS E01**.

## Quick Start (Docker on Windows)
1. Start **Docker Desktop** (Linux engine).
2. Initialize Git to pin the repository revision:
   ```powershell
   git init
   git add .
   git commit -m "E01: reproducible ARM64 QEMU baseline"
   ```
3. Build and capture `logs/versions.txt` + `logs/serial.log`:
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\scripts\run_docker_e01.ps1
   ```

## Full Procedure & Blocker Report
See [E01_Reproducible_ARM64_Lab_Documentation.md](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/E01_Reproducible_ARM64_Lab_Documentation.md) and [logs/blocker_report.txt](file:///c:/Users/sukun/Desktop/Documentation/E01_ARM64_Lab/logs/blocker_report.txt).
