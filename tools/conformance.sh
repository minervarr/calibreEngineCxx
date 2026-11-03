#!/usr/bin/env bash
# Compare ce-convert with the installed calibre on a set of EPUB files.
# Calibre is a development oracle, not a build or runtime dependency.
set -euo pipefail

ours="${CE_CONVERT:-build/release/ce-convert}"
calibre="${CALIBRE:-ebook-convert}"
if ! command -v "$calibre" >/dev/null 2>&1; then
  echo "calibre's ebook-convert was not found; set CALIBRE or install calibre" >&2
  exit 2
fi
if [ "$#" -eq 0 ]; then
  echo "usage: tools/conformance.sh [book.epub ...]" >&2
  exit 2
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
status=0

for book in "$@"; do
  name="$(basename "$book" .epub)"
  mkdir -p "$work/$name/calibre" "$work/$name/ours"

  "$calibre" "$book" "$work/$name/calibre/out.txtz" \
    --txt-output-formatting=markdown --keep-image-references >/dev/null 2>&1
  "$ours" "$book" "$work/$name/ours/out.txtz" \
    --txt-output-formatting=markdown --keep-image-references \
    --markdown-compat=calibre >/dev/null 2>&1

  (cd "$work/$name/calibre" && unzip -q out.txtz -d x)
  (cd "$work/$name/ours" && unzip -q out.txtz -d x)

  # Normalize trailing whitespace and compare the text.
  sed 's/[[:space:]]*$//' "$work/$name/calibre/x/index.txt" > "$work/$name/calibre.txt"
  sed 's/[[:space:]]*$//' "$work/$name/ours/x/index.txt" > "$work/$name/ours.txt"

  if ! diff -q "$work/$name/calibre.txt" "$work/$name/ours.txt" >/dev/null; then
    echo "TEXT DIFF: $book -> $work/$name"
    diff -u "$work/$name/calibre.txt" "$work/$name/ours.txt" | head -40 || true
    status=1
  else
    echo "TEXT OK:   $book"
  fi

  cal_images="$(cd "$work/$name/calibre/x" && find images -type f | sort)"
  our_images="$(cd "$work/$name/ours/x" && find images -type f | sort)"
  if [ "$cal_images" != "$our_images" ]; then
    echo "IMAGE LIST DIFF: $book"
    diff -u <(printf '%s\n' "$cal_images") <(printf '%s\n' "$our_images") || true
    status=1
  fi
done

exit "$status"
