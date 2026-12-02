# calibreEngine

A fast, native C++17 reimplementation of the useful part of calibre's
`ebook-convert` pipeline, starting with **EPUB → Markdown / TXT / TXTZ**.

The engine has no Python runtime dependency. EPUB parsing, HTML/CSS handling
and Markdown generation are C++; the only Python involved is the optional
conformance harness that invokes the installed calibre as a test oracle.

## Status

M0–M2, M7 and M8 are done: EPUB → Markdown/TXT/TXTZ is production-quality for
text extraction (fidelity, encoding, footnotes, tables, fixed layout,
robustness, conformance). M3–M6 and M11–M16 are planned; `ROADMAP.md` is the
source of truth for order, test gates and evidence. This is not a complete
calibre port.

The Markdown output is the best reader-facing representation of the book, not a
calibre-compatible dump. Calibre parity is compatibility mode only.

Features:

- EPUB 2/3 input (`.epub`, `.kepub`)
- OPF metadata, manifest, spine, guide, cover detection
- XHTML parsing and a CSS subset: cascade and media queries, local imports,
  `@supports`, custom properties and `var()`, display/visibility, fonts and
  margins, whitespace, text transforms, list styles, strike-through,
  super/subscript and fixed-layout positioning
- Markdown output (GFM by default, calibre-compatible escaping mode)
- Reader-facing block hygiene: one blank line between blocks, no spacer
  paragraphs, multi-paragraph lists and inline formatting in tables and
  definition terms
- Fixed-layout reconstruction from positioned text: title pages, heading
  levels, prose reflow, lists, text tables, multi-column indexes, contents rows
  and page-furniture removal. Full-page images are kept in source order
- GFM footnotes, definition lists, semantic table rendering (transcript and
  key/value lists, data pipe tables, matrix long-format tables), figures, MathML,
  inline SVG and ruby
- Plain text output
- TXTZ output with `index.txt`, `images/` and `metadata.opf`
- Markdown bundles (`book.md` plus `book_images/`)
- Image extraction with stable, sorted names
- Inline TOC from EPUB2 NCX or EPUB3 nav
- `--max-line-length`, `--extra-css`, `--filter-css`
- `--debug-pipeline` raw input and computed-style dump
- Deterministic ZIP timestamps
- DRM rejection and ZIP hardening
- Conformance, synthetic-corpus, CLI, Markdown-parser, determinism and fuzz
  checks

## Build

Requirements: CMake 3.20+, Ninja, and a C++17 compiler. Dependencies are git
submodules and are built from source.

```bash
git submodule update --init --recursive
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The binary is `build/release/ce-convert`.

GCC is required (gcc/g++). An optional profile-guided build with LTO is
available. It trains on the bundled corpus and writes
`build/release-pgo/ce-convert`:

```bash
./tools/pgo.sh
```

The normal `release` preset is unchanged.

Development build with ASan/UBSan:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The CMake presets are canonical. A stdlib-only Python front end provides the
same build with a menu and toolchain checks:

```bash
./scripts/build.sh                      # Dev into build/dev/ (tests included)
./scripts/build.sh build --release      # Release into build/release/
./scripts/build.sh build --dry-run
```

It requires Python 3.12+ and is development tooling only; `ce-convert` has no
Python runtime dependency. `manifest.json` is the single source of truth for
the version; CMake generates `ce/version_generated.hpp` from it.

## Usage

Your existing calibre-style command works:

```bash
ce-convert book.epub book.txtz \
  --txt-output-formatting=markdown \
  --keep-image-references
```

TXTZ layout:

```text
book.txtz
├── index.txt
├── images/
│   ├── 000000.jpg
│   └── ...
└── metadata.opf
```

New Markdown bundle output:

```bash
ce-convert book.epub book.md
```

creates `book.md` and `book_images/`, with image links pointing at the sibling
directory.

Plain text:

```bash
ce-convert book.epub book.txt
ce-convert book.epub book.txt --txt-output-formatting=markdown
```

Inspect the options:

```bash
ce-convert --help
```

## Live test folder

`examples/buksNerio` is a self-contained test area:

```bash
cd examples/buksNerio
./run.sh            # choose a book, convert, show a preview
./run.sh book.epub  # convert one file
./watch.sh          # convert existing books, then watch for new .epub files
```

Outputs land in `examples/buksNerio/out/` as `.txtz`, `.md` and sidecar image
directories. The folder's EPUBs and outputs are gitignored; see
`examples/buksNerio/README.md`.

## Performance

Measured on a 3 MB, 118-document fixed-layout teacher's book on this machine:

| Tool | Time | Notes |
| --- | --- | --- |
| calibre 9.14 `ebook-convert` | ~4 minutes | Markdown TXTZ, ~500 MB RSS |
| `ce-convert` release | ~0.04–0.05 seconds | Same input, Markdown TXTZ, ~17 MB peak RSS |

`tools/bench.py` records median/p95 and exact per-run peak RSS (`wait4`). The
earlier M10 build measured ~0.13 s on the same book before the zlib-ng and
hot-path pass; the current release binary is ~40–45 ms median on the development
machine. These numbers are machine-specific.

`tools/pgo.sh` builds an optional GCC PGO+LTO binary. After the source
optimizations it is within run-to-run noise of the release build on the MEE
book; it is kept for branch-heavy inputs and future work. The stable default is
O3+LTO with `-fno-plt`.

The gap is mostly calibre's per-element Python style resolution and quadratic
string building. Do not treat the number as universal; run your own benchmark
on your corpus.

## Supported today

- Input: EPUB 2/3, KEPUB (EPUB with Kobo spans)
- Output: `.txt`, `.txtz`, `.md`/`.markdown`
- Markdown: headings, paragraphs, emphasis, nested lists, blockquotes, inline
  code, fenced code blocks, links, images, tables, definition lists, GFM
  footnotes (including cross-document notes), figures, MathML and inline SVG
- Metadata: title, authors, language, publisher, date, description,
  identifiers, series, subjects, cover
- Options: see `docs/compatibility.md`

## Not implemented yet

HTML/TXT/FB2/DOCX input, EPUB/AZW3/MOBI output, PDF input, inspection and
validation tools, indexing/automation, a catalog/application layer,
recipes/news, online metadata fetching, font subsetting, and Textile output
(rejected explicitly). See `ROADMAP.md` for M3–M6 and M11–M16, and
`docs/markdown-quality.md` for the EPUB → Markdown quality contract.

## Documentation

- `docs/architecture.md` — pipeline and data model
- `docs/formats.md` — input/output support and limitations
- `docs/markdown.md` — Markdown rules and calibre differences
- `docs/markdown-quality.md` — M2 quality contract and unsupported constructs
- `docs/compatibility.md` — option matrix
- `docs/testing.md` — oracle and conformance methodology

## License

GPL-3.0-or-later. This project is derived from behaviour and, where noted,
algorithms of calibre, which is GPLv3. See `LICENSE` and `NOTICE`.
