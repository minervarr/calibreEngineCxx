# Architecture

## Pipeline

```text
.epub
  │
  ├─ ZipReader (miniz container; zlib-ng DEFLATE/CRC)
  ├─ container.xml → OPF path
  ├─ OPF parse (pugixml)
  │    metadata / manifest / spine / guide
  ├─ Book (text/CSS loaded; image payloads stay compressed)
  │
  ├─ per spine item:
  │    HtmlDoc (lexbor)
  │    linked CSS + <style> → StyleResolver
  │    StyleResolver.prepare() → selector matching
  │    MarkdownWriter / PlainWriter
  │
  ├─ collect used images (sorted by manifest href)
  └─ writer: .txt / .txtz / .md
```

The engine deliberately keeps the pipeline small. There is no plugin system,
no GUI model and no database. `Book` is the boundary between input and output.
If M16 is reached, the catalog and viewer are a separate application layer;
`ce_core` stays database- and GUI-free.

## Data model

`include/ce/epub.hpp`:

- `Metadata`: title, authors, language, publisher, date, description,
  identifiers, series, subjects, cover.
- `ManifestItem`: id, href (relative to the OPF directory), archive_path
  (resolved ZIP path), media type, properties, decoded text or raw image
  payload, compression method, CRC and uncompressed size.
- `SpineItem`: idref, linear flag, manifest index.
- `Book`: metadata, manifest, spine, OPF path/directory, cover href.

Text, CSS, NCX and navigation documents are decoded eagerly because rendering
needs them. DEFLATE payloads and CRC checks use zlib-ng; miniz owns only the
ZIP container. Images keep their raw ZIP payload (DEFLATE stream or stored
bytes) plus method, CRC and uncompressed size. `.txtz` passes those bytes
through without recompression; `.md` inflates one image at a time while
writing. Fonts and search indexes are skipped unless the debug pipeline asks
for a complete dump.

## EPUB reader

`src/formats/epub.cpp`:

1. Reject `META-INF/rights.xml` and non-font `META-INF/encryption.xml`.
2. Read `META-INF/container.xml`, find the first `rootfile`.
3. Normalize the OPF path and its directory.
4. Parse OPF2/OPF3 metadata, manifest, spine and guide.
5. Percent-decode manifest hrefs, keep the OPF-relative `href`, and compute
   the resolved `archive_path` for ZIP reads. This handles OPFs in a
   subdirectory whose manifest uses `../text/...`.
6. Read rendered documents eagerly and keep image payloads compressed; skip
   fonts, search indexes and other auxiliary resources unless debugging.
7. Choose the cover from `meta name="cover"` or an EPUB3
   `properties="cover-image"` item. A guide `type="cover"` reference is used
   only when it points at an image.

XML is parsed with pugixml. The `local_name()` helper makes the reader
namespace-prefix agnostic (`dc:title` and `title` both work).

### Untrusted input limits

HTML and XML trees are validated iteratively immediately after parsing
(maximum depth 512, 500,000 nodes; `ce::TreeLimits`). Exceeding a limit throws
`ce::LimitError`, which aborts the conversion instead of being treated as a
skippable malformed document. Recursive renderer and CSS helpers therefore run
with a bounded stack. ZIP entries are capped at 256 MiB each, and image
verification streams through a fixed 64 KiB buffer so the declared size cannot
force unbounded output.

## HTML and CSS

Spine documents are parsed with lexbor as HTML5. Real EPUBs often contain
invalid XHTML; a strict XML parser would reject them. OPF/NCX metadata still
uses pugixml because XML strictness is useful there.

`StyleResolver`:

1. Collect linked stylesheets and `<style>` blocks in document order. Local
   `@import` rules are expanded before the importing sheet, with a depth limit.
2. Resolve `@media` lists with one shared screen/print evaluator, and evaluate
   the boolean structure of `@supports` blocks.
3. Index every style rule by the rightmost simple selector of each selector
   (tag, id, class, or universal) and test only the candidates for each node
   with lexbor's selector engine. Every rule and declaration stays in the
   index; no CSS feature is dropped. Rules for elements absent from the
   document remain indexed but have no candidates.
4. Parse inline `style=""` declarations.
5. Sort matches by importance, origin, specificity and source order.
6. Cascade custom properties first, then resolve `var()` in declarations that
   consume them.
7. Compute only the properties the text renderers need: `display`,
   `visibility`, `font-style`, `font-weight`, `font-size`, `font-family`,
   `margin-top`, `margin-bottom`, `white-space`, `text-transform`,
   `list-style-type`, `text-decoration`, `vertical-align`, `line-height`,
   `text-align`, `text-indent`, `position`, `left`, `right`, `top`, `bottom`,
   `width` and `height`. Shorthands for `margin`, `font`, `list-style` and
   `text-decoration` are expanded in cascade order. `--filter-css` removes
   named properties from the cascade. Known property names are classified at
   parse time for dispatch; unknown declarations are still stored and ignored
   exactly as before.

Consecutive documents with the same stylesheet sequence reuse the parsed
stylesheets and rule index; only the per-document matches and inline styles
are rebuilt.

The `html` element is computed before `body` so root-level styles and
custom properties inherit correctly. `display:none` removes a subtree;
`visibility:hidden` hides only the box itself, and a descendant that sets
`visibility:visible` is rendered again.

`em`, `rem`, `%`, `pt`, `px`, `pc`, `in`, `cm`, `mm`, `ex` and `ch` lengths are
resolved. Percent margins are treated as zero because the containing block
width is unknown; margins no longer create output blank lines. Percent offsets
are resolved against the fixed-layout page box when its width or height is
known.

`--debug-pipeline` writes `styles/documents.tsv`, one row per element, with the
computed display, visibility, font, whitespace, transform, list style,
decoration, vertical alignment and a short text preview.

## Renderers

`src/output/markdown.cpp` contains both renderers. `MarkdownWriter` traverses
one DOM at a time and appends to a single `std::string`; it never returns
recursively concatenated strings. Plain text is the same traversal with markup,
escaping, links and image references disabled. When footnote markup is present,
a read-only indexing pass records target ids and references across spine
documents; the renderer still parses one document at a time.

Emphasis is driven by computed text-node style, not only by tag names. That
means `<span style="font-weight:bold">` works, and closing/opening markers
happen only when the bold/italic/strikethrough state changes. Open markers are
kept in a stack: a mixed transition closes the affected suffix and reopens the
wanted set in canonical order, so delimiters stay balanced. Headings and code
suppress emphasis markers.

Image names are assigned deterministically: all image manifest items are
sorted by href and named `000000.ext`, `000001.ext`, … The used subset is
written, so a book may have gaps in names. This matches how references are
resolved during rendering without a second pass.

## Table rendering

`src/output/table.cpp` is a DOM-free table model. The Markdown writer fills a
`TableShape` with rows, cells, spans, header flags, block-content flags and
collapsed text, then `classify_table()` chooses a representation:

- `Transcript`: line-number/speaker/prose table, rendered as a turn list.
- `KeyValue`: headerless two-column table, rendered as a term/definition list.
- `Data`: ordinary grid, rendered as a GFM pipe table.
- `Matrix`: levels across the header and long prose in the body, rendered as a
  long-format table.
- `Complex`: a cell contains block content Markdown cannot represent, so the
  writer keeps an HTML `<table>`.

`build_table_grid()` expands `rowspan`/`colspan` into a rectangular slot map;
the same map is used for header combination, transcript line ranges and matrix
rows. The classifier and grid are unit-tested without constructing a DOM.

## Fixed-layout reconstruction

`src/output/layout.cpp` is a DOM-free geometry layer. The Markdown writer builds
`layout::Span` records from absolutely positioned elements; the layout layer
then groups them into lines, chooses a reading order, detects paragraph,
heading, list, verse and table blocks, and returns blocks for the writer to
emit.

- `Span` carries x/y/baseline, font size, effective weight/italic, family id,
  plain text, rendered inline Markdown and source order.
- `build_lines()` groups spans by baseline and joins same-line fragments with
  punctuation-aware spacing.
- `detect_reading_order()` clusters x positions into column bands. Row-aligned
  pages use row order; independent bands use column order.
- `build_blocks()` handles paragraph reflow, heading levels, hanging-indent
  lists, conservative verse and row-aligned tables. `build_column_blocks()`
  keeps index-like columns to one entry per visual line.
- `furniture_mask()` removes isolated page numbers and repeated margin
  headers. Detected headings are remembered so later margin lines that repeat
  them are treated as running headers. `FurnitureState` is shared across spine
  documents and stores only strings and flags.

The writer renders a fixed-layout container when the OPF declares
`rendition:layout=pre-paginated`, or when a positioned container has an explicit
page box and at least three positioned text children. Non-positioned children
(the full-page image) are emitted first. If detection or geometry is ambiguous,
the normal DOM path is used. Page images, image references and footnotes share
the same state as the DOM path, so image numbering and footnote numbering are
unchanged.

Layout is deterministic: spans are sorted by baseline, x and source order, and
no random ids or timestamps are introduced.

## Writers

- `.txt`: UTF-8 text file. Newline style is configurable. Image references may
  appear in Markdown but no image files are written; use `.txtz` or `.md`.
- `.txtz`: ZIP with `index.txt`, `images/` and `metadata.opf`.
- `.md`: Markdown file plus a sibling `<stem>_images/` directory.

`metadata.opf` is an OPF1-style metadata document matching the shape calibre
writes into TXTZ files: `dc-metadata`, optional `x-metadata`, then
`text-formatting` and `cover-relpath-from-base`.

## CLI

`src/cli/main.cpp` uses a table-driven registry. Each option has a type,
default, choices, help text and group. The registry generates help and rejects
unknown options. `--help` and `--version` are handled before the positional
input/output check.

The output format is inferred from the extension. `.md` implies Markdown and
image extraction unless those options were explicitly set otherwise. `.txtz`
defaults to plain text; this mirrors calibre.

## Error handling

Core code throws `ce::Error`. The CLI catches `std::exception`, prints
`ERROR: …` and exits 1. Missing manifest items are warnings, as calibre does;
missing structure (container, OPF, spine) is fatal. There is no silent
fallback for unsupported output formats or options.

## Performance design

- No Python objects, no per-element regex.
- CSS rules are matched by lexbor's C selector engine through a per-document
  index keyed by the rightmost tag/id/class. Rules for absent selectors are
  not walked over the whole tree, but they stay in the index and in the
  cascade. Consecutive documents with the same stylesheet sequence reuse the
  parsed sheets and the rule index.
- Known CSS property names are classified once; unknown declarations are still
  retained and ignored at cascade time.
- String accessors return views into the live DOM in hot paths; callers copy
  only when they need ownership or transformation.
- One document parsed at a time; parsed DOMs are destroyed after rendering.
- Output strings are reserved and appended; no quadratic concatenation.
- Images are never decoded for rendering, and `.txtz` never recompresses them.
- Fixed-layout spans are sorted once per page; layout state is O(number of
  distinct headers) and is reset per book.
  The raw image streams are copied into the output ZIP after their CRC is
  verified.
- Image decompression for `.md` is streamed one file at a time; the output
  writer does not hold the whole image set decompressed.

The release build converts the 3 MB MEE fixed-layout book to a ~4.0 MB TXTZ in
about 40–45 ms median with ~17 MB peak RSS on the development machine
(`tools/bench.py`). Calibre 9.14 takes minutes on the same input because of
Python style resolution and string handling. The earlier M10 build measured
~0.13 s before the zlib-ng and hot-path pass.
