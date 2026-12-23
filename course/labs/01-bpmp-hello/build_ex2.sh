#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/01-bpmp-hello devkitpro/devkita64 \
  make PAYLOAD_NAME=payload-ex2-rcm-reboot EXTRA_CFLAGS="-DEXERCISE_RCM_REBOOT=1"

