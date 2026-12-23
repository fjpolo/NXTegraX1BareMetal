#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/01-bpmp-hello devkitpro/devkita64 \
  bash -c "make && /opt/devkitpro/devkitARM/bin/arm-none-eabi-objdump -d build/payload.elf > build/payload.disasm.txt && head -n 40 build/payload.disasm.txt"

