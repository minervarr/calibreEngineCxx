# Context

## Goal

Build a fast native C++17 implementation of calibre's `ebook-convert` text
pipeline, starting with EPUB → Markdown/TXT/TXTZ including images.

## Current state

- Repository initialized with pinned submodules.
- Release and ASan/UBSan builds pass.
- Unit tests: 7 passing.
- EPUB reader handles OPF2/OPF3, spine, metadata, cover, DRM rejection.
- Markdown/plain renderers work; CSS subset resolves display, emphasis, sizes
  and margins.
- TXT/TXTZ/Markdown writers work; TXTZ includes images and metadata.opf.
- Deterministic ZIP mode produces identical archives across runs.
- Inline TOC from EPUB2 NCX / EPUB3 nav.
- `--debug-pipeline` dumps raw manifest input and final text.
- Conformance script `tools/conformance.sh` compares against installed calibre.
- Benchmark: MEE fixed-layout book, 3 MB, 114 spine documents, 114 images,
  ~0.2 s release, ~2.1 MB TXTZ output.
- Calibre 9.14 takes ~4 minutes and ~500 MB RSS on the same book.

## Next action

1. Record a small conformance corpus with `tools/conformance.sh`.
2. Tighten `--markdown-compat=calibre` whitespace/list parity.
3. Evaluate `--max-line-length` or remove it from the accepted surface.

## Known gaps

- `--max-line-length` is accepted but not implemented.
- `--markdown-compat=calibre` is structural, not byte-identical.
- No PDF/AZW3/MOBI/DOCX formats yet.
