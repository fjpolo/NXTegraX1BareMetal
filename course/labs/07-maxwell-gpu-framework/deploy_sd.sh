#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
SD="/Volumes/SWITCH SD/bootloader/payloads"
if [ ! -d "$SD" ]; then
    echo "SWITCH SD not mounted at $SD" >&2
    exit 1
fi

shopt -s nullglob
bins=(build/payload*.bin)
if [ ${#bins[@]} -eq 0 ]; then
    echo "No payloads found in build/. Run ./build.sh or ./build_ex1.sh first." >&2
    exit 1
fi

for src in "${bins[@]}"; do
    base="$(basename "$src")"
    dest_name="${base/payload/07-maxwell-gpu-framework}"
    cp -X "$src" "$SD/$dest_name"
    rm -f "$SD/._$dest_name"
    ls -lh "$SD/$dest_name"
done

diskutil eject "/Volumes/SWITCH SD"

