# Status

Updated: 2026-11-03

## Build

- `cmake --preset release` + `cmake --build --preset release`: pass
- `cmake --preset dev` + `cmake --build --preset dev`: pass
- `ctest --preset release`: 7/7 pass
- `ctest --preset dev`: 7/7 pass

## Runtime checks

- Quick-start EPUB: TXTZ with Markdown and images, exit 0.
- MEE EPUB: TXTZ with Markdown and 114 images, exit 0, ~0.2 s.
- ASan/UBSan quick-start and MEE conversions: exit 0.
- LeakSanitizer quick-start conversion: clean.
- Deterministic TXTZ: two runs have identical SHA-256.

## Interfaces

- Binary: `build/release/ce-convert`
- Supported input: `.epub`, `.kepub`
- Supported output: `.txt`, `.txtz`, `.md`/`.markdown`

## Docs

AGENTS.md, README.md, ROADMAP.md, docs/architecture.md, docs/formats.md,
docs/markdown.md, docs/compatibility.md, docs/testing.md, NOTICE, LICENSE.
