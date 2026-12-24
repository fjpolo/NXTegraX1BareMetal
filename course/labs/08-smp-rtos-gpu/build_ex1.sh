#!/bin/bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
docker run --rm -v "$REPO_ROOT":/bm -w /bm/course/labs/08-smp-rtos-gpu devkitpro/devkita64 \
    bash -c 'rm -f build/kernel64.elf build/kernel64.bin && make all EXTRA_CFLAGS="-DEXERCISE_PINNED_CORES=1" PAYLOAD_NAME="payload-ex1-pinned-cores"'
