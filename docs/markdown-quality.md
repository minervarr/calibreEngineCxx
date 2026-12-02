# Markdown quality contract

This document defines what “polished” means for EPUB → Markdown. It is the
acceptance contract for the reader-facing output. Status notes say whether a
rule is already implemented or still planned.

## Reader-facing contract

The output is a reader-facing edition of the book, not a calibre-compatible
dump. Preserve logical structure and inline semantics; use one blank line
between structural blocks; never turn visual spacing into blank paragraphs;
reconstruct paragraphs and headings from visual lines in fixed-layout
documents; use fenced blocks only when preserving exact lines is the point;
calibre parity is a compatibility mode, not the quality target.

Fixed-layout books keep every page image in source order before that page's
reconstructed text. The image is the visual authority; the text layer is the
searchable, reflowable edition. This duplication is intentional.

## Principles

1. **No silent text loss.** Visible text must appear in reading order. Dropping
   content is allowed only for a documented reason, such as `display:none`,
   scripts, or encrypted resources.
2. **Markdown first, HTML only when necessary.** GFM cannot express footnotes in
   every reader, nested tables, MathML, inline SVG or ruby. Use raw HTML for
   those constructs instead of flattening them into ambiguous text.
3. **GFM is the default.** `--markdown-compat=gfm` targets clean, portable
   Markdown. `--markdown-compat=calibre` is a compatibility mode, not the
   quality target.
4. **Calibre is an oracle, not a formatting standard.** Use calibre to find
   missing text and structure. Do not copy its trailing spaces, blank-line
   quirks or TOC marker spacing unless there is a concrete compatibility need.
5. **Deterministic output.** The same input and options produce byte-identical
   output, including image names.

## Output modes

| Mode | Purpose | Rules |
| --- | --- | --- |
| `gfm` (default) | General Markdown readers | Clean GFM, explicit escaping, raw HTML only for semantics GFM lacks |
| `calibre` | Compatibility with `ebook-convert` | Calibre escape set, `+` list markers, tabs for nesting; normalized text parity |
| plain text | `.txt` without Markdown | No markup, links or image references; images become alt text only when requested |

## Preserved constructs

These are required for the reader-facing contract. “Current” means the renderer
handles the construct.

| Construct | Markdown policy | Status |
| --- | --- | --- |
| Headings `h1`–`h6` | ATX headings; emphasis suppressed inside headings | Current |
| Paragraphs, sections, figures | Blank-line-separated blocks | Current |
| Emphasis | `**bold**`, `*italic*`, `~~strikethrough~~`, driven by computed style | Current; inline markers use a stack |
| Ordered/unordered lists | `-`/`1.` in GFM, `+`/`1.` in calibre mode; continuation lines indent to the marker; nested and multi-paragraph items | Current |
| Blockquotes | `> ` prefix, nested `> >`, multiple paragraphs | Current |
| Code | Inline backticks; fenced blocks in GFM; indented blocks in calibre mode | Current; code-span backticks padded |
| Links | External links preserved with `--keep-links`; internal links reduced to text | Current; decision documented below |
| Images | `![alt](prefix/NNNNNN.ext "title")` with stable names | Current; missing resources are logged |
| Tables | Semantic shape: transcript/key-value lists, data pipe tables, matrix long-format tables, HTML only for unsupported cell content; fixed-layout text tables reconstructed from aligned columns | Current |
| Horizontal rules | `* * *` | Current |
| Scene breaks | One blank line; explicit `<hr>` and textual markers preserved. Margin-only spacing is not turned into repeated blank lines | Current |
| Footnotes | GFM `[^n]` plus definitions at the end | Same- and cross-document current |
| Definition lists | `term` + `: definition`, with inline Markdown in both | Current |
| Figures/captions | Image plus caption block | Current |
| Fixed layout | Page image, reconstructed prose/headings/lists/tables, page furniture removed | Current |
| `sub`, `sup`, `ruby`, `mark`, `ins` | Raw inline HTML | Current |
| MathML | Raw `<math>` HTML | Current |
| Inline SVG | Raw `<svg>` HTML when it has visible text; image-only SVG is skipped | Current |
| TOC | Nested list from NCX/nav; titles only unless real anchors exist | Current |
| Front matter | YAML with title, authors, language, publisher, date, series | Current |

## Raw HTML policy

Raw HTML is allowed in GFM output only when Markdown cannot express the
construct without losing meaning:

- tables whose cells contain a nested table, `pre`, blockquote or heading
- MathML
- inline SVG
- ruby annotations
- `sub`, `sup`, `mark`, `ins`

Raw HTML must be well-formed, must escape text content correctly, and must not
carry scripts, event handlers or external tracking. Scripts and event handler
attributes are always removed. The plain-text renderer never emits raw HTML.

If a reader is known not to support raw HTML, the user can post-process the
output. We do not silently flatten these constructs by default.

## Deliberately dropped

These are dropped in both GFM and calibre modes, with the reason stated:

- `display:none`, `visibility:hidden`, `hidden` content.
- `script`, `style`, `head`, `title`, `meta`, `link`, `base`, `template`,
  `noscript`.
- Internal links and same-document references. Calibre does the same; the
  output is standalone and does not preserve source anchors.
- Page-break markers (`epub:type="pagebreak"`, `page-break-before/after`).
  They are layout instructions, not content. A self-closing marker is
  unwrapped before rendering so the text and blocks after it are preserved.
- Fixed-layout page numbers and repeated running headers/footers. The page
  image keeps the facsimile of that furniture.
- Remote resources. There is no network access; a remote image becomes alt text
  or is omitted, and the omission is logged.
- Encrypted/DRM content. The conversion fails with an actionable error.

Page images in fixed-layout books are **not** dropped. Every full-page image is
kept in source order before the reconstructed text for that page.

## Fixed-layout reconstruction

Fixed-layout EPUBs (`rendition:layout=pre-paginated`) are reconstructed from
the positioned text layer. The page image is always emitted first. If the
geometry is ambiguous, the renderer falls back to the normal DOM path rather
than inventing structure.

- **Prose.** Visual lines at the same left margin and with a small vertical
  step are joined into one paragraph. A larger gap, a style change or an indent
  change starts a new block. CSS margins never create blank paragraphs.
- **Headings.** Heading levels come from relative font size and weight, and
  from source heading tags when present. A chapter title is `h1`, a section
  title `h2`, and a short bold/demi subsection title `h3`.
- **Title pages.** An untagged title page uses the largest style for `h1` and
  the second distinct style for `h2`; edition, author and publisher groups stay
  plain paragraphs. Wrapped same-style title lines are joined. Title pages are
  never fenced.
- **Lists.** Bullet characters and number markers with a hanging indent become
  list items. Continuation lines at the text column join the item.
- **Columns.** A page with independent x-bands is read column by column.
  Row-aligned pages (contents pages) are read row by row; a numeric right column
  becomes list entries such as `- About the series — 5`.
- **Tables.** Aligned rows and columns become a GFM table. The first row is a
  header when it is bold. Headerless tables use an empty header row. Tables
  that are part of an image stay in the image; there is no OCR.
- **Verse.** Explicit `<br>`, verse classes/types and `<pre>` win. Geometry is
  used only for 3+ short lines with regular steps and a stanza gap. Simple
  verse keeps hard breaks; exact indentation or ASCII art uses a fenced block.
- **Page furniture.** Isolated page numbers near the top or bottom margin are
  removed. A margin line that repeats a heading already seen is a running
  header and is removed; other repeated margin headers are kept once and
  suppressed afterwards. Text that is not in a margin, or that is neither a
  heading nor repeated, is not removed.
- **Fallback.** A fixed-layout page without usable positioning falls back to
  the DOM renderer. A page whose geometry would produce an ambiguous column or
  table falls back to conservative paragraphs.

## Footnotes

Current behavior:

- Same-document and cross-document `epub:type="noteref"`, `role="doc-noteref"`
  and `.noteref` links that point at a footnote container become `[^n]`.
- Footnote containers are recognised by `epub:type`, `role` or a conventional
  `footnote`/`endnote` class.
- The container is skipped in the body and emitted once in the definition list
  at the end of the book.
- Numbering is global across spine documents and follows first-reference order.
- Backlink anchors are reduced to their text; the link target is not emitted.

Known gaps:

- A footnote container without an id or without any of the recognised markers.
- Footnote content that itself contains notes.

## Tables

The renderer classifies a table by content shape before choosing a
representation. The classifier and span grid live in `src/output/table.cpp`;
they are DOM-free and unit-tested. The goal is the best reader-facing
structure, not preserving the source grid at any cost.

- Conversation transcript (2–3 columns, line-number labels in the first column,
  an optional speaker column, prose in the last column): emit a turn list. A
  `rowspan` on the utterance becomes a line range such as `1–4`; a continuation
  row without a speaker is merged into the preceding turn; `→` labels are kept.
  Example: `- **1–4 · J:** ...`.
- Headerless key/value table (two columns, short left cell, prose or a nested
  list on the right): emit a bullet list. The term is bold and separated from
  the definition by an em dash; a nested list stays nested.
- Data table (short or numeric cells, or a header row): emit a GFM pipe table.
  Multi-row headers are combined into one header row, for example
  `School A — N`; `rowspan`/`colspan` are expanded into empty cells. Cells keep
  inline emphasis, links and code.
- Matrix table (a header row of levels, one or two leading label columns and
  long prose cells): emit a long-format table,
  `| Area | Skill | Level | Descriptor |`.
- Complex table: emit an HTML `<table>` only when Markdown cannot preserve the
  cell content (nested table, `pre`, blockquote, heading). Preserve spans,
  `th`/`td` and captions. Rows are collected only from the table's own
  `thead`/`tbody`/`tfoot`, not from nested tables.
- A `<caption>` becomes a paragraph line before the table. The computed
  caption style (for example bold in the book CSS) is preserved.
- The first row is treated as a header only when it contains `<th>` or sits
  in `<thead>`. Headerless data tables use an empty header row so the first
  data row stays body text.
- Paragraph and list boundaries inside a data cell become `<br>`; they are not
  flattened into spaces.
- Table cell text is escaped for pipes.
- Fixed-layout text tables are reconstructed when rows and columns align
  consistently. The first row is a header when it is bold; otherwise an empty
  header row keeps the table valid GFM.
- Tables that exist only inside a page image are kept as the page image. There
  is no OCR.

## Links and images

- External links are preserved only with `--keep-links`.
- Internal links are reduced to their text. This matches calibre and avoids
  broken anchors.
- Images are named from the sorted manifest href order: `000000.ext`,
  `000001.ext`, … Unused images are not written.
- The cover is included even if not referenced in the text.
- Fixed-layout page images are included in source order before the reconstructed
  text. They are not dropped, deduplicated or replaced by OCR text.
- Missing image data is logged; a reference must not point at a file that was
  not written.
- Alt text is escaped for `[`, `]`, `*`, `_` and backslashes.

## Whitespace, blank lines and newlines

- Source whitespace collapses outside `pre` and the space-preserving
  `white-space` values.
- `pre`, `pre-wrap` and `break-spaces` preserve newlines as hard breaks and runs
  of spaces as `&nbsp;` so Markdown does not collapse them. `pre-line`
  collapses spaces but keeps newlines. `nowrap` collapses like `normal`.
  Reconstructed fixed-layout prose overrides `white-space: pre` and normalizes
  non-breaking spaces, so `&nbsp;` runs do not leak from positioned lines.
- NBSP is preserved as a non-breaking space in ordinary text; it is not treated
  as a paragraph separator.
- Soft hyphens are preserved in text output.
- `text-transform: uppercase|lowercase|capitalize` is applied to ASCII letters;
  non-ASCII case mapping is not implemented. `capitalize` keeps apostrophes
  word-internal (`don't` → `Don't`).
- Structural blocks are separated by exactly one blank line. Runs of three or
  more newlines are collapsed outside fenced code; blank lines inside fenced
  code are preserved.
- Empty blocks, `<br>`-only paragraphs and pagebreak-only spans produce no
  output. Leading and trailing `<br>`s are trimmed inside a block; interior
  breaks are preserved.
- Calibre mode targets normalized parity: trailing spaces and blank-line runs may
  differ, but visible text must match. Strict byte comparison is available for
  small canonical fixtures only.
- The output ends with exactly one blank line.
- Newline style is controlled by `--newline`.

## Escaping

GFM mode escapes only characters that can change structure:

- `\`, `` ` ``, `*`, `_`, `[`, `]`, `<`, `>`
- `#`, `+`, `-` at the beginning of a line
- ordered-list markers such as `1.` at the beginning of a line
- `!` before `[`
- `|` inside table cells
- `~` when it could open strikethrough
- `=` when a line could become a setext heading

Calibre mode uses calibre's broader set: `\ ` `` ` `` `* _ { } [ ] ( ) # + !`.

Code spans choose a backtick fence longer than any run in the content. If the
content starts or ends with a backtick, pad the span with spaces as CommonMark
requires.

## Unsupported constructs and known limitations

These are documented rather than silently mangled:

- CSS pseudo-element `content` is not evaluated. `::before`/`::after` text is
  documented as dropped rather than guessed.
- `text-transform` handles ASCII letters only.
- Ordered `list-style-type` values other than decimal keep decimal markers;
  unordered values map to `-`, `*` and `+`.
- `font-variant: small-caps`, custom fonts and font subsetting do not affect
  text output.
- `calc()` is not evaluated; declarations that depend on it are ignored.
  Percentage margins are treated as zero.
- `@supports` treats every feature query as supported, so only the boolean
  structure is evaluated. `@import` is limited to manifest stylesheets and
  eight levels.
- CSS underlines, colours, backgrounds, borders, `letter-spacing` and
  `line-height` do not affect normal reflowable Markdown. `text-align`,
  `text-indent`, `line-height`, positioning offsets and font families are
  parsed for fixed-layout reconstruction only.
- Fixed-layout structure is inferred. Complex infographics, word clouds and
  charts are linearized into readable text blocks; the page image remains the
  visual authority. There is no OCR, table reconstruction from images, or
  font-metric reconstruction.
- Multi-column pages are read column by column. A single visual line that
  crosses a column boundary may be placed at the start of the next column;
  pages that interleave single-column prose with a two-column block can
  linearize imperfectly. The page image preserves the original layout.
- Inline SVG with visible text is preserved as raw HTML; image-only SVG
  wrappers are skipped because no image extraction is performed for them.
- MathML is preserved as raw HTML; it is not interpreted or laid out.
- Only the first EPUB rootfile is read.
- Encrypted fonts are ignored for text output; M4 must not copy them into a new
  EPUB without a correct obfuscation policy.
- OCR and scanned PDFs are out of scope.

## Tests

The quality contract is enforced by:

1. A committed corpus of small redistributable EPUBs, including the generated
   `tests/corpus/synthetic` cases (`layout.epub` and `formatting.epub` cover the
   reader-facing contract).
2. Recorded calibre outputs for normalized text, image hashes and metadata.
3. Golden tests for our own GFM output, independent of calibre
   (`tools/check-synthetic.sh`).
4. A text-coverage test: tokenize visible source text and assert every token
   appears in order in the output.
5. Malformed/fuzz inputs that must fail cleanly, never crash
   (`tests/fuzz`, opt-in).
6. Optional Markdown parsing with `pandoc` or `cmark` in the dev check script
   (`tools/validate-markdown.sh`).
7. Determinism checks over repeated runs (`tools/check-deterministic.sh`).

When behavior and this document disagree, fix one of them in the same change.
