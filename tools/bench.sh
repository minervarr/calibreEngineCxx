#!/usr/bin/env bash
set -euo pipefail

binary="${1:-build/release/ce-convert}"
book="${2:?usage: tools/bench.sh [ce-convert] book.epub}"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

start="$(date +%s%N)"
"$binary" "$book" "$out/book.txtz" \
  --txt-output-formatting=markdown --keep-image-references >/dev/null
end="$(date +%s%N)"

printf 'input:  %s\n' "$book"
printf 'output: %s bytes\n' "$(stat -c %s "$out/book.txtz")"
printf 'time:   %d ms\n' "$(( (end - start) / 1000000 ))"
printf 'images: %s\n' "$(unzip -l "$out/book.txtz" | awk '{print $4}' | grep -E '^images/[^/]' | wc -l)"
