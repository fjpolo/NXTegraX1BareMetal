#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/bm -w /bm devkitpro/devkita64 make

