#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
rm -f build/kernel64.elf build/kernel64.bin
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/05-maxwell-gpu-probe devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex1-hold-reset EXTRA_CFLAGS="-DEXERCISE_HOLD_RESET=1"

