# Testing

## Unit tests

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Current coverage:

- path normalization, href resolution, percent decoding
- ZIP round-trip through the EPUB test fixture
- minimal EPUB 2 OPF parsing and metadata
- Markdown rendering of headings, bold text, lists and images
- option-free smoke test

Tests build a temporary EPUB with `ZipWriter`; they do not depend on calibre
or on files outside the repository.

Development sanitizer build:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

## Conformance against calibre

Calibre is the oracle, but it is not a build dependency.

1. Record calibre output for a corpus:

   ```bash
   ebook-convert case.epub out.txtz \
     --txt-output-formatting=markdown --keep-image-references
   ```

2. Compare:
   - `index.txt` after normalizing newlines and trailing spaces
   - the image list and image hashes
   - `metadata.opf` after canonicalizing XML and removing timestamps and the
     contributor string

3. Use calibre's intermediate dump for style debugging:

   ```bash
   ebook-convert case.epub out.txtz --debug-pipeline debug \
     --txt-output-formatting=markdown --keep-image-references
   ```

   The `processed/` stage contains the HTML/CSS after calibre's CSS flattener.
   Compare computed styles and scene-break blank lines against it.

### Calibre-compatible mode

`--markdown-compat=calibre` is the conformance mode. It currently matches
calibre's escaping and list marker style but not every whitespace detail. The
long-term target is exact text for the quick-start corpus, with any remaining
differences documented in `docs/compatibility.md`.

## Corpus

Use small, redistributable EPUBs in `tests/corpus`:

- calibre's `resources/quick_start/*.epub`
- public-domain EPUB 2 and EPUB 3 samples
- a malformed-XHTML sample
- a nested-list and table sample
- an image-heavy sample
- a fixed-layout sample

Large copyrighted books can be used locally but must not be committed.

## Benchmarks

```bash
date +%s%N
./build/release/ce-convert book.epub /tmp/book.txtz \
  --txt-output-formatting=markdown --keep-image-references
date +%s%N
```

Reference on the developer machine:

- calibre 9.14, 3 MB MEE teacher's book: ~4 minutes, ~500 MB RSS
- `ce-convert` release: ~0.2 seconds

Measure RSS with:

```bash
/usr/bin/time -v ./build/release/ce-convert ...
```

(`/usr/bin/time` is not installed everywhere; `ps -o rss` sampling works too.)

## Fuzzing and malformed inputs

Planned:

- libFuzzer targets for the OPF XML reader and XHTML parser
- ZIP bombs and zip-slip path tests
- truncated/encrypted/corrupt EPUB cases
- missing manifest entries and empty spine

Until then, malformed input should fail with a `ce::Error` message and a
non-zero exit code, never crash.
