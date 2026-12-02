# Markdown renderer

The acceptance contract is `docs/markdown-quality.md`. This document describes
the current renderer behavior.

## Modes

- `--markdown-compat=gfm` (default): cleaner CommonMark/GFM output.
- `--markdown-compat=calibre`: uses calibre's escape set and list marker style
  where practical. It is best-effort, not yet byte-identical.

## Blocks

- `h1`–`h6` → ATX headings (`#`, `##`, …). Headings suppress emphasis markers.
- `p`, `div`, `section`, `article`, `aside`, `header`, `footer`, `nav`, `main`,
  `address`, `center`, `form`, `fieldset`, `legend`, `figure`, `figcaption`,
  `dt`, `dd` → blank-line-separated blocks.
- `dl` → GFM definition list (`term` followed by `: definition`) in GFM mode;
  plain text and calibre mode fall back to blocks.
- `blockquote` → every line prefixed with `> ` (nested quotes become `> >`).
- `ul`/`ol` → `-` or `N.` items; four spaces per nesting level in GFM, tabs in
  calibre-compat mode. Continuation lines and multiple paragraphs in an item
  are indented to the marker width. `list-style` and `list-style-type` map
  `circle|square|none` to `*`, `+` and no marker; non-decimal ordered styles
  keep decimal markers.
- `pre` → fenced code block with `language-…` class detection in GFM mode;
  four-space indentation in calibre-compat mode.
- `hr` → `* * *`.
- `table` → semantic representation chosen by content shape:
  - conversation transcript → turn list with line ranges, e.g.
    `- **1–4 · J:** ...`;
  - headerless key/value table → bullet list;
  - data table → GFM pipe table, with multi-row headers combined and spans
    expanded into empty cells;
  - matrix table → long-format table
    (`| Area | Skill | Level | Descriptor |`);
  - cells containing a nested table, `pre`, blockquote or heading → raw HTML
    `<table>` with spans, caption and safe cell markup preserved.
  Cells keep inline emphasis, links and code.
- Structural blocks are separated by exactly one blank line. CSS margins do not
  create blank paragraphs; explicit scene-break markers are preserved.
- Empty blocks and `<br>`-only paragraphs are skipped. Leading and trailing
  `<br>`s inside a block are trimmed; interior breaks remain.

## Inline

- Computed text style produces `**bold**`, `*italic*` and `~~strikethrough~~`
  markers. Font family names ending in `Bold`, `Demi`, `Semibold`, `Black`,
  `Heavy`, `Light`, `Italic` or `Oblique` contribute weight/italic hints when
  the stylesheet does not set `font-weight`/`font-style`. The renderer keeps the
  open markers in a stack so mixed style changes close and reopen them in a
  valid order.
- `br` → two spaces plus newline (a Markdown hard break).
- `code`, `kbd`, `samp`, `tt` → inline backticks with a fence long enough for
  the content.
- `a` → `[text](url)` for external links only. Relative and same-document
  links are reduced to their text because the output is standalone and does
  not preserve source anchors. `--keep-links` is required.
- Footnote references (`epub:type="noteref"`, `role="doc-noteref"`, class
  `noteref`) pointing at a footnote container become `[^n]`. Definitions are
  appended once at the end of the book. Cross-document references are resolved
  through a read-only index pass; numbering follows first-reference order.
- `img` → `![alt](images/NNNNNN.ext "title")` when image references are
  enabled. Otherwise alt text is used only with `--use-alt-text-for-images`.
- `del`/`s`/`strike` and `text-decoration: line-through` → `~~text~~` in GFM
  mode. CSS underline is dropped.
- `sub`, `sup`, `mark`, `ins`, `u` → raw inline HTML (`<sub>`, `<sup>`, …)
  because Markdown has no equivalent. `vertical-align: super|sub` emits the
  same raw tags for styled spans.
- `ruby`/`rt` → raw `<ruby>` HTML; `rp` fallback text is suppressed in
  Markdown mode.
- `math` → raw `<math>` HTML with scripts, event handlers and external URLs
  removed.
- `svg` → raw `<svg>` HTML when the subtree has visible text; image-only SVG
  wrappers are skipped.
- `q` → double quotes around the content.
- `script`, `style`, `head`, `title`, `meta`, `link`, `base`, `template`,
  `noscript` → skipped.

## Escaping

GFM mode escapes only characters that can change structure:

- `\`, `` ` ``, `*`, `_`, `[`, `]`, `<`, `>`
- `#`, `+`, `-`, `=` at the beginning of a line
- ordered-list markers (`1.`, `2)`) at the beginning of a line
- `!` before `[`
- `~` when it could open strikethrough
- `|` inside table cells

Code spans choose a backtick fence longer than any run in the content and add
padding when the content starts or ends with a backtick.

Parentheses are **not** escaped, unlike calibre. Calibre-compat mode uses
calibre's broader set: `\ ` `` ` `` `* _ { } [ ] ( ) # + !`.

## Whitespace

- Source whitespace is collapsed to single spaces, except in `pre` and the
  preserving `white-space` values.
- `pre`, `pre-wrap` and `break-spaces` preserve newlines as hard breaks and
  runs of spaces as `&nbsp;`. `pre-line` collapses spaces but keeps newlines.
  `nowrap` collapses like `normal`; wrapping is a layout concern and is not
  represented in the text output.
- `text-transform` uppercases, lowercases or capitalizes ASCII letters.
  `capitalize` treats apostrophes as word-internal, so `don't` becomes
  `Don't`.
- Leading spaces after block starts and list markers are removed.
- Runs of three or more newlines are collapsed outside fenced code. Blank lines
  inside fenced code are preserved.
- Hard-break trailing spaces are preserved and hard-break lines are not
  rewrapped by `--max-line-length`.
- The output ends with exactly one blank line.

## Fixed layout

For `rendition:layout=pre-paginated` books, positioned text is reconstructed:

- the full-page image is emitted first;
- visual lines are grouped and reflowed into paragraphs;
- font size/weight infer heading levels (`h1`/`h2`/`h3`);
- title pages use `h1` for the main title and `h2` for the subtitle;
- bullets with a hanging indent become list items;
- text tables become GFM tables;
- independent columns are read top-to-bottom, and row-aligned contents pages
  become list entries with page numbers;
- page numbers and repeated running headers are removed from the text layer;
- verse keeps hard breaks; ASCII art keeps a fenced block.

If the geometry is ambiguous, the normal DOM renderer is used instead. Complex
infographics and charts are linearized as readable text; the page image remains
the visual authority. The text layer is not OCR.

## Fixed-layout limits

- A line that crosses a column boundary may be placed at the start of the next
  column.
- A page that mixes single-column prose with a two-column block can linearize
  imperfectly. The page image preserves the original.
- Tables that exist only inside an image are not reconstructed.

## Inline TOC

`--inline-toc` prepends a nested list from the EPUB2 NCX or EPUB3 navigation
document. Entries are titles only (no links), because source anchors are not
preserved in the standalone Markdown. If the book has no NCX/nav, no TOC is
inserted.

## Front matter

`--markdown-front-matter` prepends YAML:

```yaml
---
title: "Book"
authors:
  - "Author"
language: "en"
---
```

The front matter values are quoted and backslash/quote-escaped.

## Output layout

- `.txtz`: `index.txt` + `images/` + `metadata.opf`
- `.md`: `<name>.md` + `<name>_images/`

Image references always use the same sorted manifest order. Unused images are
not written.
