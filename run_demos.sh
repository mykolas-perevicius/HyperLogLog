#!/usr/bin/env bash
set -euo pipefail

DEMOS=(coin_demo morris_demo fm_demo loglog_demo hll_demo)
CFLAGS="-std=c11 -Wall -Wextra -pedantic -O2"
LOGDIR="logs"
mkdir -p "$LOGDIR"
SUMMARY="$LOGDIR/summary.txt"

[[ ${1-} == "--clean" ]] && { rm -f "${DEMOS[@]}" "$LOGDIR"/*.out "$SUMMARY"; exit; }

echo "======= COMPILING (C11) ======="
for src in "${DEMOS[@]}"; do
  printf "  %-13s ... " "${src}.c"; gcc $CFLAGS "${src}.c" -o "$src" -lm; echo OK
done

declare -A LAST
for exe in "${DEMOS[@]}"; do
  echo; echo -e "\033[1;34m### Running $exe\033[0m"
  if [[ -t 0 ]]; then echo "Press ENTER to start …"; read -r; fi
  "./$exe" | tee "$LOGDIR/$exe.out"
  LAST["$exe"]="$(grep -F 'SUMMARY —' "$LOGDIR/$exe.out")"
done

echo -e "\n======== FINAL COMPARISON ========"
printf "%-17s | %-60s\n" "Algorithm" "Summary line"
printf "%-17s-+-%-60s\n" "$(printf '─%.0s' {1..17})" "$(printf '─%.0s' {1..60})"
for exe in "${DEMOS[@]}"; do printf "%-17s | %s\n" "$exe" "${LAST[$exe]}"; done | tee "$SUMMARY"
echo -e "\nLogs in $LOGDIR/"
