#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
rm -f build/kernel64.elf build/kernel64.bin
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/05-maxwell-gpu-probe devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex2-mc-emem EXTRA_CFLAGS="-DEXERCISE_PROBE_MC_EMEM=1"

