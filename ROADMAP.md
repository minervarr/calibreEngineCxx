# Roadmap

Milestones have exit criteria, not dates. This file is the single source of truth
for scope and status. `.opencode/todo.md` is execution detail, not a second
roadmap.

**The engine is not a complete calibre port.** M0, M1, M2, M7 and M8 are done.
M3–M6 are the format tracks; M11–M16 are the quality, tooling and application
tracks. All items in this file are in scope. Sequence is dependency-driven, not
priority-driven. M9 and M10 are historical internal optimization passes recorded
in `.opencode/status.md`; new roadmap work starts at M11.

## Status at a glance

| Milestone | Scope | Status |
| --- | --- | --- |
| M0 — Foundation | Repository, build, tests, docs | **Done** |
| M1 — EPUB → TXT/TXTZ/Markdown baseline | Working vertical slice | **Done** |
| M2 — EPUB → Markdown, polished | Quality, fidelity, conformance, hardening | **Done** |
| M7 — CSS style fidelity | Cascade, media, shorthands, custom properties | **Done** |
| M8 — Format fidelity and fixed layout | Block hygiene, geometry reconstruction, page images | **Done** |
| M13 — Engineering baseline | CI, limits, API, packaging, measurement | Planned, first |
| M11 — Converter quality | Links, TOC, chapters, metadata, output shapes | Planned |
| M12 — Rendering fidelity | CSS, layout, SVG, EPUB3 semantics | Planned |
| M14 — Inspection and validation | `ce-inspect`, `ce-check` | Planned |
| M15 — Index and automation | Index/search, batch, diff, serve | Planned |
| M4 — EPUB/KEPUB output | EPUB 3 writer, polish, split, merge | Planned |
| M3 — More inputs | HTML/TXT/FB2/DOCX | Planned |
| M6 — PDF and comics | Poppler-based PDF input, CBZ/CBR | Planned |
| M5 — Kindle formats | MOBI/AZW3 input and output | Planned, last format |
| M16 — Application layer | Catalog DB, viewer, bindings | Planned, last |

## Optimization contract

Every item starts with a measurement and a test, not with code. A section is
only `optimized` when every item in it is `verified` and the section evidence is
recorded in the tracking table.

### Status vocabulary

| Status | Meaning |
| --- | --- |
| `todo` | Not started. |
| `red` | Baseline recorded and a failing test, fixture or benchmark committed. |
| `green` | The targeted test passes; implementation is local to the item. |
| `verified` | Release and dev suites, conformance/golden/determinism checks and sanitizer runs pass. |
| `optimized` | Verified, benchmark target met where applicable, docs and option matrix updated. |
| `blocked` | Waiting on a dependency or a decision; the blocker is written down. |

### Definition of optimized

1. **Baseline.** Record the command, input, output hash, elapsed time and peak RSS.
2. **Regression test.** A unit, golden, conformance, CLI or fuzz case must fail before the change.
3. **Implementation.** Smallest change that passes the test; no unrelated refactor.
4. **Verification.** `ctest --preset release`, `ctest --preset dev`, plus the relevant conformance, golden or synthetic check.
5. **Evidence.** Test names, commands, hashes and before/after numbers go in the tracking table or a linked file.
6. **Docs.** Update `docs/markdown-quality.md`, `docs/compatibility.md` or `docs/formats.md` in the same change.

Phase 0 gate: M13's C1, C2, C5, C6 and C7 must be green before any feature item
in M11, M12, M14, M15 or M4 starts.

### Test gate by area

| Area | Required gate |
| --- | --- |
| Parser/reader | Unit test in `tests/unit`, fuzz smoke, conformance text parity |
| Renderer | Golden corpus, `tools/validate-markdown.sh`, text-coverage test |
| CSS | `tests/unit/test_css*`, synthetic `formatting.epub` |
| Fixed layout | `tests/unit/test_layout.cpp`, `layout.epub` golden |
| CLI/options | `tools/check-cli.sh`, option/docs sync test |
| Writer/format | Round-trip fixture, calibre read-back, optional `epubcheck` |
| Tools/API | CLI fixture tests, JSON schema test, exit-code test |
| Performance | `tools/bench.sh`, peak RSS, deterministic output hash |
| Security | Zip-bomb/path-traversal tests, resource-limit tests, fuzz smoke |

## Optimization tracking

A section is `optimized` only when every item in it is `verified` and the
evidence is recorded. Update this table only with evidence; an empty box is not
progress.

| Section | Milestone | Items | Owner | Baseline | Test | Impl | Verified | Optimized | Evidence |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Engineering baseline | M13 | C1–C9 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| Converter quality | M11 | A1–A12 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| Rendering fidelity | M12 | B1–B8 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| Inspection/validation | M14 | D1–D2 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| Index/automation | M15 | D3–D6 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| EPUB toolchain | M4 | E1–E2 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| More inputs | M3 | E3 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| PDF/comics | M6 | E4 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| Kindle | M5 | E5 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |
| Application layer | M16 | E6 | — | [ ] | [ ] | [ ] | [ ] | [ ] | — |

### Measurement ledger

C7 owns the canonical baseline. Record the raw command, output hash, time and
peak RSS with `tools/bench.sh`. Until C7, the latest numbers in
`.opencode/status.md` are the reference; re-record them before using them as an
optimization claim.

| Corpus | Command | Time | Peak RSS | Output hash | Date |
| --- | --- | --- | --- | --- | --- |
| MEE Level 1 fixed layout | `tools/bench.sh` | ~133 ms | ~14.4 MB | record | 2026-11-04 |
| Team Teaching | `tools/bench.sh` | ~60 ms | ~17.0 MB | record | 2026-11-04 |
| Quick-start corpus | `tools/check-all.sh` | record | record | record | — |

## Delegation lanes

| Lane | Owns | Notes |
| --- | --- | --- |
| L1 Core I/O | `src/core/{crc32,encoding,error,log,url,zip}.cpp`, matching headers | ZIP, encoding, paths, errors |
| L2 EPUB reader | `src/formats/epub.cpp`, `include/ce/epub.hpp` | Read-only `Book` model |
| L3 HTML/CSS | `src/core/{html,css}.cpp`, matching headers | Lexbor, cascade, computed style |
| L4 Renderers/layout | `src/output/*`, `include/ce/markdown.hpp`, `include/ce/txtz.hpp` | Markdown, text, layout, writers |
| L5 CLI/tools | `src/cli/main.cpp`, `tools/*`, `scripts/*` | Options, scripts, harness |
| L6 Tests/corpus | `tests/*` | Unit, golden, conformance, fuzz |
| L7 Docs | `docs/*`, `README.md` | Contract and option matrix |
| L8 EPUB writer | New files under `src/formats/`, new headers | Created in M4 |

Rules:

- One agent owns a lane at a time. L6 and L7 can run alongside any lane.
- Cross-lane interface changes: Commander edits the interface first, then agents work.
- Workers do not edit `ROADMAP.md`; they return evidence and Commander updates the tracking table.
- A worker that needs a new dependency, public API change or output change stops and reports it.

## M0 — Foundation (done)

- Git repository, pinned submodules, CMake + Ninja presets
- `ce_core` library, CLI skeleton, option registry, logging
- Unit test target with Catch2
- AGENTS/README/ROADMAP and docs
- Done when `cmake --build --preset release` and `ctest --preset release` pass.

## M1 — EPUB → TXT/TXTZ/Markdown baseline (done)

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
- M1 baseline: `ctest` 9/9. Current suite: 20/20, including the quick-start
  conformance test.
- LeakSanitizer clean on quick-start conversion.
- MEE book: ~0.10 s, 118 images, ~3.0 MB TXTZ; calibre 9.14 takes minutes.
- Deterministic TXTZ: repeated runs have identical SHA-256.
- All six calibre quick-start books pass visible-text and image-hash parity;
  remaining differences are whitespace, blank-line policy and TOC marker
  spacing.

M1 limitations, resolved during M2:

- The conformance corpus is committed under `tests/corpus`; synthetic cases are
  in `tests/corpus/synthetic`.
- `--markdown-compat=calibre` is structural, not byte-identical.
- RSS on a ~100 MB corpus was not measured.
- `--max-line-length` is implemented with `--force-max-line-length`.

## M2 — EPUB → Markdown, polished (done)

**Goal:** make EPUB to Markdown the production-quality path. Correct text,
correct structure, valid Markdown, honest options, robust failure modes.

### M2.1 — Quality contract and corpus

- [x] Define the Markdown quality contract in `docs/markdown-quality.md`
- [x] Commit small redistributable EPUB corpus cases (quick-start set)
- [x] Add synthetic cases for footnotes, definitions, tables, figures, ruby,
      math, SVG, encodings, malformed XHTML and DRM
      (`tests/corpus/synthetic`, `tests/unit`)
- [x] Record normalized calibre 9.14 outputs, image hashes and metadata
- [x] Upgrade `tools/conformance.sh`: retain failed work dirs, compare image
      hashes and metadata, support strict, text-only and recorded modes
- [x] Add conformance checks that do not require calibre
      (`--recorded` plus a CTest case)

### M2.2 — Encoding and text correctness

- [x] Detect BOM, XML declaration and HTML `<meta charset>`
- [x] Support explicit `--input-encoding`
- [x] Add Windows-1252/Latin-1 fallback for declared legacy content
- [x] Add a visible-text coverage test that catches silent text loss
      (calibre quick-start corpus, `--text` comparison)
- [x] Decide and test the `linear="no"` spine policy (include non-linear items)
- [x] Normalize or preserve NBSP/soft hyphen deliberately (preserve both)

### M2.3 — Semantic structures

- [x] Same-document GFM footnotes with global numbering
- [x] Footnotes in separate spine documents
- [x] Definition lists
- [x] Complex tables: HTML fallback instead of flattened text (superseded by
      the semantic table renderer, M17)
- [x] Figures and captions
- [x] `sub`, `sup`, `ruby`, `mark`, `ins`
- [x] MathML and inline SVG: preserve as raw HTML or document the loss
- [x] Internal links: drop them, matching calibre, and document the decision
- [x] Inline TOC links only if real anchors exist; otherwise keep titles

### M2.4 — Markdown correctness

- [x] Escape `~`, `|`, `=`, leading ordered-list numbers and code-span backticks
- [x] Fix nested emphasis around whitespace
- [x] Validate links, image alt text and YAML front matter
- [x] Define the blank-line/trailing-space policy for calibre mode
- [x] Validate output with `pandoc` or `cmark` in the dev check script
- [x] Keep GFM as the default quality mode; calibre mode is compatibility only

### M2.5 — CSS and rendering semantics

- [x] `text-transform`
- [x] `white-space`
- [x] `list-style-type`
- [x] `page-break-before` / `page-break-after` (documented as dropped)
- [x] Pseudo-element `content`: implement common cases or document the limitation
- [x] Preserve `display:none` / `visibility:hidden` behavior under all changes

### M2.6 — CLI options

- [x] `--max-line-length` / `--force-max-line-length`
- [x] `--extra-css`
- [x] `--filter-css`
- [x] `--smarten-punctuation`, `--remove-paragraph-spacing`,
      `--insert-blank-line`: rejected explicitly
- [x] `--search-replace`: rejected explicitly
- [x] Remove Textile from advertised choices; keep an explicit rejection

### M2.7 — Robustness and performance

- [x] Fuzz targets for OPF and XHTML input (`tests/fuzz`, opt-in)
- [x] Zip-slip, zip-bomb, truncated ZIP and encrypted-entry tests
- [x] Missing manifest item, empty spine and DRM rejection tests
- [x] Record MEE time and RSS; keep time below ~0.5 s
- [x] Deterministic output check across repeated runs
- [x] No debug dump may write outside its target directory

### M2.8 — Release gate

- [x] Update README, ROADMAP, architecture, formats, Markdown and compatibility docs
- [x] Remove stale claims about inline TOC, deterministic ZIP and EPUB3 nav
- [x] Release build + `ctest --preset release` green
- [x] ASan/UBSan build + `ctest --preset dev` green
- [x] Bump version to `0.2.0`

### M2 exit criteria

- No visible text loss and correct reading order on the whole corpus.
- Headings, lists, tables, quotes, code, images, links, footnotes and
  definition lists are preserved or have a documented, tested policy.
- All six quick-start books pass visible-text and image-hash parity; every
  remaining formatting difference is documented.
- Output parses as GFM; no broken escaping, links or image references.
- Every advertised option either works or is rejected with a clear error.
- Malformed/fuzzed inputs never crash; DRM is rejected.
- MEE stays under ~0.5 s; memory and determinism are recorded.
- Docs match behavior.

Evidence (0.2.0):

- `ctest --preset release` and `ctest --preset dev`: 53/53.
- Six quick-start books: visible-text parity, image hashes and pandoc parse.
- Synthetic corpus golden markers pass.
- MEE: 97–99 ms, ~14 MB peak RSS, 118 images.
- Deterministic TXTZ check passes.
- `fuzz_html`/`fuzz_epub` smoke runs complete without a crash.

## M8 — Format fidelity and fixed layout (done)

**Goal:** make the Markdown the best reader-facing representation of the book,
not a calibre-compatible dump.

- [x] One blank line between structural blocks; no margin-derived blank
      paragraphs
- [x] Spacer and `<br>`-only blocks dropped; edge breaks trimmed; fenced code
      blank lines preserved
- [x] Multi-paragraph and nested list items with marker-width continuation
      indentation
- [x] Inline Markdown in simple table cells and definition terms; raw inline
      markup in HTML table fallback
- [x] `rendition:layout=pre-paginated` metadata and geometry detection
- [x] Positioned text reconstructed into paragraphs, headings, lists and tables
- [x] Title pages: title `h1`, subtitle `h2`, other groups plain paragraphs
- [x] Column-aware reading order for indexes and row-aware contents pages
- [x] Page numbers and repeated running headers removed from the text layer
- [x] Full-page images kept in source order before reconstructed text
- [x] Conservative verse detection and fenced code for exact indentation
- [x] `layout.epub` and `formatting.epub` synthetic cases, goldens and unit
      tests
- [x] Release/dev suites, golden and synthetic checks, MEE benchmark
      (~0.17 s, ~14.7 MB RSS)

Limitations: fixed-layout reconstruction is geometric; a page mixing
single-column prose with a multi-column block can linearize imperfectly, and
complex infographics become readable text blocks rather than reconstructed
graphics. No OCR.

## M13 — Engineering baseline (planned, first)

**Goal:** make optimization measurable and safe. No feature milestone starts
before C1, C2, C5, C6 and C7 are green.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| C1 | Audit and enforce resource limits: ZIP entries, aggregate uncompressed bytes, spine items, image count, CSS size/rules, DOM/XML depth and node count | — | Zip-bomb, huge-spine, deep-nesting and deep-CSS tests; fuzz smoke | todo |
| C1a | DOM/XML depth (512) and node-count (500k) limits; iterative parse-boundary validation; `LimitError` | — | 10k/100k nesting regression; ASan; fuzz | done |
| C2 | CI: release + dev, ctest, ASan/UBSan, clang, fuzz smoke | — | CI workflow on push and pull request | todo |
| C3 | Stable `ce_core` API, installed headers, pkg-config/CMake export | C2 | Header install test; ABI smoke test; sample consumer | todo |
| C4 | Batch/parallel conversion with deterministic per-file output, skip unchanged, summary | C1 | CLI fixture; repeated-run hash; failure isolation | todo |
| C5 | Machine-readable errors/progress: file, spine index, selector; `--quiet`, timings | — | JSON schema test; CLI exit-code test | todo |
| C6 | Option/docs sync test; generate the compatibility table from the registry | — | `--help` versus `docs/compatibility.md` check | todo |
| C7 | Expand corpus and benchmarks beyond MEE/quick-start; track time and RSS per format | C2 | `tools/bench.sh`; recorded baseline table | todo |
| C8 | Split `markdown.cpp` (122K) and `css.cpp` (72K) into modules without behavior changes | C2 | Build plus full test suite; output hashes unchanged | todo |
| C9 | Packaging: man page, pkg-config, release artifacts; keep `install()` working | C3 | Clean-prefix install and run test | todo |

Exit criteria: CI is green on GCC release/dev plus one clang build; limits are
tested; install and man page work from a clean prefix; every CLI option is
covered by the docs-sync test; the benchmark corpus has before/after numbers.

### M13.1 — Compression and hot-path performance (done, 2026-11-04)

**Goal:** replace miniz's DEFLATE/CRC hot paths with zlib-ng and remove
measurable C++ allocation and algorithm overhead. Output text must stay
byte-identical; TXTZ compressed bytes may change when the compressor changes.

The C/assembly decision is settled: zlib-ng is a C library called from the C++
pipeline. This is the right split. The project does not get faster by rewriting
the parser/renderer in C, and hand-written assembly stays out of the main path.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| P0 | `tools/bench.py` + `profile` preset: median/p95, peak RSS, recorded baseline | — | JSON output; before/after table in status | done |
| P1 | Pin zlib-ng 2.3.3; raw inflate/deflate/verify wrapper; hardware CRC | — | CRC vector; raw round-trip; corrupt/truncated stream; fuzz | done |
| P2 | Use zlib-ng for TXTZ text compression, image inflation and CRC verification | P1 | Extracted text/images unchanged; deterministic TXTZ; benchmark | done |
| P3 | CSS hot path: insertion sort, map/vector reserve, reusable scratch strings | P0 | CSS unit suite; output hashes unchanged; benchmark | done |
| P4 | Markdown/Book hot path: style-signature compare, output reserve, manifest indexes; memoize visible-content checks if profiled | P0 | Golden/determinism; benchmark | done |
| P5 | Depth/node limits and iterative XML/HTML traversals (C1a) | — | 10k/100k nesting regression; ASan; fuzz | done |

#### P1/P2 integration notes

- `third_party/zlib-ng` at tag `2.3.3`, license zlib, static build,
  `ZLIB_COMPAT=OFF`, runtime CPU dispatch on, native instructions off.
- `ce::crc32` keeps its public signature and switches to `zng_crc32_z`.
- `decoded_bytes()`/`verify()` use raw inflate (`-MAX_WBITS`); verification
  streams through a 64 KiB buffer so peak RSS does not grow. Abort when output
  exceeds the ZIP-declared size.
- `ZipWriter::add_bytes` compresses text with zlib-ng, computes the CRC, and
  writes the payload with `MZ_ZIP_FLAG_COMPRESSED_DATA`; stored input and
  already-compressed images keep their raw path.
- Compression level stays 3 unless the benchmark shows a better size/time
  trade-off. `--deterministic` must remain byte-identical across repeated runs.

#### P3/P4 evidence rule

Land a fix only when the benchmark or profile shows a repeatable win. Record
the before/after median and p95 in `.opencode/status.md`. The baseline is the
2026-11-04 tree: MEE TXTZ ~53–62 ms / ~17 MB RSS, `render_common` and miniz
DEFLATE dominating TXTZ CPU, CSS selector matching and per-node sorts
dominating CSS setup.

Result on the same tree (MEE, 9 runs, 2 warmups):

| Format | Before | After | Peak RSS |
| --- | --- | --- | --- |
| TXTZ | 54.4 ms | 40–45 ms | 16.9 → 17.4 MB |
| MD | 44.8 ms | 41–44 ms | 18.1 → 18.3 MB |
| TXT | 30.0 ms | ~30.5 ms | 12.0 → 12.1 MB |

Extracted text and image bytes are identical. Level 1/2 Markdown also dropped
from ~115/116 ms to ~98–109 ms. The remaining fixed-layout time is CSS parsing and
layout geometry; visible-content/compute memoization was profiled and deferred.

## M11 — Converter quality and output shapes (planned)

**Goal:** close the remaining reader-facing and CLI gaps and add useful output
shapes without weakening the default quality contract.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| A1 | Internal links behind `--keep-internal-links`: explicit anchors, cross-document targets and stable output-path mapping | — | CLI fixture with two spine docs and an anchor; golden links; `--keep-links` interaction | todo |
| A2 | Auto TOC from headings when NCX/nav is missing (`--use-auto-toc`, `--toc-threshold`) | — | Synthetic EPUB with headings and no nav; golden TOC; `--inline-toc` | todo |
| A3 | Chapter shaping: `--chapter` XPath through pugixml, `--chapter-mark`, `--page-breaks-before`; documented Markdown semantics | A2 | XPath fixture; chapter-mark golden; invalid XPath error | todo |
| A4 | Footnote edge cases: id-less containers, nested notes, duplicate references | — | Unit and golden cases; text-coverage check | todo |
| A5 | Cover policy for text outputs: `--cover`, `--remove-first-image`; reserve `--no-default-epub-cover` for M4/E1c | — | Cover variants golden; no duplicate cover | todo |
| A6 | Metadata completeness: tags, rating, ISBN, comments, title/author sort | — | OPF fixture; front-matter golden; `metadata.opf` | todo |
| A7 | Implement `--remove-paragraph-spacing` and `--insert-blank-line` as explicit opt-ins | — | CLI fixture; default output hash unchanged; quality contract update | todo |
| A8 | `--smarten-punctuation` without corrupting code spans or Markdown delimiters | — | Unit table for quotes, dashes, ellipses; code-span/Markdown safety golden | todo |
| A9 | `--search-replace`: literal first; regex only with a pinned library and documented semantics | — | Literal CLI test; regex decision record; escaping test | todo |
| A10 | Per-chapter Markdown: one file per spine/chapter plus manifest and image directory | A1 | Manifest golden; image-path test; per-file parse | todo |
| A11 | HTMLZ or single-file HTML output; new HTML writer reusing the traversal | — | ZIP layout golden; HTML parse; image paths | todo |
| A12 | JSONL structured chunks: heading path, chapter, offsets, text; versioned schema | A10 | JSON schema test; heading-path/offset golden | todo |

Exit criteria: every A item is `verified`; default output hashes are unchanged;
new options appear in `--help` and `docs/compatibility.md`; each output shape
has a fixture and a manifest golden.

## M12 — Rendering fidelity (planned)

**Goal:** reduce the documented CSS and layout gaps without inventing structure
the source does not contain.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| B1 | Evaluate `::before`/`::after` `content` for counters, bullets and quotes | — | Synthetic `pseudo.epub`; golden; `display:none` interaction | todo |
| B2 | Evaluate `calc()`; resolve percentage margins/offsets against a known page box | — | CSS unit tests; `layout.epub` golden | todo |
| B3 | Unicode `text-transform`; decide utf8proc/ICU or generated tables | — | Unit table for non-ASCII case mapping; dependency record | todo |
| B4 | Decide underline and small-caps policy: raw HTML or documented drop | — | Golden case; docs update | todo |
| B5 | Mixed single-/multi-column fixed-layout pages: improve band detection and reading order | B1, B2 | Layout unit test; synthetic mixed page; benchmark | todo |
| B6 | Preserve image-only SVG wrappers or extract embedded raster | — | Golden; image-only SVG fixture | todo |
| B7 | Fixed-layout tables: spans, nested tables, ragged columns, conservative fallback | — | Unit and layout golden; no text loss | todo |
| B8 | EPUB3 page-list/landmarks, multiple rootfiles, accessibility metadata and alt-text audit | — | Reader tests; conformance; alt-text/structure fixture reused by D2 | todo |

Exit criteria: every B item is `verified`; each previously documented
limitation is either fixed or re-scoped with a test; no visible-text loss on the
full corpus; fixed-layout goldens remain stable.

## M14 — Inspection and validation tools (planned)

**Goal:** make the parser useful without converting a file.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| D1 | `ce-inspect --json`: metadata, spine, TOC, resources, word count, structure | C5 | JSON schema test; fixture for EPUB2/EPUB3/KEPUB | todo |
| D2 | `ce-check`: broken refs, missing resources, scripts, remote resources, zip bombs, oversized assets, alt text; `--json`, safe `--fix` | D1 | Fixtures per rule; exit codes 0/1/2; idempotent fix test | todo |

Exit criteria: JSON output is versioned and schema-tested; `ce-check` exits
0/1/2 for clean/warnings/errors; `--fix` refuses ambiguous repairs and is
idempotent; fixtures cover every rule.

## M15 — Index, automation and server (planned)

**Goal:** serve a library, not just a file.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| D4 | `ce-batch`/`ce-watch`: manifest, idempotency, parallelism, failure isolation | C4 | Repeated-run test; changed-file detection; partial-failure report | todo |
| D3 | `ce-index` + `ce-search`: SQLite FTS5, incremental, content-hash dedupe, snippets with chapter location | D1, D4 | Incremental index test; dedupe test; snippet fixture | todo |
| D5 | `ce-diff`: text/structure diff between editions, aligned by chapter/heading | D1 | Known-difference fixture; alignment report | todo |
| D6 | `ce-serve`: HTTP/JSON inspection and search; no networking in `ce_core` | D1, D3 | Contract test; malformed-request test; no-network core check | todo |

Exit criteria: batch is idempotent and deterministic; index is incremental and
deduplicates by content hash; search returns snippets with a chapter location;
diff aligns by chapter/heading; the server has a documented JSON contract and
no network code in `ce_core`. D3 introduces a pinned SQLite dependency with
license and `third_party/README.md` updates.

## M3 — More inputs (planned, after M2)

Every reader returns a normalized `Book` with XHTML spine items and resources.
The renderer must not gain format-specific branches.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| E3a | HTML input | — | HTML fixture; conformance text parity | todo |
| E3b | TXT input with encoding detection and chapter detection | — | Encoding and chapter fixtures; reflow check | todo |
| E3c | FB2 input | — | FB2 fixture; metadata/TOC/body order | todo |
| E3d | DOCX input | E3a | DOCX fixture; text/order/images | todo |
| E3e | Plain-text formatting improvements discovered by E3b | E3b | Regression fixture; docs update | todo |

Textile output stays explicitly rejected unless a concrete request appears.

Exit criteria: each input has a conformance case and reuses the same `Book`
model without format-specific branches in the renderer.

## M4 — EPUB/KEPUB output (planned)

**Goal:** turn the extractor into an EPUB toolchain. E1 is the writer; E2 is the
editing layer on top of it.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| E1a | EPUB 3 container, OPF, nav and spine | — | `epubcheck` where available; calibre read-back | todo |
| E1b | XHTML/CSS/resource writer with deterministic paths | E1a | Round-trip text/CSS fixture; hash check | todo |
| E1c | Images, fonts and obfuscation policy | E1b | Image-hash round-trip; font-policy test | todo |
| E1d | KEPUB variant | E1b | Kobo read-back; span fixture | todo |
| E1e | Round-trip suite against calibre | E1a–E1d | Text, image and TOC hashes | todo |
| E2a | `ce-polish`: unused resources, CSS merge, metadata jacket | E1e | Before/after size; validity | todo |
| E2b | `ce-split`: chapter-level EPUB/Markdown | E1e, A10 | Split manifest; round-trip | todo |
| E2c | `ce-merge`: merge with reconstructed TOC | E2b | Merged TOC/text/image check | todo |

Exit criteria: a valid EPUB 3 that calibre reads back without structural loss;
a KEPUB that a Kobo reader accepts; round-trip preserves text, images and TOC;
polish/split/merge are idempotent; font policy is documented. Do not copy
obfuscated fonts without a correct re-obfuscation policy.

## M5 — Kindle formats (planned, last)

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| E5a | MOBI input: PalmDOC/HUFF-CDIC | M4 | Text/image round-trip; malformed-input tests | todo |
| E5b | AZW3/KF8 input | E5a | Round-trip; TOC and metadata | todo |
| E5c | AZW3 output (writer8-equivalent) | M4, E5b | calibre reader opens; TOC/images preserved | todo |

Legacy MOBI output only if still wanted.

Exit criteria: AZW3 round-trip preserves text, images and TOC; output opens in
calibre's reader. This milestone is larger than M2–M4 combined; do not start it
before they are stable.

## M6 — PDF and comics (planned)

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| E4a | PDF input through poppler's `pdftohtml`/`pdftotext` | E3a | Text parity; page order; encrypted-PDF rejection | todo |
| E4b | CBZ/CBR to EPUB | M4 | Valid image-based EPUB; page order; cover | todo |

Exit criteria: PDF text extraction reuses the existing reflow/text pipeline and
comic input produces a valid image-based EPUB. No OCR; scanned PDFs are out of
scope.

## M16 — Application layer (planned, last)

**Goal:** only after the engine and tools are stable, build the application
surface. This is a product gate, not a continuation by default.

| ID | Item | Depends | Test gate | Status |
| --- | --- | --- | --- | --- |
| E6a | Library catalog DB: scan, metadata, formats per book, dedupe, OPF cache | M14, M15 | Migration tests; end-to-end scan/index/search | todo |
| E6b | Minimal viewer/rendering engine: paginated HTML/SVG, fixed layout, accessibility | M4, M12 | Viewer smoke test; keyboard/screen-reader check | todo |
| E6c | Bindings: C ABI, Python, WASM | C3 | ABI test; binding build in CI; smoke examples | todo |

Exit criteria: catalog migrations are tested; one end-to-end scan/index/search
flow works; the viewer passes a smoke and accessibility check; bindings build in
CI. Do not start before M4, M12, M14 and M15 are stable.

## Sequencing

### Phase 0 — Guardrails (start here)

M13: C2 (CI), C1 (limits), C6 (docs sync), C5 (errors/logs), C7 (corpus and
benchmarks). No feature work merges until CI is green and the baseline table
has one row per current output format, including output hash, time and RSS.

### Phase 1 — Converter quality

M11: A2, A4, A5, A6, A7, A9, A1, A3, A8, A10, A11, A12.

### Phase 2 — Fidelity, parallel with Phase 1 after C2

M12: B1, B2, B3, B4, B6, B7, B8, B5.

### Phase 3 — Tools

M14: D1, D2.

### Phase 4 — EPUB writer, parallel lane

M4: E1a–E1e, then E2a–E2c. The HTML writer from A11 is reused by E1b. Do not
start E2 before E1e is verified.

### Phase 5 — Automation

M15: D4, D3, D5, D6. D3 introduces SQLite only after D1 and D4 are stable.

### Phase 6 — Formats

M3 (E3a–E3e), then M6 (E4a–E4b), then M5 (E5a–E5c). M6 reuses M3's HTML
reader and M4's writer.

### Phase 7 — Application

M16 (E6a–E6c). Product gate: only after M4, M12, M14 and M15 are stable.

### Parallel work rules

- One agent in L4 (`src/output`) at a time; renderer and layout changes conflict easily.
- L3 (`src/core/css.cpp`) and L4 must not change computed-style semantics in parallel without a coordinator.
- L8 (EPUB writer) is separate from L4; it consumes `Book` and the HTML writer, and must not add format branches to the renderer.
- L6 (tests) and L7 (docs) can run alongside any lane.
- M5 Kindle does not start until M3, M4 and M6 are stable.

## First delegation wave (Phase 0)

These four can start immediately. C2 lands first; C1, C5/C6 and C7 can run in
parallel once the CI workflow exists.

| Wave | Items | Lane | Deliverable |
| --- | --- | --- | --- |
| W1 | C2 | L5/L6 | CI workflow for release, dev, clang and fuzz smoke; test logs retained |
| W2 | C1 | L1/L6 | Resource limits with zip-bomb, huge-spine and deep-CSS regression tests |
| W3 | C5, C6 | L5/L7 | JSON errors/progress, `--quiet`, timings, option/docs sync test |
| W4 | C7 | L6/L7 | Benchmark corpus, measurement ledger, before/after procedure |

Do not start M11, M12, M14, M15 or M4 feature work until W1–W4 are `verified`.

## Dependency decisions

| Item | Candidate | Rule |
| --- | --- | --- |
| A9 | Literal replacement first; RE2 only if regex is required | No `std::regex` in the renderer; pin, license and `NOTICE` entry |
| B3 | utf8proc preferred; ICU only with a size justification | Pin, license and `third_party/README.md` entry |
| D3 | SQLite amalgamation with FTS5 | Pin the version; do not assume a system SQLite |
| E3d | Existing miniz + pugixml | No new dependency for DOCX |
| E4 | poppler CLI tools at runtime | Optional runtime dependency; no build dependency; clear error when missing |
| E1/E2 | Existing miniz + pugixml | No new dependency for the EPUB writer |

## Delegation brief template

Copy this into the agent prompt:

```text
Agent: Worker / Reviewer / Explorer
Milestone and item: M11/A2
Objective: one sentence.
Owned files: exact paths.
Must not touch: exact paths or lanes.
Depends on: item IDs that must be verified first.
Acceptance: test command, expected result, docs to update.
Evidence: baseline, test names, output hash, benchmark numbers.
Stop condition: report if a new dependency, public API change or output change is needed.
```

A worker returns: files changed, commands run, test output, evidence and
blockers. Commander updates the tracking table and merges only after the gate
passes.

## Out of scope

PDF output (requires a browser-class renderer), full calibre GUI/device sync and
content-server parity, online metadata fetching, recipes/news download, font
subsetting, DRM removal, OCR and scanned PDFs, LIT/LRF/PDB/SNB/RB/CHM/DjVu, and
full Python-compatible `--search-replace` regex semantics. M16 is a headless
catalog and optional minimal viewer, not a calibre GUI clone.
