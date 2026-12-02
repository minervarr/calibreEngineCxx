# Mission TODO

## M1: EPUB → Markdown/TXT/TXTZ baseline | status: completed

### T1.1: Foundation | status: completed

- [x] S1.1.1 Initialize git, pin miniz/pugixml/lexbor/Catch2 submodules
- [x] S1.1.2 CMake + Ninja presets, release and ASan/UBSan dev builds
- [x] S1.1.3 Option registry, logging, CLI skeleton
- [x] S1.1.4 AGENTS.md, README.md, ROADMAP.md, docs skeleton

### T1.2: EPUB reader | status: completed

- [x] S1.2.1 ZIP reader/writer and container.xml
- [x] S1.2.2 OPF2/OPF3 metadata, manifest, spine, guide, cover
- [x] S1.2.3 Manifest loading, path resolution, UTF-8/UTF-16 decoding
- [x] S1.2.4 DRM detection and clear errors
- [x] S1.2.5 Minimal EPUB unit fixture
- [x] S1.2.6 NCX and EPUB3 nav TOC parsing

### T1.3: CSS and renderers | status: completed

- [x] S1.3.1 lexbor HTML parsing and DOM wrapper
- [x] S1.3.2 CSS parsing, selector matching, cascade subset
- [x] S1.3.3 Markdown renderer: headings, emphasis, lists, quotes, code,
      links, images, tables, rules, scene-break margins
- [x] S1.3.4 Plain text renderer
- [x] S1.3.5 Inline TOC from NCX/nav
- [x] S1.3.6 CSS unit test; Markdown rendering test

### T1.4: Writers and CLI | status: completed

- [x] S1.4.1 TXT writer with newline/encoding handling
- [x] S1.4.2 TXTZ writer with index.txt, images/, metadata.opf
- [x] S1.4.3 Markdown bundle writer with sidecar images
- [x] S1.4.4 Calibre-style extension inference and .EXT shorthand
- [x] S1.4.5 Deterministic ZIP timestamps
- [x] S1.4.6 Front matter, metadata overrides, image-dir
- [x] S1.4.7 Debug pipeline input/output dump

### T1.5: Verification and polish | status: completed

- [x] S1.5.1 Release build and ctest: 9/9 pass
- [x] S1.5.2 ASan/UBSan build and conversion pass; leak check clean
- [x] S1.5.3 MEE benchmark: ~0.2 s, 114 images
- [x] S1.5.4 docs/architecture, formats, markdown, compatibility, testing
- [x] S1.5.5 Conformance harness + manual quick-start/MEE comparison
- [x] S1.5.6 LICENSE, NOTICE, pinned dependency documentation

## M2: EPUB → Markdown, polished | status: completed

### T2.1: Quality contract and corpus | status: completed

- [x] S2.1.1 Define the Markdown quality contract in docs/markdown-quality.md
- [x] S2.1.2 Commit calibre quick-start EPUBs under tests/corpus/quick_start
- [x] S2.1.3 Record calibre 9.14 text, input hash and image hashes
- [x] S2.1.4 Upgrade tools/conformance.sh (strict/normalized, image hashes,
      metadata, retained work dirs)
- [x] S2.1.5 Add tools/record.sh
- [x] S2.1.6 Add synthetic EPUB cases (`tests/corpus/synthetic`)
- [x] S2.1.7 Add conformance checks that do not require calibre

### T2.2: Encoding and text correctness | status: completed

- [x] S2.2.1 Detect BOM, XML declaration and HTML meta charset
- [x] S2.2.2 Support explicit --input-encoding
- [x] S2.2.3 Windows-1252/Latin-1 fallback for declared legacy content
- [x] S2.2.4 Visible-text coverage test
- [x] S2.2.5 Decide and test linear="no" spine policy
- [x] S2.2.6 NBSP/soft hyphen policy

### T2.3: Semantic structures | status: completed

- [x] S2.3.1 Same-document GFM footnotes with global numbering
- [x] S2.3.1b Footnotes in separate spine documents
- [x] S2.3.2 Definition lists
- [x] S2.3.3 Complex tables via HTML fallback
- [x] S2.3.4 Figures and captions
- [x] S2.3.5 sub/sup/ruby/mark/ins
- [x] S2.3.6 MathML and inline SVG policy
- [x] S2.3.7 Internal links dropped and documented
- [x] S2.3.8 Inline TOC anchor decision

### T2.4: Markdown correctness | status: completed

- [x] S2.4.1 Escape ~, |, =, leading ordered-list numbers, code backticks
- [x] S2.4.2 Fix nested emphasis around whitespace
- [x] S2.4.3 Validate links, alt text and YAML front matter
- [x] S2.4.4 Define blank-line/trailing-space policy
- [x] S2.4.5 Optional pandoc/cmark validation
- [x] S2.4.6 Keep GFM as quality mode

### T2.5: CSS and rendering semantics | status: completed

- [x] S2.5.1 text-transform
- [x] S2.5.2 white-space
- [x] S2.5.3 list-style-type
- [x] S2.5.4 page-break-before/after (documented as dropped)
- [x] S2.5.5 Pseudo-element content policy
- [x] S2.5.6 Preserve display/visibility behavior

### T2.6: CLI options | status: completed

- [x] S2.6.1 --max-line-length / --force-max-line-length
- [x] S2.6.2 --extra-css
- [x] S2.6.3 --filter-css
- [x] S2.6.4 smarten/remove-paragraph/insert-blank-line (rejected explicitly)
- [x] S2.6.5 --search-replace explicit rejection
- [x] S2.6.6 Remove Textile from advertised choices

### T2.7: Robustness and performance | status: completed

- [x] S2.7.1 Fuzz OPF and XHTML input
- [x] S2.7.2 Zip-slip, zip-bomb, truncated ZIP, encrypted entry
- [x] S2.7.3 Missing manifest item, empty spine, DRM tests
- [x] S2.7.4 Record MEE time and RSS
- [x] S2.7.5 Deterministic output check
- [x] S2.7.6 Debug dump stays inside its target directory

### T2.8: Release gate | status: completed

- [x] S2.8.1 Update README, ROADMAP, architecture, formats, Markdown and
      compatibility docs
- [x] S2.8.2 Release build + ctest
- [x] S2.8.3 Dev ASan/UBSan build + ctest
- [x] S2.8.4 Bump version to 0.2.0

## Tooling: Python build front end | status: completed

Corresponds to the Klend-ario build tooling port.

### T3.1: Tool and CMake integration | status: completed

- [x] S3.1.1 Add `manifest.json` as the version source
- [x] S3.1.2 CMake reads the manifest and generates `ce/version_generated.hpp`
- [x] S3.1.3 Add `scripts/build.sh` and `scripts/build_pyz.py` zipapp bootstrap
- [x] S3.1.4 Add the stdlib-only `calibre_engine_build` package
- [x] S3.1.5 Wrap the `dev`/`release` CMake presets from the builder
- [x] S3.1.6 Drop Klend-ario GUI probing and flags
- [x] S3.1.7 Add pytest tests for preset selection and path/version logic
- [x] S3.1.8 Verify `build.sh`, zipapp, CMake and pytest paths

## M4: Performance: raw image pass-through | status: completed

### T4.1: ZIP payload API | status: completed

- [x] S4.1.1 Add `ZipReader::read_compressed` with method, CRC and sizes
- [x] S4.1.2 Add `ZipWriter::add_raw` using `MZ_ZIP_FLAG_COMPRESSED_DATA`
- [x] S4.1.3 Keep case-insensitive ZIP name lookup with an index

### T4.2: EPUB loading | status: completed

- [x] S4.2.1 Keep image payloads compressed; expose decoded bytes on demand
- [x] S4.2.2 Skip fonts/search indexes unless `--debug-pipeline`
- [x] S4.2.3 Skip image loading for `.txt` output
- [x] S4.2.4 Cache decoded text and return `const std::string&`

### T4.3: Output writers | status: completed

- [x] S4.3.1 TXTZ copies raw image streams after CRC verification
- [x] S4.3.2 Markdown inflates one image at a time
- [x] S4.3.3 Remove the 12 MB `OutputImage` byte copy
- [x] S4.3.4 Use text compression level 3 for TXTZ

### T4.4: Verification and tests | status: completed

- [x] S4.4.1 Slicing-by-8 CRC-32 helper
- [x] S4.4.2 Raw/stored ZIP copy round-trip test
- [x] S4.4.3 Corrupt image payload rejection test
- [x] S4.4.4 Release and dev CTest suites pass (53/53)
- [x] S4.4.5 Fuzz smoke runs pass

### T4.5: Benchmarks and documentation | status: completed

- [x] S4.5.1 MEE: 97-99 ms, ~14 MB RSS (from 253 ms, ~34 MB)
- [x] S4.5.2 Update AGENTS, README, ROADMAP and docs
- [x] S4.5.3 Update context/status and record final evidence

## Tooling: warning-free build | status: completed

### T5.1: Compiler and configure warnings | status: completed

- [x] S5.1.1 Disable unused miniz zlib aliases with `MINIZ_NO_ZLIB_COMPATIBLE_NAMES`
- [x] S5.1.2 Mark lexbor headers `SYSTEM` so GCC `-Wshadow` covers our code only
- [x] S5.1.3 Remove the dead `starts_with_ci` helper from `encoding.cpp`
- [x] S5.1.4 Raise `CMAKE_POLICY_VERSION_MINIMUM` to 3.10
- [x] S5.1.5 Apply `-Werror` to `ce-convert` and `ce_tests`; enable it in the dev preset
- [x] S5.1.6 GCC dev/release and Clang dev clean builds: 0 compiler warnings,
      0 CMake configure warnings
- [x] S5.1.7 `ctest` dev/release/Clang 53/53; Python build-tool tests 12/12

## M6: Release-gate test hardening | status: completed

### T6.1: Test support layer | status: completed

- [x] S6.1.1 Add `tests/unit/support.hpp/.cpp` with RAII temp dirs, EPUB/Book
      builders and render helpers
- [x] S6.1.2 Add the support file to `tests/CMakeLists.txt`

### T6.2: CSS cascade | status: completed

- [x] S6.2.1 Fix per-declaration cascade ordering so `!important` beats normal
      inline styles and inline `!important` wins author `!important`
- [x] S6.2.2 Filter media queries from the original stylesheet text
- [x] S6.2.3 Fix two-value `margin` shorthand vertical expansion
- [x] S6.2.4 Add cascade tests for specificity, source order, inline styles,
      media queries, shorthand, units, relative weights and filtered properties

### T6.3: Writers and metadata | status: completed

- [x] S6.3.1 Add `tests/unit/test_txtz.cpp` for text, TXTZ, Markdown bundle and
      metadata generation
- [x] S6.3.2 Parse and use the OPF `unique-identifier`; keep identifier ids
- [x] S6.3.3 Emit `dc:TitleSort` and format series indexes with the classic
      locale

### T6.4: Renderers | status: completed

- [x] S6.4.1 Add exact block-structure tests for headings, lists, quotes, code,
      tables, rules, images, footnotes and output termination
- [x] S6.4.2 Add a plain-text contract test matrix
- [x] S6.4.3 Fix emphasis leaking across sibling inline code and images
- [x] S6.4.4 Escape `*`, `_` and backslashes in image alt text

### T6.5: Corpus and CLI | status: completed

- [x] S6.5.1 Add exact golden Markdown/TXT files and provenance for the
      synthetic corpus
- [x] S6.5.2 Add `tools/check-golden.sh` and `tools/update-golden.sh`; register
      the check with CTest
- [x] S6.5.3 Expand `tools/check-cli.sh` for extension inference, aliases,
      image directories, metadata, newlines, warnings and rejections
- [x] S6.5.4 Add option-parser edge-case tests
- [x] S6.5.5 Add EPUB3 nav, cover-image, unique identifier, missing resource and
      escaping href tests
- [x] S6.5.6 Add the `paths.epub` corpus case and a debug-pipeline containment
      assertion
- [x] S6.5.7 Add XML helper tests

### T6.6: Delivery | status: completed

- [x] S6.6.1 Add `tools/check-all.sh`
- [x] S6.6.2 Label unit tests and set per-test timeouts in CTest
- [x] S6.6.3 `ctest --preset release`: 107/107 pass
- [x] S6.6.4 `ctest --preset dev`: 107/107 pass
- [x] S6.6.5 Update `docs/testing.md`, corpus README and mission files

## M7: CSS style fidelity | status: completed

### T7.1: Cascade and source correctness | status: completed

- [x] S7.1.1 Collect linked and inline stylesheets in document order
- [x] S7.1.2 Share one media-query evaluator between CSS and HTML media
- [x] S7.1.3 Support comma lists, `not`, `only`, `all`, `screen`, `print`
- [x] S7.1.4 Let a descendant restore `visibility: visible`
- [x] S7.1.5 Treat apostrophes as word-internal in `capitalize`
- [x] S7.1.6 Add cascade, media and renderer regression tests

### T7.2: Property and renderer fidelity | status: completed

- [x] S7.2.1 Distinguish all `white-space` values and fix `pre-line`
- [x] S7.2.2 Add `text-decoration` and `vertical-align` to computed style
- [x] S7.2.3 Expand `font`, `list-style` and `text-decoration` shorthands
- [x] S7.2.4 Map `line-through` to `~~` and super/sub to raw HTML
- [x] S7.2.5 Replace emphasis booleans with an inline marker stack
- [x] S7.2.6 Compute `html` before `body` so root styles inherit
- [x] S7.2.7 Add resolver and renderer tests

### T7.3: Conditional CSS | status: completed

- [x] S7.3.1 Resolve `inherit`, `initial`, `unset` and `revert`
- [x] S7.3.2 Cascade and inherit custom properties
- [x] S7.3.3 Resolve `var()` with nested references and fallbacks
- [x] S7.3.4 Evaluate `@supports` boolean structure
- [x] S7.3.5 Load local `@import` stylesheets with media and depth limits
- [x] S7.3.6 Add resolver, import and inline-var tests

### T7.4: Diagnostics, corpus and docs | status: completed

- [x] S7.4.1 Write `styles/documents.tsv` from `--debug-pipeline`
- [x] S7.4.2 Add `tests/corpus/synthetic/styles.epub` and golden MD/TXT
- [x] S7.4.3 Extend golden and synthetic checks with the styles case
- [x] S7.4.4 Update markdown, quality, compatibility, architecture, formats and
      testing docs

### T7.5: Verification | status: completed

- [x] S7.5.1 `ctest --preset release`: 138/138 pass
- [x] S7.5.2 `ctest --preset dev`: 138/138 pass
- [x] S7.5.3 `tools/check-all.sh` passes
- [x] S7.5.4 Benchmark the MEE book and record time/RSS

## M8: Format fidelity and fixed layout | status: completed

### T8.1: Block hygiene and inline fidelity | status: completed

- [x] S8.1.1 Fence-aware tidy: one blank line outside fences, preserve inside
- [x] S8.1.2 Remove margin-derived blank lines and empty spacer blocks
- [x] S8.1.3 Trim leading/trailing `<br>` and keep interior breaks
- [x] S8.1.4 Rebuild list items with marker-width continuation indentation
- [x] S8.1.5 Preserve inline Markdown in table cells, definition terms and HTML table fallback
- [x] S8.1.6 Do not wrap hard-break lines
- [x] S8.1.7 Add block-hygiene unit tests and update goldens

### T8.2: CSS geometry model | status: completed

- [x] S8.2.1 Add position/text-align enums and length fields
- [x] S8.2.2 Parse offsets, width/height, line-height, text-align, text-indent and font-family
- [x] S8.2.3 Add family bold/italic hints and effective weight/italic
- [x] S8.2.4 Extend font shorthand, inheritance and wide keywords
- [x] S8.2.5 Add resolver tests

### T8.3: Pure layout layer | status: completed

- [x] S8.3.1 Add `src/output/layout.{hpp,cpp}` with spans, lines, blocks and options
- [x] S8.3.2 Implement baseline line grouping and punctuation-aware joining
- [x] S8.3.3 Implement column/row reading-order detection
- [x] S8.3.4 Implement paragraph, heading, title-page, list and verse classification
- [x] S8.3.5 Implement page-number and repeated-header suppression
- [x] S8.3.6 Implement row-aligned text tables and index line blocks
- [x] S8.3.7 Add `tests/unit/test_layout.cpp` pure and DOM integration tests

### T8.4: Fixed-layout integration | status: completed

- [x] S8.4.1 Parse `rendition:layout=pre-paginated`
- [x] S8.4.2 Detect positioned page containers; fall back to DOM
- [x] S8.4.3 Render static page images before the text layer
- [x] S8.4.4 Render positioned spans, suppress furniture and emit blocks
- [x] S8.4.5 Share layout state across spine documents
- [x] S8.4.6 Verify MEE title page, page 9, page 12 list, index columns and table page

### T8.5: Corpus, docs and verification | status: completed

- [x] S8.5.1 Add `layout.epub` and `formatting.epub` synthetic corpus
- [x] S8.5.2 Extend golden/synthetic scripts and regenerate goldens/provenance
- [x] S8.5.3 Update quality, Markdown, architecture, compatibility, formats, testing, README, AGENTS and ROADMAP docs
- [x] S8.5.4 Release suite: 163/163 pass
- [x] S8.5.5 Dev ASan/UBSan suite: 163/163 pass
- [x] S8.5.6 `tools/check-all.sh` passes
- [x] S8.5.7 MEE benchmark: 170 ms, ~14.7 MB peak RSS, 118 images

## M9: Restore dropped content and polish pipe tables | status: completed

### T9.1: Page-break DOM corruption | status: completed

- [x] S9.1.1 Unwrap self-closing `epub:type="pagebreak"` elements in `HtmlDoc::parse`
- [x] S9.1.2 Add renderer regression tests for headings, paragraphs and appendix sections

### T9.2: Backlink text | status: completed

- [x] S9.2.1 Render backlink children instead of dropping the element
- [x] S9.2.2 Add a regression test

### T9.3: Pipe-table writer | status: completed

- [x] S9.3.1 Collect only the table's own rows, not nested-table rows
- [x] S9.3.2 Emit captions and detect real header rows
- [x] S9.3.3 Preserve paragraph/list boundaries with `<br>`; fall back to HTML for block code
- [x] S9.3.4 Use the widest row instead of the first row's width
- [x] S9.3.5 Add table writer tests

### T9.4: Docs | status: completed

- [x] S9.4.1 Update `docs/markdown-quality.md` and `docs/compatibility.md`

### T9.5: Verification | status: completed

- [x] S9.5.1 `ctest --preset dev`: 172/172 pass
- [x] S9.5.2 `ctest --preset release`: 172/172 pass
- [x] S9.5.3 Convert the Team Teaching book and verify headings, references, CEFR table, captions and cell breaks
- [x] S9.5.4 Benchmark MEE and confirm no regression (174 ms, ~14.7 MB RSS)

## M10: Semantics-preserving optimization | status: completed

### T10.1: CSS rule index | status: completed

- [x] S10.1.1 Index every rule by rightmost tag/id/class; keep all rules and declarations
- [x] S10.1.2 Match candidates per node with `lxb_selectors_match_node`
- [x] S10.1.3 Verify byte-identical output on all example books and the corpus

### T10.2: PGO + LTO build | status: completed

- [x] S10.2.1 Add `tools/pgo.sh`; GCC PGO+LTO and Clang PGO+ThinLTO supported
- [x] S10.2.2 Benchmark on the Team Teaching and MEE books

### T10.3: Property dispatch | status: completed

- [x] S10.3.1 Store a Property enum without dropping any declaration
- [x] S10.3.2 Switch apply on the enum; unknown properties behave as before

### T10.4: Resolver cache | status: completed

- [x] S10.4.1 Reuse parsed sheets and the rule index across documents with the same stylesheet sequence

### T10.5: String views and constexpr | status: completed

- [x] S10.5.1 Add `tag_view`/`attr_view`/`text_view` and use them in hot paths
- [x] S10.5.2 Replace the void-tag set with a constexpr table

### T10.6: Verification | status: completed

- [x] S10.6.1 Dev and release suites: 175/175 pass
- [x] S10.6.2 `tools/check-all.sh`, deterministic output and pandoc pass
- [x] S10.6.3 Benchmarks: Team Teaching ~60 ms (was ~98 ms); MEE ~133 ms (was ~158 ms); output byte-identical

## M13.1: Compression and hot-path performance | status: completed

### T13.1: Measurement baseline | status: completed

- [x] S13.1.1 Add `tools/bench.py` with warmup, median/p95 and peak RSS
- [x] S13.1.2 Add a `profile` CMake preset (`-O2 -g -pg`, LTO off)
- [x] S13.1.3 Record the pre-change MEE/quick-start baseline

### T13.2: Depth-safe parsing (C1a) | status: completed

- [x] S13.2.1 Add HTML/XML depth and node limits at parse boundaries
- [x] S13.2.2 Rewrite `descendants_local` and `text_of` iteratively
- [x] S13.2.3 Rewrite `unwrap_pagebreaks` / `find_element` iteratively
- [x] S13.2.4 Add 10k/100k nesting regression tests and fuzz seeds

### T13.3: zlib-ng dependency and wrapper | status: completed

- [x] S13.3.1 Pin `third_party/zlib-ng` 2.3.3; update NOTICE and dependency table
- [x] S13.3.2 Add CMake wiring and a raw DEFLATE/CRC wrapper
- [x] S13.3.3 Switch `ce::crc32` to `zng_crc32_z`
- [x] S13.3.4 Add CRC, round-trip, corrupt-stream and fuzz tests

### T13.4: zlib-ng in the ZIP paths | status: completed

- [x] S13.4.1 Use zlib-ng in `ManifestItem::decoded_bytes` and `verify`
- [x] S13.4.2 Use zlib-ng text compression in `ZipWriter::add_bytes`
- [x] S13.4.3 Keep compression level 3; deterministic output verified
- [x] S13.4.4 Benchmark MEE Txtz/MD and confirm text/image hashes

### T13.5: C++ hot-path allocation fixes | status: completed

- [x] S13.5.1 CSS: insertion sort, reserve maps/vectors, reusable scratch strings
- [x] S13.5.2 Markdown: style-signature fingerprint and output reserves
- [x] S13.5.3 Book: id/archive manifest indexes
- [x] S13.5.4 Profile visible-content/compute memoization; deferred, no repeatable win
- [x] S13.5.5 Benchmark after each group; keep only repeatable wins

### T13.6: Verification and docs | status: completed

- [x] S13.6.1 Dev/release ctest, golden and deterministic checks
- [x] S13.6.2 Fuzz smoke: html, epub, deflate
- [x] S13.6.3 Update README performance table, third_party docs and status

### T13.7: Independent review and fixes | status: completed

- [x] S13.7.1 Fix OPF-escaping image/footnote keys (archive-path based)
- [x] S13.7.2 Reject oversized directory-flagged ZIP entries before allocation
- [x] S13.7.3 Rethrow `LimitError` in the footnote index pass
- [x] S13.7.4 Remove duplicate imported stylesheet registration
- [x] S13.7.5 Bound `unwrap_pagebreaks` moved-child traversal
- [x] S13.7.6 Add nested-image/footnote, directory-flag and href regression tests
- [x] S13.7.7 Release/dev suites: 194/194; check-all and fuzz pass

## M17: Reader-first table rendering | status: completed

### T17.1: Semantic table model | status: completed

- [x] S17.1.1 Add DOM-free `TableShape`, span grid and classifier in `src/output/table.cpp`
- [x] S17.1.2 Parse line labels, span values and line ranges explicitly (no regex)
- [x] S17.1.3 Add pure unit tests for spans, labels, grid and classification

### T17.2: Render by content shape | status: completed

- [x] S17.2.1 Transcript tables become turn lists with line ranges and `→` labels
- [x] S17.2.2 Headerless key/value tables become bullet lists; nested lists stay nested
- [x] S17.2.3 Data tables become GFM pipe tables with combined multi-row headers
- [x] S17.2.4 Matrix tables become long-format `Area | Skill | Level | Descriptor` tables
- [x] S17.2.5 Raw HTML reserved for cells with nested tables, `pre`, blockquote or heading

### T17.3: Verification and docs | status: completed

- [x] S17.3.1 Renderer regression tests for transcripts, key/value, headers, matrices and `rowspan="1"`
- [x] S17.3.2 Golden corpus and synthetic marker updated
- [x] S17.3.3 `tools/check-all.sh`: release/dev 206/206, Python 12/12
- [x] S17.3.4 Regenerate `examples/buksNerio/out/Team_Teaching…md`; no raw `<table>` remains
- [x] S17.3.5 Update README, architecture, compatibility, Markdown and quality docs
