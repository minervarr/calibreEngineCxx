# Roadmap

Milestones have exit criteria, not dates.

## M0 — Foundation (done)

- Git repository, pinned submodules, CMake + Ninja presets
- `ce_core` library, CLI skeleton, option registry, logging
- Unit test target with Catch2
- AGENTS/README/ROADMAP and docs skeleton
- Done when `cmake --build --preset release` and `ctest --preset release` pass.

## M1 — EPUB → Markdown/TXT/TXTZ (done)

Core path is working. Remaining work:

- [x] ZIP reader/writer and EPUB container reader
- [x] OPF2/OPF3 metadata, manifest, spine, guide, cover
- [x] XHTML parsing via lexbor
- [x] CSS parser, selector matching and computed-style subset
- [x] Markdown renderer: headings, paragraphs, emphasis, lists, blockquotes,
      code, links, images, tables, rules
- [x] Plain text renderer
- [x] TXTZ writer with `index.txt`, `images/`, `metadata.opf`
- [x] Markdown bundle writer (`.md` + sidecar image directory)
- [x] YAML front matter option
- [x] DRM rejection
- [x] Unit tests for EPUB, Markdown, URL normalization
- [ ] Conformance corpus and recorded calibre outputs
- [x] Deterministic ZIP timestamps
- [x] Inline TOC
- [ ] `--max-line-length`
- [x] `--debug-pipeline` (raw input dump + final text)
- [ ] Full calibre-compatible Markdown mode (current mode is best-effort)
- [ ] Memory measurement and a repeatable benchmark script

Exit criteria:

- The exact MEE command produces complete text, images and metadata.
- Quick-start EPUB in `--markdown-compat=calibre` is within a documented
  tolerance of calibre, with all structural differences explained.
- Large-book conversion stays under 2 s and roughly 100 MB RSS.
- ASan/UBSan clean; malformed ZIP/XHTML inputs fail with clear errors.

## M2 — Markdown quality (next)

- GFM tables for simple tables (done), footnotes, definition lists
- Optional heading anchors and resolvable internal links
- Better list/blockquote prefixing and whitespace normalization
- Optional YAML front matter escaping and metadata controls
- `--markdown-compat=calibre` byte-level parity for the text path
- Search/replace and extra CSS if still needed

Exit criteria: the Markdown output is preferred over calibre's on the corpus
without losing any text.

## M3 — More inputs

- HTML, TXT, FB2, DOCX input
- Plain text formatting improvements
- Textile output if requested

Exit criteria: each new input has a conformance case and reuses the same Book
model without format-specific branches in the renderer.

## M4 — EPUB/KEPUB output

- EPUB 3 writer, KEPUB variant
- Round-trip tests against calibre

## M5 — Kindle formats

- AZW3/MOBI input (PalmDOC/HUFF-CDIC, KF8)
- AZW3 output (writer8-equivalent), then legacy MOBI if still wanted

## M6 — PDF and comics

- PDF input through poppler's `pdftohtml`/`pdftotext`
- CBZ/CBR to EPUB

## Out of scope

PDF output (requires a browser-class renderer), calibre GUI/database/devices,
online metadata fetching, recipes/news download, font subsetting, DRM removal,
LIT/LRF/PDB/SNB/RB/CHM/DjVu.
