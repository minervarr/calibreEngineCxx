# Testing

## Unit tests

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Current coverage:

- path normalization, href resolution, percent decoding
- ZIP round-trip, raw DEFLATE/stored entry copy, CRC-32 vectors and corrupt or
  truncated payload rejection
- EPUB2 and EPUB3 OPF parsing, metadata, unique identifiers, NCX and nav TOC,
  cover discovery, missing resources and escaping manifest hrefs
- Markdown rendering of headings, emphasis, lists, blockquotes, code, tables,
  links, images, rules, footnotes and inline TOC
- block hygiene: spacer paragraphs, edge `<br>` trimming, multi-paragraph list
  items, compact nested lists, definition-term emphasis, fence blank lines and
  one-blank-line normalization outside fenced blocks
- fixed-layout geometry: line merging, paragraph gaps, heading levels, title
  pages, hanging-indent lists, column and row order, page furniture, text
  tables and index line blocks
- exact golden Markdown and plain-text output for the synthetic corpus
- plain-text rendering of every major block construct
- CSS cascade: `!important`, specificity, source order, inline styles, media
  queries, CSS-wide keywords, `@supports`, custom properties and `var()`,
  shorthands, units and filtered properties
- renderer style mapping: document-order stylesheets, `@import`, visibility
  overrides, strike-through, super/subscript, `pre-line`, list markers and the
  debug style dump
- writers: newlines, encodings, image copy/inflate, TXTZ and Markdown bundles,
  metadata generation and image alt-text escaping
- CLI: extension inference, option overrides, warnings, rejections, debug
  dumps and exit codes
- option parser edge cases: short values, `--`, duplicates, invalid values
- version metadata

Tests build temporary EPUBs with `ZipWriter`; they do not depend on calibre or
on files outside the repository.

Development sanitizer build:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The `dev` preset treats warnings as errors. Do not add global `-Wno-*`
suppressions: fix the warning, configure the dependency (for example,
`MINIZ_NO_ZLIB_COMPATIBLE_NAMES`), or mark third-party headers `SYSTEM`.

The Python build front end has its own tests:

```bash
uv run --directory scripts pytest -q
# or, with pytest installed:
python3 -m pytest scripts/tests -q
```

They cover preset selection, build paths, version lookup and dry-run behavior;
they do not need a compiler.

## Conformance against calibre

Calibre is the oracle, but it is not a build or runtime dependency.

1. Record calibre output for a corpus:

   ```bash
   ebook-convert case.epub out.txtz \
     --txt-output-formatting=markdown --keep-image-references
   ```

2. Compare:
   - `index.txt` after normalizing trailing whitespace
   - the image set by SHA-256, ignoring filenames
   - `metadata.opf` after canonicalizing XML and removing timestamps and the
     contributor string

3. Use calibre's intermediate dump for style debugging:

   ```bash
   ebook-convert case.epub out.txtz --debug-pipeline debug \
     --txt-output-formatting=markdown --keep-image-references
   ```

   The `processed/` stage contains the HTML/CSS after calibre's CSS flattener.
   Compare computed styles and fixed-layout geometry against it.

### Corpus

The committed corpus lives in `tests/corpus`:

- `quick_start/` — calibre's six redistributable quick-start EPUBs (CC BY-SA)
- `synthetic/` — generated EPUBs for footnotes, definitions, table semantics,
  figures, ruby, MathML, SVG, CSS fidelity, encodings, malformed XHTML,
  fixed-layout reconstruction (`layout.epub`) and reflowable formatting
  (`formatting.epub`)
- `golden/` — exact Markdown and plain-text output for the synthetic corpus,
  with provenance
- `expected/<case>/` — recorded calibre text, image hashes and normalized
  metadata

`tools/check-golden.sh` performs an exact `diff -u` against `golden/` and
verifies that every referenced image has a sidecar file. It runs in `ctest`.
Regenerate goldens only after an intentional renderer change:

```bash
tools/update-golden.sh build/release/ce-convert
```

`tools/check-synthetic.sh` remains a fast marker smoke check. DRM rejection
and ZIP edge cases are covered by unit fixtures in `tests/unit/test_epub.cpp`.

Run the whole local release gate with:

```bash
tools/check-all.sh
```

This builds and tests both presets and runs the Python build-tool tests.
Metadata conformance (`--recorded --metadata`) remains a diagnostic: calibre
rewrites identifiers and language forms, so it is not a byte-for-byte gate.

Record a case with:

```bash
tools/record.sh tests/corpus/quick_start/eng.epub
```

Run the comparison with:

```bash
tools/conformance.sh tests/corpus/quick_start/eng.epub
tools/conformance.sh --recorded tests/corpus/quick_start/eng.epub
```

The harness compares normalized text by default. `--strict` compares bytes,
including trailing spaces and blank-line runs; `--text` ignores whitespace,
Markdown markers and HTML tags to verify visible-text presence. `--keep`
retains the work directory on failure for inspection. `--recorded` compares
against `tests/corpus/expected` and does not require calibre.

`ctest` includes `conformance_quick_start_text`, which runs `--recorded
--text` over all six quick-start books. All six currently pass visible-text
parity and image-hash comparison.

Known differences from calibre (documented, not regressions):

- list markers: GFM `-` versus calibre `+`
- blank-line runs and trailing spaces
- two TOC marker-spacing quirks in calibre's quick-start output
- inline emphasis spacing (our markers hug the text; calibre may put a space
  inside the markers)
- metadata fields that are documented in `docs/compatibility.md`

Because of these, the CTest conformance case uses `--text`; strict and
normalized formatting comparison remains available for targeted work.

### Calibre-compatible mode

`--markdown-compat=calibre` is the conformance mode. It matches calibre's
escaping and list marker style but not every whitespace detail. The achieved
target is visible-text parity on the corpus, with remaining differences
documented in `docs/compatibility.md`; strict byte parity is not claimed.

GFM mode is the quality mode. It is tested with golden output and, when
available, a Markdown parser such as `pandoc` or `cmark`; these are development
checks, not dependencies.

## Fuzzing and malformed inputs

libFuzzer targets live in `tests/fuzz` and are enabled with
`-DCE_BUILD_FUZZERS=ON` on Clang. GCC is the default compiler, so pass Clang
explicitly for this build:

```bash
cmake -S . -B build/fuzz -G Ninja -DCE_BUILD_FUZZERS=ON \
  -DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++
```

They feed bytes to the XHTML parser and style resolver (`fuzz_html`), to the
full EPUB reader (`fuzz_epub`), and to the raw inflate/verify wrapper
(`fuzz_deflate`). `fuzz_html` also accepts `tests/fuzz/seeds/html` as a corpus;
its 600-deep document exercises the post-parse depth limit.

Unit tests cover ZIP bombs, encrypted entries, truncated archives, missing
manifest entries, an empty spine, DRM rejection, excessive DOM/XML depth and
node counts, and corrupt DEFLATE streams. Malformed input must fail with a
`ce::Error` (or `ce::LimitError` for a hard limit) and a non-zero exit code,
never crash.

## Benchmarks

```bash
./tools/bench.py --runs 7 --warmup 2 book.epub
./tools/bench.py --runs 7 --format md book.epub
```

`bench.py` reports median/p95 wall time, exact per-run peak RSS from `wait4`,
output size and image count. `tools/bench.sh` remains as a quick single-run
wrapper.

For profiling, use the `profile` preset (`-O2 -g -pg`, LTO off) and `gprof`:

```bash
cmake --preset profile
cmake --build --preset profile
cd build/profile && ./ce-convert book.epub /tmp/out.txtz
gprof ./ce-convert gmon.out | head -40
```

`tools/pgo.sh` builds an optional GCC PGO+LTO binary in
`build/release-pgo/`. It trains on the bundled quick-start and synthetic
corpus; normal release output is unchanged.

Reference on the developer machine:

- calibre 9.14, 3 MB MEE teacher's book: ~4 minutes, ~500 MB RSS
- `ce-convert` release after the zlib-ng/hot-path pass: ~40–45 ms median,
  ~17 MB peak RSS
- earlier M10 build on the same book: ~0.13 seconds, ~14.7 MB peak RSS
- `ce-convert` GCC PGO+LTO: within run-to-run noise of release on this machine
- `ce-convert` release, 6 MB reflowable Team Teaching book: ~0.06 seconds
