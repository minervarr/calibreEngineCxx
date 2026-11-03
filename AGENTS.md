# calibreEngine agent guide

## What this project is

A native C++17 reimplementation of the parts of calibre's `ebook-convert`
pipeline that are useful for text extraction. The first milestone is EPUB to
Markdown/TXT/TXTZ, including images.

This is not a line-by-line translation of calibre. Calibre is the behavioural
reference and the test oracle; the implementation is a new C++ codebase.

## Build

```bash
git submodule update --init --recursive
cmake --preset release
cmake --build --preset release
```

Development build with ASan and UBSan:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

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
  normalized. Use `ce/url.hpp`; do not hand-roll path joining.
- One spine document is parsed at a time. Do not keep all parsed DOMs alive.
- CSS matching uses lexbor selectors. Computed styles are limited to the
  properties the renderer needs: `display`, `visibility`, `font-style`,
  `font-weight`, `font-size`, `margin-top`, `margin-bottom`, `white-space`.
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
| pugixml | OPF/NCX/XML parsing |
| lexbor | HTML5 parsing, CSS parsing, selector matching |
| Catch2 | tests only |

Versions are pinned in `third_party/README.md`.

## Performance contract

The target is not "faster than Python at any cost"; it is a small, predictable
native binary. Current reference: the 3 MB MEE teacher's book converts to
Markdown/TXTZ in about 0.2 s in a release build. Calibre takes minutes on the
same book. Benchmark large books after parser or CSS changes.

## Current limitations

See `docs/compatibility.md`. Notable M1 gaps: inline TOC, `--max-line-length`,
`--debug-pipeline`, Textile output, and full calibre byte-for-byte Markdown
output. `--markdown-compat=calibre` is a best-effort mode, not a byte-identical
clone yet.
