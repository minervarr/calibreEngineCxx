# Architecture

## Pipeline

```text
.epub
  │
  ├─ ZipReader (miniz)
  ├─ container.xml → OPF path
  ├─ OPF parse (pugixml)
  │    metadata / manifest / spine / guide
  ├─ Book (all manifest data loaded)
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

## Data model

`include/ce/epub.hpp`:

- `Metadata`: title, authors, language, publisher, date, description,
  identifiers, series, subjects, cover.
- `ManifestItem`: id, href, media type, properties, raw bytes.
- `SpineItem`: idref, linear flag, manifest index.
- `Book`: metadata, manifest, spine, OPF path/directory, cover href.

All manifest data is loaded eagerly in M1. The MEE book is about 15 MB
uncompressed; this is acceptable and keeps the code simple. For very large
books the next step is lazy loading of non-spine resources.

## EPUB reader

`src/formats/epub.cpp`:

1. Reject `META-INF/rights.xml` and non-font `META-INF/encryption.xml`.
2. Read `META-INF/container.xml`, find the first `rootfile`.
3. Normalize the OPF path and its directory.
4. Parse OPF2/OPF3 metadata, manifest, spine and guide.
5. Resolve manifest hrefs relative to the OPF directory; percent-decode;
   normalize `..` and `.`.
6. Read every manifest item from the ZIP.
7. Choose the cover from `meta name="cover"` or an EPUB3
   `properties="cover-image"` item. A guide `type="cover"` reference is used
   only when it points at an image.

XML is parsed with pugixml. The `local_name()` helper makes the reader
namespace-prefix agnostic (`dc:title` and `title` both work).

## HTML and CSS

Spine documents are parsed with lexbor as HTML5. Real EPUBs often contain
invalid XHTML; a strict XML parser would reject them. OPF/NCX metadata still
uses pugixml because XML strictness is useful there.

`StyleResolver`:

1. Parse linked stylesheets and `<style>` blocks with lexbor's CSS parser.
2. Resolve `@media` blocks with a small screen/print filter.
3. For every style rule, run lexbor's selector engine over the document and
   record matching declarations per node.
4. Parse inline `style=""` declarations.
5. Sort matches by importance, origin, specificity and source order.
6. Compute only the properties the text renderers need:
   `display`, `visibility`, `font-style`, `font-weight`, `font-size`,
   `margin-top`, `margin-bottom`, `white-space`.

`display:none` and `visibility:hidden` are honored. `margin` shorthands are
expanded. `em`, `rem`, `%`, `pt`, `px`, `pc`, `in`, `cm`, `mm`, `ex` and `ch`
lengths are resolved. Percent margins are currently treated as zero because
the containing block width is unknown; this only affects scene-break blank
lines.

## Renderers

`src/output/markdown.cpp` contains both renderers. `MarkdownWriter` traverses
one DOM at a time and appends to a single `std::string`; it never returns
recursively concatenated strings. `PlainWriter` is the same traversal with
markup, escaping, links and image references disabled.

Emphasis is driven by computed text-node style, not only by tag names. That
means `<span style="font-weight:bold">` works, and closing/opening markers
happen only when the bold/italic state changes. Headings and code suppress
emphasis markers.

Image names are assigned deterministically: all image manifest items are
sorted by href and named `000000.ext`, `000001.ext`, … The used subset is
written, so a book may have gaps in names. This matches how references are
resolved during rendering without a second pass.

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
- CSS rules are matched by lexbor's C selector engine.
- One document parsed at a time; parsed DOMs are destroyed after rendering.
- Output strings are reserved and appended; no quadratic concatenation.
- Images are copied as bytes; no decode/re-encode in the text path.

The release build converts the 3 MB MEE fixed-layout book to a 2.1 MB TXTZ in
about 0.2 s. Calibre 9.14 takes minutes on the same input because of Python
style resolution and string handling.
