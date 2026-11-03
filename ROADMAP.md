# Roadmap

Milestones have exit criteria, not dates.

**No, the whole engine is not done.** Only M0 and M1 are complete. M2 is the
next milestone; M3–M6 have not been started. "Port calibre" remains a
multi-milestone project, and the out-of-scope list is deliberate.

## Status at a glance

| Milestone | Status |
| --- | --- |
| M0 — Foundation | **Done** |
| M1 — EPUB → Markdown/TXT/TXTZ | **Done** |
| M2 — Markdown quality and conformance | **Next** |
| M3 — More inputs (HTML/TXT/FB2/DOCX) | Not started |
| M4 — EPUB/KEPUB output | Not started |
| M5 — AZW3/MOBI | Not started |
| M6 — PDF input and comics | Not started |

## M0 — Foundation (done)

- Git repository, pinned submodules, CMake + Ninja presets
- `ce_core` library, CLI skeleton, option registry, logging
- Unit test target with Catch2
- AGENTS/README/ROADMAP and docs
- Done when `cmake --build --preset release` and `ctest --preset release` pass.

## M1 — EPUB → Markdown/TXT/TXTZ (done)

Implemented and verified:

- [x] ZIP reader/writer and EPUB container reader
- [x] OPF2/OPF3 metadata, manifest, spine, guide, cover
- [x] XHTML parsing via lexbor
- [x] CSS parser, selector matching, computed-style subset
- [x] Markdown renderer: headings, paragraphs, emphasis, lists, blockquotes,
      code, links, images, tables, rules, scene-break margins
- [x] Plain text renderer
- [x] TXTZ writer with `index.txt`, `images/`, `metadata.opf`
- [x] Markdown bundle writer (`.md` + sidecar image directory)
- [x] YAML front matter
- [x] DRM rejection
- [x] NCX/EPUB3 nav parsing and inline TOC
- [x] Deterministic ZIP timestamps
- [x] `--debug-pipeline` raw input/final text dump
- [x] Unit tests for EPUB, CSS, Markdown, options and URLs
- [x] Conformance harness script and manual quick-start/MEE comparison
- [x] Benchmark script (`tools/bench.sh`)

Evidence:

- Release and ASan/UBSan builds pass.
- `ctest --preset release`: 9/9 pass; `ctest --preset dev`: 9/9 pass.
- LeakSanitizer clean on quick-start conversion.
- MEE book: ~0.2 s, 114 images, ~2.1 MB TXTZ; calibre 9.14 takes minutes.
- Deterministic TXTZ: repeated runs have identical SHA-256.

Exit criteria status:

- [x] The exact MEE command produces complete text, images and metadata.
- [x] Quick-start EPUB differences from calibre are documented; the text is
      structurally equivalent.
- [x] Large-book conversion stays under 2 s.
- [~] RSS target (~100 MB) was not measured; only wall time was recorded.
- [x] ASan/UBSan clean.
- [~] `--markdown-compat=calibre` is best-effort, not byte-identical.
- [~] Recorded conformance corpus is not committed; the harness exists.

The remaining conformance work is M2, not an M1 regression.

## M2 — Markdown quality and conformance (next)

- [x] GFM tables for simple tables
- [x] Inline TOC, deterministic output, front matter (delivered in M1)
- [ ] Recorded conformance corpus with normalized calibre outputs
- [ ] `--markdown-compat=calibre` byte-level text parity for quick-start
- [ ] Heading anchors or a documented decision to drop internal links
- [ ] Footnotes and definition lists
- [ ] Better list/blockquote whitespace normalization in calibre mode
- [ ] `--max-line-length` / `--force-max-line-length`
- [ ] Evaluate Textile output
- [ ] Search/replace and extra CSS if still needed

Exit criteria: the Markdown output is preferred over calibre's on the corpus
without losing text, and every remaining CLI/output difference is documented.

## M3 — More inputs

- HTML input
- TXT input (encodings, chapter detection)
- FB2 input
- DOCX input
- Plain text formatting improvements
- Textile output if requested

Exit criteria: each input has a conformance case and reuses the same `Book`
model without format-specific branches in the renderer.

## M4 — EPUB/KEPUB output

- EPUB 3 writer
- KEPUB variant
- Round-trip tests against calibre

Exit criteria: a valid EPUB 3 that calibre can read back without structural
loss.

## M5 — Kindle formats

- AZW3/MOBI input (PalmDOC/HUFF-CDIC, KF8)
- AZW3 output (writer8-equivalent)
- Legacy MOBI output only if still wanted

Exit criteria: AZW3 round-trip preserves text, images and TOC; output opens in
calibre's reader.

## M6 — PDF and comics

- PDF input through poppler's `pdftohtml`/`pdftotext`
- CBZ/CBR to EPUB

Exit criteria: PDF text extraction reuses the existing reflow/text pipeline and
comic input produces a valid image-based EPUB.

## Out of scope

PDF output (requires a browser-class renderer), calibre GUI/database/devices,
online metadata fetching, recipes/news download, font subsetting, DRM removal,
LIT/LRF/PDB/SNB/RB/CHM/DjVu.
