# Context

## Goal

Make EPUB → Markdown the production-quality path of a fast native C++17
reimplementation of calibre's `ebook-convert` text pipeline.

## Current state

M1 and M2 are complete. The test-hardening pass (M6), the CSS style-fidelity
pass (M7), the format-fidelity / fixed-layout pass (M8), the content-restoration
/ pipe-table pass (M9) and the semantics-preserving optimization pass (M10) are
implemented and verified in the working tree; M3–M5 are not started.

- Release and ASan/UBSan builds pass; `ctest` 194/194, including recorded
  conformance, exact golden output, synthetic corpus, CLI, writer/metadata,
  CSS cascade, layout geometry, style mapping and pandoc checks.
  `tools/check-all.sh` passes.
- Builds are warning-free: the dev preset enables `CE_WARNINGS_AS_ERRORS`;
  miniz's unused zlib aliases are disabled and lexbor headers are `SYSTEM`.
- Version is `0.2.0`.
- EPUB reader handles OPF2/OPF3, spine (including `linear="no"`), metadata,
  cover, NCX/nav TOC, DRM rejection and a ZIP entry size cap. Image payloads
  stay compressed until an output writer needs them.
- zlib-ng 2.3.3 supplies raw DEFLATE, inflate and hardware CRC-32; miniz keeps
  the ZIP container. `ce::LimitError` and iterative `TreeLimits` validation
  (depth 512, 500k nodes) close the deep-nesting stack-overflow path.
- Markdown: headings, lists, tables (semantic transcript/key-value/data/matrix
  rendering), definition lists, same- and cross-document footnotes, figures,
  MathML, inline SVG, ruby and sub/sup raw HTML.
- GFM escaping covers `~`, `=`, ordered-list markers and backtick code spans.
- CSS subset includes document-order stylesheets, media queries, `@supports`,
  local `@import`, CSS-wide keywords, custom properties/`var()`, `display`,
  `visibility`, font properties and the `font` shorthand, margins,
  `white-space` values, `text-transform`, `list-style`/`list-style-type`,
  `text-decoration: line-through`, `vertical-align: super|sub`, positioning
  offsets, width/height, line-height, text-align, text-indent and font-family
  hints.
- CLI: `--max-line-length`, `--force-max-line-length`, `--extra-css`,
  `--filter-css`; unimplemented calibre options are rejected explicitly.
- Fuzz targets live in `tests/fuzz` and build with Clang on request.
- A stdlib-only Python build front end (`scripts/build.sh`,
  `scripts/ce_builder.pyz`) wraps the CMake presets; `manifest.json` is the
  version source and CMake generates `ce/version_generated.hpp`.
- MEE benchmark after the fixed-layout pass: 170 ms, ~14.7 MB peak RSS, 118
  images. Images stay compressed between the input and output ZIPs; TXTZ copies
  raw DEFLATE streams after CRC verification.
- M13.1 benchmark (MEE, `tools/bench.py`): TXTZ 54.4 ms → 40–45 ms median,
  ~17 MB peak RSS; MD 44.8 ms → 43.8 ms; output text/image bytes unchanged.
- Fixed-layout reconstruction: `rendition:layout=pre-paginated`, positioned
  spans, geometry lines, title pages, heading levels, lists, text tables,
  column/index reading order, page-furniture removal and page images first.
- `layout.epub` and `formatting.epub` are in the synthetic corpus; release
  suite 194/194, dev suite 194/194.
- M9 restores content silently dropped by self-closing pagebreak markers and
  backlink anchors, and fixes pipe-table captions, headers, cell line breaks
  and column widths. 9 new renderer regression cases.
- M10 indexes CSS rules by their rightmost selector, reuses parsed sheets and
  the rule index across documents with the same stylesheet sequence, classifies
  known properties for dispatch without dropping any declaration, and uses DOM
  views in hot string paths. Output is byte-identical to the pre-M10 build.
- M17 reader-first tables: a DOM-free classifier/grid in
  `src/output/table.cpp`; transcripts and headerless key/value tables become
  lists, data tables become pipe tables with combined headers, matrices become
  long-format tables, and only block-content cells keep HTML. Release/dev
  `ctest` 206/206, `tools/check-all.sh` passes.
- GCC is required (gcc/g++): CMake selects gcc/g++ by default, the release
  preset uses O3+LTO and `-fno-plt`, and `tools/pgo.sh` is GCC-only.
- M10 benchmarks: Team Teaching ~60 ms (was ~98 ms), MEE Level 1 ~133 ms (was
  ~158 ms). GCC is required; release uses O3+LTO and `-fno-plt`.
  `tools/pgo.sh` builds an optional GCC PGO+LTO binary; it is within run-to-run
  noise on MEE and is not the default.
- All six quick-start books pass visible-text parity and image-hash parity;
  output parses with pandoc.

## Next action

The M2, M6–M10 and M13.1 work is committed on main (`Finish text pipeline,
fidelity passes and zlib-ng optimization`). Continue the expanded roadmap in
`ROADMAP.md` with M13 guardrails: C2 CI, C1 aggregate resource budgets
(ZIP/text/spine/CSS; tree depth and node limits are done), C6 option/docs sync,
C5 machine-readable errors/logs and C7 baseline ledger. M11 converter quality
and M12 fidelity follow. M9/M10/M13.1 in this file are historical passes, not
roadmap milestones.

## Known gaps

- `text-transform` is ASCII-only.
- Non-decimal ordered `list-style-type` keeps decimal markers.
- CSS pseudo-element `content` is not evaluated.
- CSS underline, colours, backgrounds, borders, `letter-spacing`, page breaks
  and `calc()` are ignored.
- Fixed-layout reconstruction is geometric. Pages mixing single-column prose
  with a multi-column block can linearize imperfectly; complex infographics
  become readable text blocks. No OCR.
- `@supports` treats every feature query as supported; `@import` is limited to
  manifest stylesheets.
- Footnote content containing further notes is not re-indexed.
- `--markdown-compat=calibre` is normalized, not byte-identical.
- No HTML/TXT/FB2/DOCX input, EPUB/AZW3/MOBI output or PDF support yet.
