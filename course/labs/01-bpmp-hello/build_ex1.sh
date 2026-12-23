#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/01-bpmp-hello devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex1-5s-delay EXTRA_CFLAGS="-DEXERCISE_DELAY_5S=1"

