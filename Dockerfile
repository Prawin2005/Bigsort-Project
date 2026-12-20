# R OS — E01 Reproducible ARM64 Build & QEMU Baseline Environment
# Pinned base distribution: Ubuntu 24.04 LTS (Noble Numbat)
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc-aarch64-linux-gnu \
    binutils-aarch64-linux-gnu \
    qemu-system-arm \
    ipxe-qemu \
    cmake \
    ninja-build \
    make \
    gdb-multiarch \
    git \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
CMD ["/bin/bash"]
