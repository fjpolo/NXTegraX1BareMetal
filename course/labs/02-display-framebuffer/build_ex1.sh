#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/02-display-framebuffer devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex1-inspect-regs EXTRA_CFLAGS="-DEXERCISE_INSPECT_REGS=1"

