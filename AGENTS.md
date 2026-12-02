# calibreEngine agent guide

## What this project is

A native C++17 reimplementation of the parts of calibre's `ebook-convert`
pipeline that are useful for text extraction. The first milestone is EPUB to
Markdown/TXT/TXTZ, including images.

This is not a line-by-line translation of calibre. Calibre is the behavioural
reference and the test oracle; the implementation is a new C++ codebase. The
Markdown output is the best reader-facing representation of the book, not a
calibre-compatible dump; calibre parity is compatibility mode only.

## Build

```bash
git submodule update --init --recursive
cmake --preset release
cmake --build --preset release
```

Optional profile-guided, LTO release build (trains on the bundled corpus):

```bash
./tools/pgo.sh
```

GCC is required (gcc/g++). The result is `build/release-pgo/ce-convert`;
the normal release preset is unchanged.

Development build with ASan and UBSan:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The presets are canonical. A stdlib-only Python front end wraps them:

```bash
./scripts/build.sh                      # Dev
./scripts/build.sh build --release
./scripts/build.sh build --dry-run
```

Python 3.12+ is development tooling only; the runtime has no Python
dependency. `manifest.json` is the version source; do not edit
`include/ce/version.hpp` to change it.

## Test

```bash
ctest --preset release
```

Unit tests live in `tests/unit`. Conformance tests against calibre belong in
`tests/conformance` and are recorded with the installed `ebook-convert`
binary. Do not make the build depend on Python or calibre; the runtime has no
Python dependency.

## Architecture invariants

- `ce_core` exposes the `Book` model. EPUB parsing produces a `Book`; renderers
  consume a `Book`; writers only receive text, images and metadata.
- EPUB-internal paths are forward-slash, relative to the OPF directory and
  normalized. `ManifestItem::href` keeps that OPF-relative form;
  `ManifestItem::archive_path` is the resolved ZIP path. Use `ce/url.hpp`; do
  not hand-roll path joining.
- One spine document is parsed at a time. Do not keep all parsed DOMs alive.
- CSS matching uses lexbor selectors. Computed styles are limited to the
  properties the renderer needs: `display`, `visibility`, `font-style`,
  `font-weight`, `font-size`, `font-family`, `margin-top`, `margin-bottom`,
  `white-space`, `text-transform`, `list-style-type`, `text-decoration`,
  `vertical-align`, `line-height`, `text-align`, `text-indent`, `position`,
  `left`, `right`, `top`, `bottom`, `width` and `height`.
  Shorthands are expanded in cascade order; custom properties are resolved
  through `var()` without a new dependency.
- Fixed-layout reconstruction lives in `src/output/layout.cpp`, a DOM-free
  geometry layer. The writer builds spans from positioned elements; the layer
  decides lines, reading order, blocks and page furniture. Keep it separate
  from DOM traversal and test the pure grouping functions directly.
- Reflowable table classification lives in `src/output/table.cpp`, a DOM-free
  model and span grid. The writer fills `TableShape`; the classifier chooses
  transcript, key/value, data, matrix or HTML fallback. Keep the classifier
  and grid functions unit-tested and free of DOM dependencies.
- Page images in fixed-layout books are kept in source order before the
  reconstructed text. The image is the visual authority; the text layer is a
  searchable edition. Do not add OCR or image-based table reconstruction.
- Margin-derived blank lines are not emitted. Structural blocks get exactly one
  blank line; fenced code preserves its internal blank lines. Empty spacer
  blocks are dropped.
- The Markdown renderer must not use `std::regex`. Parsing and escaping are
  explicit.
- Output is deterministic: image ordering is by manifest href; no random IDs
  are introduced. Timestamps are confined to ZIP metadata.
- Errors are `ce::Error` exceptions with actionable messages, caught at the CLI
  boundary. Never silently ignore a malformed input or an unsupported option.
- No network access and no DRM circumvention. Encrypted content is rejected.

## Coding rules

- C++17 only. Use `std::filesystem`, `std::string_view`, `std::optional`,
  `std::variant`, RAII and the standard containers.
- No owning raw pointers. Use `std::unique_ptr`/`std::vector`/`std::string`.
- No new dependency without adding it as a pinned submodule, licensing it in
  `third_party/README.md` and `NOTICE`, and documenting why.
- Keep the CLI option registry (`src/cli/main.cpp`) and
  `docs/compatibility.md` in sync. Implement an option or reject it explicitly.
- Every new parser, escaping rule, or user-visible option needs a unit test.
- Use `clang-format` with the repository `.clang-format`.

## Dependencies

| Dependency | Role |
| --- | --- |
| miniz | ZIP read/write and DEFLATE |
| zlib-ng | Raw DEFLATE compression/inflate and hardware CRC-32 |
| pugixml | OPF/NCX/XML parsing |
| lexbor | HTML5 parsing, CSS parsing, selector matching |
| Catch2 | tests only |

Versions are pinned in `third_party/README.md`.

## Performance contract

The target is not "faster than Python at any cost"; it is a small, predictable
native binary. Current reference: the 3 MB MEE teacher's book converts to
Markdown/TXTZ in about 0.13 s and ~14.7 MB peak RSS in a release build. Calibre
takes minutes on the same book. Benchmark large books after parser, CSS or
layout changes. Images are kept compressed between the input and output ZIPs;
do not reintroduce a decompress/recompress round trip without measuring it.

## Current limitations

See `docs/compatibility.md`. Notable gaps: Textile output (rejected), full
calibre byte-for-byte Markdown output, and non-ASCII `text-transform`.
`--markdown-compat=calibre` is a best-effort mode, not a byte-identical clone
yet. Fixed-layout reconstruction is geometric: a page mixing single-column prose
with a multi-column block can linearize imperfectly, and complex infographics
become readable text blocks rather than reconstructed graphics.
