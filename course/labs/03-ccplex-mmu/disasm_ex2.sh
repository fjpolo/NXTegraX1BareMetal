#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/03-ccplex-mmu devkitpro/devkita64 \
  bash -c "make && /opt/devkitpro/devkitA64/bin/aarch64-none-elf-objdump -d build/kernel64.elf > build/kernel64.disasm.txt && head -n 60 build/kernel64.disasm.txt"

