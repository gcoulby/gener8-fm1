#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Graham Coulby
# Host tests: the engine core natively, then the app in fm1-base's host simulator.
#   tests/run_tests.sh                    run everything
#   GOLDEN_UPDATE=1 tests/run_tests.sh    rewrite tests/golden.txt (only after an intended change of the sound)
set -e
cd "$(dirname "$0")/.."
OUT=build/tests
mkdir -p "$OUT"
CC_HOST="${HOST_CC:-cc}"

echo "== core (native)"
"$CC_HOST" -std=c99 -O2 -ffp-contract=off -Wall -Wextra -Werror -D_DEFAULT_SOURCE -Icore \
    -o "$OUT/core_test" tests/core_test.c core/*.c core/fields/*.c core/sounds/*.c -lm
if [ "${GOLDEN_UPDATE:-}" = 1 ]; then
    "$OUT/core_test" tests/golden.txt --update
fi
"$OUT/core_test" tests/golden.txt

echo "== app (fm1-base host simulator)"
./build.sh --host >"$OUT/host_build.log" 2>&1 || { tail -n 30 "$OUT/host_build.log"; exit 1; }
HOST="$(ls app/build/host/*_host | head -n 1)"
for t in app/tests/*.txt; do
    echo "-- $t"
    mkdir -p "$OUT/$(basename "$t" .txt)"
    "$HOST" "$t" "$OUT/$(basename "$t" .txt)" >"$OUT/$(basename "$t" .txt).log" 2>&1 \
        || { cat "$OUT/$(basename "$t" .txt).log"; echo "FAILED: $t"; exit 1; }
    grep -E "^host:" "$OUT/$(basename "$t" .txt).log" || true
done
echo "all host tests passed"
