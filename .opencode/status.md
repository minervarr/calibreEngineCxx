# Status

Updated: 2026-11-04

## Roadmap

`ROADMAP.md` now covers M11–M16: converter quality, rendering fidelity,
engineering baseline, inspection/validation, index/automation and the
application layer. Phase 0 is M13 guardrails (C2 CI, C1 resource limits, C6
option/docs sync, C5 machine-readable errors/logs, C7 baseline ledger). M13.1
(compression and hot-path performance) and C1a (DOM/XML depth limits) are done.
M9, M10 and M13.1 in this file are historical passes, not roadmap milestones.

## Build

- `cmake --preset release` + `cmake --build --preset release`: pass
- `cmake --preset dev` + `cmake --build --preset dev`: pass
- `ctest --preset release`: 194/194 pass
- `ctest --preset dev`: 194/194 pass
- `tools/check-all.sh`: pass (release + dev CTest, Python tool tests)
- Version: `ce-convert 0.2.0` (from `manifest.json`)
- Python build front end: `./scripts/build.sh` and `scripts/ce_builder.pyz` verified
- Python build-tool tests: 12 passed (`uv run --directory scripts pytest -q`)
- Optional Clang fuzz build (`build/fuzz`, `-DCE_BUILD_FUZZERS=ON`): pass
- Warning audit: GCC dev (ASan/UBSan, `-Werror`), GCC release and Clang dev
  clean builds report 0 compiler warnings; CMake configure is warning-free

## Runtime checks

- M17 semantic tables: `Team_Teaching…md` has 0 raw `<table>` tags; Excerpts
  1–4 are turn lists, glossary/schedule tables are lists, Tables 4.1/7.1 and
  10.1 are pipe tables, CEFR is a 30-row long-format table.
- M17 ASan conversion of the sample book exits 0; pandoc parses the final
  Markdown; deterministic TXTZ check passes.
- `tools/check-all.sh`: release/dev 206/206, Python 12/12.
- Quick-start EPUB: TXTZ with Markdown, inline TOC and images, exit 0.
- MEE EPUB: TXTZ with Markdown and 118 images, exit 0.
- Benchmark (`tools/bench.sh`, MEE level 1): 170 ms typical, ~14.7 MB peak RSS,
  ~2.96 MB TXTZ, 118 images after the fixed-layout pass.
- `ctest --preset release` and `ctest --preset dev`: 194/194 pass.
- ASan/UBSan quick-start and MEE conversions: exit 0.
- LeakSanitizer quick-start conversion: clean.
- Deterministic TXTZ: `tools/check-deterministic.sh` passes in CTest and
  manually on `layout.epub` and MEE.
- MEE fixed-layout review: title page hierarchy, page 9 reconstruction, page
  12 list, page 411-414 index columns, table page and page-image order checked.
- `fuzz_html` and `fuzz_epub`: 3 s smoke runs, no crash.
- All six quick-start books parse with `pandoc -f gfm`; `layout.epub` and MEE
  also parse with pandoc.

## M2 conformance foundation

- `tests/corpus/quick_start`: six calibre 9.14 quick-start EPUBs.
- `tests/corpus/synthetic`: generated semantics, encoding, malformed, styles,
  paths, layout and formatting EPUBs.
- `tests/corpus/expected`: recorded calibre text, input SHA-256, image SHA-256
  and canonicalized metadata.
- `tools/record.sh` records a case.
- `tools/conformance.sh` compares normalized text and image hashes by default,
  supports `--strict`, `--metadata`, `--keep`, `--ours` and `--calibre`.
- All six quick-start books pass visible-text parity against recorded calibre
  output (`tools/conformance.sh --recorded --text`).
- Image hashes match on all six quick-start books.
- `tools/validate-markdown.sh` parses generated Markdown with pandoc or cmark.
- `tools/check-synthetic.sh` asserts golden markers for the synthetic corpus.
- `styles.epub` covers stylesheet order, media queries, local imports,
  @supports, custom properties/var(), shorthands, line-through, super/sub,
  visibility overrides and pre-line.
- `tools/check-golden.sh` performs exact Markdown/TXT diffs against
  `tests/corpus/golden` and verifies image sidecars.
- `tools/update-golden.sh` regenerates those files after intentional changes.
- `tools/check-cli.sh` covers extension inference, short options, front matter,
  metadata overrides, image directories, warnings and rejected options.
- `tools/check-all.sh` runs the release and dev builds, both CTest suites and
  the Python build-tool tests.
- CSS cascade tests cover `!important`, inline styles, specificity, source
  order, media queries, shorthand and units. The cascade bug where
  `!important` lost to inline styles is fixed.
- Writer and metadata tests cover newlines, encodings, raw image copy, TXTZ,
  Markdown bundles, `unique-identifier` selection and XML escaping.
- Renderer tests cover exact block structure and the plain-text contract.

## Performance implementation notes

- Image manifest entries keep the raw ZIP payload (method 8 DEFLATE stream or
  method 0 stored bytes) plus CRC and sizes. `.txtz` copies them through
  `MZ_ZIP_FLAG_COMPRESSED_DATA`; `.md` inflates one image at a time.
- Image payloads are CRC-verified before writing. A slicing-by-8 CRC helper
  is used for the verification pass.
- Fonts, search indexes and other non-rendered resources are skipped unless
  `--debug-pipeline` requests a full dump.
- `.txt` output does not load image payloads.
- TXTZ text/metadata use compression level 3; images are not recompressed.
- ZIP name lookup uses an ASCII case-insensitive index.

## M2 implementation notes

- Encoding detection: BOM, XML declaration, HTML meta charset and CSS
  `@charset`; `--input-encoding` override; cp1252/Latin-1 decoding.
- GFM: same- and cross-document footnotes with global numbering, definition
  lists, complex tables as HTML, figures/captions, MathML and inline SVG raw
  HTML, and raw inline HTML for sub/sup/ruby/mark/ins.
- Footnote indexing is a separate read-only pass; one DOM is alive at a time.
- GFM escaping covers `~`, `=`, ordered-list markers and backtick code spans.
  Image alt text escapes `[`, `]`, `*`, `_` and backslashes.
- Inline code and images synchronize emphasis, so italic does not leak across
  sibling inline elements.
- `metadata.opf` selects the OPF `unique-identifier`, emits its `id`, includes
  `dc:TitleSort`, and formats series indexes with the classic locale.
- CSS: `text-transform`, all `white-space` values, `list-style`/`-type`, and
  the `hidden` attribute. The cascade is per declaration: `!important`, inline
  styles, specificity and source order are ordered explicitly, and media
  queries are shared with HTML media attributes. `margin` two-value shorthand
  uses the first value for both vertical sides. Page-break CSS and
  pseudo-element content are documented as dropped; see the CSS style-fidelity
  section for later additions.
- CLI: `--max-line-length`, `--force-max-line-length`, `--extra-css` and
  `--filter-css` work. `--smarten-punctuation`,
  `--remove-paragraph-spacing`, `--insert-blank-line` and `--search-replace`
  are rejected explicitly. Textile is no longer advertised.
- Robustness: ZIP entry size cap, encrypted-entry rejection, truncated ZIP,
  missing manifest id, empty spine fallback and DRM tests.
- Debug dumps refuse absolute or `..` archive paths.

## CSS style fidelity

- Linked stylesheets and `<style>` blocks are collected in document order;
  print-only links do not consume a stylesheet href.
- One shared media-query evaluator handles comma lists, `not`, `only`, `all`,
  `screen`, `print` and unknown features.
- `visibility` is inherited and a descendant can restore `visibility: visible`;
  `display: none` still removes the subtree.
- `capitalize` keeps apostrophes (ASCII and U+2019) word-internal.
- `white-space` distinguishes normal, nowrap, pre, pre-wrap, pre-line and
  break-spaces; `pre-line` collapses spaces but keeps newlines.
- `font`, `list-style`, `text-decoration` and `margin` shorthands expand in
  cascade order.
- `line-through` renders `~~…~~` in GFM; `vertical-align: super|sub` renders
  raw `<sup>`/`<sub>`.
- Open emphasis, italic and strike-through markers use a stack, so mixed
  transitions stay balanced.
- `inherit`, `initial`, `unset` and `revert` are resolved for supported
  properties; `revert` uses the stored UA style.
- Custom properties cascade, inherit and resolve through `var()` with nested
  references and fallbacks. Values are copy-on-write and only allocated when
  used.
- `@supports` evaluates its boolean structure; each feature query counts as
  supported. Local `@import` loads manifest stylesheets recursively with a
  depth limit and honours the import media query.
- `html` is computed before `body`, so root-level custom properties and font
  settings inherit correctly.
- `--debug-pipeline` writes `styles/documents.tsv` with one row per element.

## Format fidelity and fixed layout

- Block spacing: one blank line between structural blocks; margin-derived blank
  lines and empty spacer blocks are gone. `tidy()` is fence-aware and preserves
  blank lines inside fenced code.
- Multi-paragraph and nested list items use a sub-writer and marker-width
  continuation indentation. Empty items are skipped.
- Simple table cells and definition terms preserve inline Markdown; the HTML
  table fallback preserves safe inline markup.
- CSS now carries `position`, offsets, width/height, line-height, text-align,
  text-indent and font-family hints. Family names infer bold/demi/light and
  italic when no `font-weight`/`font-style` is set.
- `src/output/layout.cpp` is a DOM-free geometry layer: span sorting, baseline
  line grouping, column/row reading order, paragraph/heading/title-page/list/
  verse/table classification and page-furniture suppression.
- Fixed-layout pages are detected from `rendition:layout=pre-paginated` or a
  conservative explicit-page-box heuristic. The full-page image is emitted
  before the reconstructed text.
- MEE verification: title page uses `h1`/`h2` with plain edition/author;
  page 9 produces `# Chapter 1 Starting out`, `## 1 Classrooms at work`,
  `### Task 1.1 Classroom snapshots`; page 12 produces hanging-indent bullets;
  pages 411-414 produce three-column index line blocks; the table page produces
  a GFM table; page numbers and repeated running headers are absent.
- `layout.epub` and `formatting.epub` cover fixed layout, block hygiene, tables,
  verse and ASCII art.
- Dev ASan/UBSan suite: 163/163 pass. Release suite: 163/163 pass.

## Known limitations

- `text-transform` maps ASCII letters only.
- Ordered `list-style-type` values other than decimal keep decimal markers.
- CSS `::before`/`::after` content is not evaluated.
- CSS underline, colours, backgrounds, borders, `letter-spacing`, page breaks
  and `calc()` are ignored.
- Fixed-layout reconstruction is geometric: pages mixing single-column prose
  with a multi-column block can linearize imperfectly; complex infographics
  become readable text blocks. No OCR.
- `@supports` cannot distinguish supported features; `@import` cannot load
  outside the manifest.
- Footnote content containing further notes is not re-indexed.
- `--markdown-compat=calibre` remains normalized, not byte-identical.

## Interfaces

- Binary: `build/release/ce-convert`
- Supported input: `.epub`, `.kepub`
- Supported output: `.txt`, `.txtz`, `.md`/`.markdown`

## Docs

AGENTS.md, README.md, ROADMAP.md, docs/architecture.md, docs/formats.md,
docs/markdown.md, docs/markdown-quality.md, docs/compatibility.md,
docs/testing.md, NOTICE, LICENSE, tests/corpus/README.md,
tests/corpus/synthetic/README.md, tests/fuzz/README.md,
scripts/src/calibre_engine_build, scripts/tests.

## Repository

M2, the test-hardening M6 work, the CSS style-fidelity pass, the format
fidelity / fixed-layout pass and M9–M13.1 are committed on main in
`Finish text pipeline, fidelity passes and zlib-ng optimization`.
M3–M5 are not started.

## M9: Content restoration and pipe tables

- `HtmlDoc::parse` unwraps `epub:type="pagebreak"` elements after parsing. A
  self-closing marker no longer swallows the text and blocks that follow it;
  this restores 24 headings, page-opening paragraphs, 369 authorless
  reference lines and the Appendix A CEFR table in the Team Teaching book.
- Backlink anchors reduce to their text instead of being dropped. Reference
  authors, footnote bodies and table captions are preserved.
- Pipe tables now emit `<caption>` as a paragraph line, use an empty header row
  when the source has no `<th>`, keep paragraph/list boundaries as `<br>`, use
  the widest row, and collect only the table's own rows.
- Regression tests: 9 new renderer cases. Dev and release suites: 172/172.
- Team Teaching book: 185/185 source headings present; no authorless reference
  lines; Excerpt 3 and Table 10.1 captions present; schedule and Table 10.1
  cells keep their line breaks.
- MEE benchmark: 174 ms, ~14.7 MB peak RSS, 118 images.

## M10: Semantics-preserving optimization

- CSS rules are indexed by the rightmost simple selector (tag/id/class/
  universal). Every rule and declaration stays in the cascade; matching uses
  `lxb_selectors_match_node` only on candidates. Selector matches dropped from
  ~1.95M to ~258k on the Team Teaching book.
- Consecutive spine documents with the same stylesheet sequence reuse the
  parsed sheets and rule index (`prepare_reusing`). The Team Teaching book
  parses its 234-rule template once instead of once per chapter.
- Known properties are classified into a `Property` enum at parse time; every
  declaration is retained, including unknown ones, which keep their previous
  no-op cascade behavior.
- `HtmlDoc::Node` now exposes `tag_view`, `attr_view` and `text_view`; hot
  paths avoid owning-string copies. The void-tag set is a `constexpr` array.
- GCC is required (gcc/g++). CMake selects gcc/g++ by default; the release
  preset uses O3+LTO and `-fno-plt`. `tools/pgo.sh` builds an optional GCC
  PGO+LTO binary from the bundled corpus.
- Output is byte-identical to the pre-optimization build on Level 1, Level 2
  and Team Teaching, and on the golden corpus.
- Dev and release suites: 175/175. `tools/check-all.sh`, deterministic output
  and pandoc pass; ASan/UBSan conversions pass.
- Benchmarks: Team Teaching ~60 ms (was ~98 ms), ~17.0 MB RSS (was ~17.9 MB);
  MEE Level 1 ~133 ms (was ~158 ms), ~14.4 MB RSS. GCC PGO+LTO is within
  run-to-run noise on this book (~122–136 ms) and remains optional.

## M13.1: Compression and hot-path performance

- zlib-ng 2.3.3 is pinned at `third_party/zlib-ng` (zlib license; `NOTICE`,
  `third_party/README.md` and `AGENTS.md` updated). miniz keeps ZIP container
  reading/writing; zlib-ng owns raw DEFLATE, inflate and CRC-32.
- `src/core/deflate.{hpp,cpp}` wraps raw deflate, exact-size inflate and a
  streaming verify path (64 KiB buffer, aborts past the ZIP-declared size).
  `ce::crc32` now calls `zng_crc32_z` with runtime CPU dispatch.
- `ZipReader::read` inflates text with zlib-ng and verifies CRC; `ZipWriter`
  precompresses text with zlib-ng and writes `MZ_ZIP_FLAG_COMPRESSED_DATA`.
  Images keep the existing compressed-payload pass-through.
- Compression level stays 3. MEE TXTZ grew from 4,185,745 to 4,187,894 bytes
  (+0.05%); extracted text and image bytes are byte-identical to the pre-change
  output. Deterministic repeat runs still match.
- HTML/XML trees are validated iteratively after parsing (`TreeLimits`,
  default depth 512 / 500k nodes). A limit breach throws `ce::LimitError`,
  which is rethrown instead of being downgraded to a per-document warning.
  `descendants_local`, `text_of`, `unwrap_pagebreaks` and `find_element` are
  iterative. The 10k-deep XHTML and 100k-deep container.xml inputs that
  previously SIGSEGV now exit 1 with an actionable message.
- New tests: `test_limits` (7 cases), `test_compression` (11 cases), plus
  `fuzz_deflate` and a 600-deep `fuzz_html` seed.
- C++ hot-path work: CSS insertion sort for small match sets, map/vector
  reserve, reusable tag/id/class scratch string; Markdown stylesheet signature
  is a 128-bit fingerprint instead of a full CSS copy (collision risk is
  negligible; text output hashes unchanged); output buffers and manifest
  indexes are reserved/build once; per-element `lower_ascii` allocations in
  visibility, verse and raw-HTML paths are gone.
- Visible-content/compute memoization was profiled and deferred: the remaining
  fixed-layout cost is CSS parsing/layout geometry, not repeated subtree
  scans, so the extra cache did not show a repeatable win.
- `tools/bench.py` records median/p95 and exact per-run peak RSS via `wait4`.
  The `profile` preset (`-O2 -g -pg`, LTO off) feeds gprof.
- Benchmarks (MEE, 9 runs, 2 warmups): TXTZ 54.4 ms → 40–45 ms median
  (~18–22%), 16.9 MB → 17.4 MB peak RSS; MD 44.8 ms → ~41–44 ms; TXT 30.0 ms →
  ~30.5 ms (noise). Level 1 MD 115.3 ms → ~98–109 ms; Level 2 MD 116.1 ms →
  ~105–109 ms.
- Verification: release 194/194, dev ASan/UBSan 194/194, golden and
  deterministic checks pass, `fuzz_html`/`fuzz_epub`/`fuzz_deflate` 3 s smoke
  runs pass. C1 aggregate ZIP/text budgets remain open; this pass only added
  the tree-depth/node limits.
- Review fixes after the first green run: OPF-escaping hrefs now key images and
  footnotes by `archive_path` (nested-book images/footnotes no longer drop);
  oversized directory-flagged ZIP entries are rejected before allocation;
  `index_footnotes` rethrows `LimitError`; imported stylesheets are registered
  once; `unwrap_pagebreaks` bounds moved-child traversal to the moved range;
  the empty-DEFLATE CRC error is no longer double-wrapped. Added regression
  tests for nested images/footnotes, directory-flagged ZIP entries and the
  href resolution cases (194/194).
- Review round 2: image href aliases moved out of the archive-key map (an
  OPF-relative href can equal another image's archive path); `used_images`
  stays a set of manifest hrefs and `collect_images` checks only that contract.
  The directory-flag ZIP regression now uses a method-8 payload and asserts
  both the "too large" size-cap message and the "directory with a payload"
  branch. MEE output remains byte-identical to the pre-M13.1 text/image set.
