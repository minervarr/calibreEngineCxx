# Status

Updated: 2026-11-03

## Build

- `cmake --preset release` + `cmake --build --preset release`: pass
- `cmake --preset dev` + `cmake --build --preset dev`: pass
- `ctest --preset release`: 9/9 pass
- `ctest --preset dev`: 9/9 pass

## Runtime checks

- Quick-start EPUB: TXTZ with Markdown, inline TOC and images, exit 0.
- MEE EPUB: TXTZ with Markdown and 114 images, exit 0, ~0.2 s.
- ASan/UBSan quick-start and MEE conversions: exit 0.
- LeakSanitizer quick-start conversion: clean.
- Deterministic TXTZ: two runs have identical SHA-256
  `9ef627d676b89deb4cb07781da2d083e6d5a1aba9cec982b9786db21e821bc3b`.

## Interfaces

- Binary: `build/release/ce-convert`
- Supported input: `.epub`, `.kepub`
- Supported output: `.txt`, `.txtz`, `.md`/`.markdown`

## Docs

AGENTS.md, README.md, ROADMAP.md, docs/architecture.md, docs/formats.md,
docs/markdown.md, docs/compatibility.md, docs/testing.md, NOTICE, LICENSE,
tests/conformance/README.md.

## Repository

Two commits: foundation (M1) and TOC/debug/determinism polish.
Working tree clean.
