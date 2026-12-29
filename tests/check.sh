#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
for src in *_demo.c tests/sample.c; do
    "${CC:-gcc}" -std=c11 -Wall -Wextra -Wpedantic -Werror -O1 -g -no-pie \
        -fsanitize=address,undefined -fno-sanitize-recover=all "$src" -lm -o "$build/run"
    if [[ $src == tests/sample.c ]]; then
        "$build/run" > "$build/results"
    else
        "$build/run" | grep SUMMARY
    fi
done
node tests/check.js "$build/results"
