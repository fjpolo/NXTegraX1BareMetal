#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
rm -f build/kernel64.elf build/kernel64.bin
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/06-freertos-ccplex devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex1-coop-only EXTRA_CFLAGS="-DEXERCISE_COOP_ONLY=1"

