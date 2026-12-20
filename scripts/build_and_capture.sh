#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

mkdir -p logs

echo "[1/4] Capturing pinned toolchain and repository versions..."
{
  echo "=== R OS E01 Environment & Toolchain Manifest ==="
  echo "Timestamp (UTC) : $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "Host OS         : $(uname -a)"
  if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    echo "Git Revision    : $(git rev-parse HEAD)"
    echo "Git Branch      : $(git rev-parse --abbrev-ref HEAD)"
    echo "Git Dirty       : $(git status --porcelain | wc -l) modified/untracked files"
  else
    echo "Git Revision    : NOT_INITIALIZED (run 'git init && git add . && git commit -m \"e01 baseline\"')"
  fi
  echo ""
  echo "--- aarch64-linux-gnu-gcc ---"
  aarch64-linux-gnu-gcc --version | head -n 1
  echo "--- aarch64-linux-gnu-ld ---"
  aarch64-linux-gnu-ld --version | head -n 1
  echo "--- qemu-system-aarch64 ---"
  qemu-system-aarch64 --version | head -n 1
  echo "--- cmake ---"
  cmake --version | head -n 1
  echo "--- ninja ---"
  ninja --version
  echo "--- gdb-multiarch ---"
  gdb-multiarch --version | head -n 1
} | tee logs/versions.txt

echo "[2/4] Performing clean build (CMake + Ninja)..."
rm -rf build
cmake -B build -G Ninja
cmake --build build

echo "[3/4] Verifying ELF entrypoint and load address..."
aarch64-linux-gnu-readelf -h build/ros_e01.elf | grep -E "Machine:|Entry point address:"
ls -lh build/ros_e01.elf build/ros_e01.bin

echo "[4/4] Launching QEMU ARM64 'virt' and capturing serial log to logs/serial.log..."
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

echo "--- Captured logs/serial.log ---"
cat logs/serial.log
echo "Done! Serial log saved to: logs/serial.log"
