#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT_DIR="$(cd ../../.. && pwd)"
docker run --rm -v "$ROOT_DIR":/tb -w /tb/course/labs/02-display-framebuffer devkitpro/devkita64 make

