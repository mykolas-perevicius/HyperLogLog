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

flags=(-std=c11 -Wall -Wextra -Wpedantic -Werror -O1 -g -no-pie
       -fsanitize=address,undefined -fno-sanitize-recover=all)
"${CC:-gcc}" "${flags[@]}" tests/library.c hll.c -lm -o "$build/library"
"$build/library"
"${CC:-gcc}" "${flags[@]}" cli.c hll.c -lm -o "$build/hll"
repo=$PWD
cd "$build"
printf 'a\nb\na\n\n' > left
printf 'b\nc\nc\0d' > right
./hll count --compare -o a left | grep 'sort -u: 3,'
./hll count --compare -o b < right | grep 'sort -u: 3,'
cat left right | ./hll count --compare -o whole - | grep 'sort -u: 5,'
./hll merge -o union a b
cmp union whole
./hll count -p 8 -o small </dev/null
if ./hll merge a small || ./hll merge left || ./hll count -o a left; then exit 1; fi
node "$repo/tests/sketch.js"
node "$repo/tests/tables.js"
"${CC:-gcc}" "${flags[@]}" "$repo/tests/accuracy.c" "$repo/hll.c" -lm -o accuracy
./accuracy
