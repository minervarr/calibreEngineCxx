# calibreEngine

A fast, native C++17 reimplementation of the useful part of calibre's
`ebook-convert` pipeline, starting with **EPUB → Markdown / TXT / TXTZ**.

The engine has no Python runtime dependency. EPUB parsing, HTML/CSS handling
and Markdown generation are C++; the only Python involved is the optional
conformance harness that invokes the installed calibre as a test oracle.

## Status

M1 is working. This is the EPUB → Markdown/TXT/TXTZ vertical slice, not a
complete calibre port; M2–M6 are not started. See `ROADMAP.md`.

- EPUB 2/3 input (`.epub`, `.kepub`)
- OPF metadata, manifest, spine, guide, cover detection
- XHTML parsing and a CSS subset for display, emphasis, font size and margins
- Markdown output (GFM by default, calibre-compatible escaping mode)
- Plain text output
- TXTZ output with `index.txt`, `images/` and `metadata.opf`
- Markdown bundles (`book.md` plus `book_images/`)
- Image extraction with stable, sorted names
- Inline TOC from EPUB2 NCX or EPUB3 nav
- `--debug-pipeline` raw input dump
- DRM rejection
- Unit tests and a consistent build with CMake + Ninja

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

Development build with ASan/UBSan:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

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

Measured on a 3 MB, 114-spine fixed-layout teacher's book on this machine:

| Tool | Time | Notes |
| --- | --- | --- |
| calibre 9.14 `ebook-convert` | ~4 minutes | Markdown TXTZ, ~500 MB RSS |
| `ce-convert` release | ~0.2 seconds | Same input, Markdown TXTZ |

The gap is mostly calibre's per-element Python style resolution and quadratic
string building. Do not treat the number as universal; run your own benchmark
on your corpus.

## Supported today

- Input: EPUB 2/3, KEPUB (EPUB with Kobo spans)
- Output: `.txt`, `.txtz`, `.md`/`.markdown`
- Markdown: headings, paragraphs, emphasis, nested lists, blockquotes, inline
  code, fenced code blocks, links, images, tables, horizontal rules
- Metadata: title, authors, language, publisher, date, description,
  identifiers, series, subjects, cover
- Options: see `docs/compatibility.md`

## Not implemented yet

PDF/AZW3/MOBI/DOCX input or output, PDF output, recipes/news, online metadata
fetching, font subsetting, inline TOC, deterministic ZIP timestamps,
`--max-line-length`, `--debug-pipeline`, Textile. See `ROADMAP.md`.

## Documentation

- `docs/architecture.md` — pipeline and data model
- `docs/formats.md` — input/output support and limitations
- `docs/markdown.md` — Markdown rules and calibre differences
- `docs/compatibility.md` — option matrix
- `docs/testing.md` — oracle and conformance methodology

## License

GPL-3.0-or-later. This project is derived from behaviour and, where noted,
algorithms of calibre, which is GPLv3. See `LICENSE` and `NOTICE`.
