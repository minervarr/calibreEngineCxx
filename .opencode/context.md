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
- Benchmark: MEE fixed-layout book, 3 MB, 114 spine documents, 114 images,
  ~0.2 s release, ~2.1 MB TXTZ output.
- Calibre 9.14 takes ~4 minutes and ~500 MB RSS on the same book.

## Next action

1. Add recorded conformance cases against installed calibre, starting with
   quick_start and a small reflowable EPUB.
2. Implement inline TOC from EPUB2 NCX / EPUB3 nav.
3. Tighten `--markdown-compat=calibre` whitespace/list parity.

## Known gaps

- Inline TOC is parsed as an option but not implemented.
- `--max-line-length` and `--debug-pipeline` are accepted but not implemented.
- `--markdown-compat=calibre` is structural, not byte-identical.
- No PDF/AZW3/MOBI/DOCX formats yet.
- Front matter values are not fully YAML-escaped.
