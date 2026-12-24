#!/bin/bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DST="/Volumes/SWITCH SD/bootloader/payloads"

if [ ! -d "/Volumes/SWITCH SD" ]; then
    echo "ERROR: /Volumes/SWITCH SD is not mounted."
    exit 1
fi

mkdir -p "$DST"
for f in "$SCRIPT_DIR"/build/payload*.bin; do
    [ -e "$f" ] || continue
    base="$(basename "$f")"
    out="${base/payload/08-smp-rtos-gpu}"
    cp "$f" "$DST/$out"
done
ls -lh "$DST"/08-smp-rtos-gpu*.bin
diskutil eject "/Volumes/SWITCH SD"

