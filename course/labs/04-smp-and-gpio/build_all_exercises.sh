#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
rm -f build/kernel64.elf build/kernel64.bin
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/04-smp-and-gpio devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-all-exercises EXTRA_CFLAGS="-DEXERCISE_DISABLE_CORE2=1 -DEXERCISE_VOLDOWN_EXIT=1"

