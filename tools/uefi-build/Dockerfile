# Build environment for apple_silicon_platforms_mu (NTASP Project Mu UEFI).
#
# x86_64 on purpose: Project Mu's prebuilt BaseTools/NuGet binaries support
# linux-x86-64 but not macOS-ARM64 or linux-aarch64, so on an Apple Silicon
# host this image runs under Rosetta (docker --platform linux/amd64).
# Deps follow Docs/BUILDING.md in the firmware repo.
FROM --platform=linux/amd64 ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    uuid-dev clang llvm lld gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu \
    git ca-certificates python3 python3-venv python3-pip \
    mono-complete acpica-tools nasm bison make g++ \
    && rm -rf /var/lib/apt/lists/*

ENV CLANGPDB_BIN=/usr/lib/llvm-18/bin/
ENV CLANGPDB_AARCH64_PREFIX=aarch64-linux-gnu-

WORKDIR /work
