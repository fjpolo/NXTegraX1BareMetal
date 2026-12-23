#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
rm -f build/kernel64.elf build/kernel64.bin
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/03-ccplex-mmu devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex1-no-dcache-clean EXTRA_A64_CFLAGS="-DEXERCISE_SKIP_DCACHE_CLEAN=1"

