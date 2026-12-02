#!/usr/bin/env bash
# Synthetic projection objects and the production camera / HUD / output math; no game files, Android or GPU.
# Uses Clang (the runtime's SIMD headers need its builtins): CC=clang tools/test_widescreen.sh
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/widescreen-tests
"${CC:-clang}" -O1 -Wall -Wextra -Werror tools/test_widescreen.c runtime/nvn/output_scale.c -lm -pthread -o build/widescreen-tests/test
build/widescreen-tests/test
