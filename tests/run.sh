#!/bin/sh
# The desktop checks: build the face for this machine, then hold it to the mock-up.
#   sh tests/run.sh
# Needs a C compiler, Node and Playwright (with Chromium). pngjs is optional:
# with it, tests/compare.js also writes side-by-side images to build/compare/.
set -e
cd "$(dirname "$0")/.."
node tools/gen_tables.js
mkdir -p build
cc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc/c tests/host.c src/c/render.c src/c/schedule.c -o build/host
node tests/compare.js
node tests/compare_plan.js 2026-01-01 800
git diff --exit-code -- src/c/tables.h resources/data/repertoire.bin >/dev/null 2>&1 \
  || echo "note: the generated tables changed; commit them with the mock-up"
