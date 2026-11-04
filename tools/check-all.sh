#!/usr/bin/env bash
# Local release gate: release and sanitizer builds, CTest and the Python
# build-tool tests. Run this before tagging a release. No calibre or network
# access is required; the conformance corpus is recorded.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

echo "==> release build"
cmake --preset release
cmake --build --preset release

echo "==> release tests"
ctest --preset release --output-on-failure

echo "==> dev (ASan/UBSan) build"
cmake --preset dev
cmake --build --preset dev

echo "==> dev tests"
ctest --preset dev --output-on-failure

echo "==> Python build-tool tests"
if command -v uv >/dev/null 2>&1; then
    uv run --directory scripts pytest -q
elif python3 -c 'import pytest' >/dev/null 2>&1; then
    python3 -m pytest scripts/tests -q
else
    echo "pytest is not installed; skipping the Python build-tool tests" >&2
fi

echo "check-all: OK"
