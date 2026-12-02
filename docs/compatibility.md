# Compatibility

This is the current option matrix. “Implemented” means the option parses and has
the documented effect. “Partial” means it parses but only part of the behavior
exists; the CLI warns where it matters. Unknown options are rejected.

M2 and the reader-facing format-fidelity pass are complete. The EPUB → Markdown
quality contract is in `docs/markdown-quality.md`; remaining known gaps are
listed there and in `ROADMAP.md`.

## Implemented

| Option | Status | Notes |
| --- | --- | --- |
| `--txt-output-formatting=plain` | implemented | default for `.txt`/`.txtz` |
| `--txt-output-formatting=markdown` | implemented | |
| `--txt-output-formatting=textile` | rejected | not implemented; explicit error |
| `--keep-image-references` | implemented | writes `images/NNNNNN.ext` links |
| `--keep-links` | implemented | external links only |
| `--use-alt-text-for-images` | implemented | when image refs are off |
| `--newline=system\|unix\|windows\|old_mac` | implemented | text outputs |
| `--txt-output-encoding` | UTF-8 only | other encodings rejected |
| `--markdown-compat=gfm\|calibre` | implemented | GFM is the default; calibre mode is normalized compatibility |
| `--markdown-front-matter` | implemented | YAML front matter |
| `--image-dir` | implemented | image link prefix |
| `--inline-toc` | implemented | nested list from NCX/nav; titles only |
| `--max-line-length` | implemented | wraps plain text and prose lines; leaves headings, tables, code and footnote definitions alone |
| `--force-max-line-length` | implemented | breaks words longer than the limit |
| `--extra-css` | implemented | local CSS file applied after the book stylesheets |
| `--filter-css` | implemented | comma-separated property names ignored during the cascade |
| `--deterministic` | implemented | fixed TXTZ ZIP timestamps |
| `--debug-pipeline` | partial | writes `input/` manifest files, `styles/documents.tsv` computed style rows and `output.<ext>`; not calibre's processed HTML/CSS stages |
| `--base-font-size` | implemented | used by CSS length resolution |
| `--input-encoding` | implemented | overrides BOM/XML/meta charset detection |
| `--title`, `--authors`, `--language`, `--publisher`, `--pubdate`, `--series`, `--series-index` | implemented | metadata overrides |
| `--verbose` / `-v` | implemented | repeatable |
| `--help`, `--version` | implemented | |

## Partial or accepted with a warning

| Option | Current behavior |
| --- | --- |
| `--input-profile`, `--output-profile` | warning; only `default` semantics |

## Explicitly rejected

| Option | Behavior |
| --- | --- |
| `--txt-output-formatting=textile` | rejected by the enum; Textile is not advertised |
| `--smarten-punctuation` | rejected with an explicit error |
| `--remove-paragraph-spacing` | rejected with an explicit error |
| `--insert-blank-line` | rejected with an explicit error |
| `--search-replace` | rejected with an explicit error |

Unknown options are rejected with an explicit error. This is intentional: a
silent fallback would produce convincingly wrong output.

Common calibre options that are not implemented include
`--change-justification`, `--chapter`, `--chapter-mark`, `--page-breaks-before`,
`--toc-threshold`, `--no-default-epub-cover`, and all PDF/AZW3/DOCX-specific
options. They are rejected as unknown options.

## CSS support

The CSS engine is a rendering subset, not a browser. It aims to preserve the
structure and inline formatting a reader can see in Markdown.

| Feature | Support |
| --- | --- |
| Cascade | selector specificity, source order, `!important`, inline `style`, `--filter-css` |
| Media queries | `screen`/`all` evaluated, `print`/`amzn-mobi` excluded, comma lists, `not`, `only`, `and`, unknown features treated as matching |
| `@supports` | boolean `not`/`and`/`or` structure; every feature query is treated as supported |
| `@import` | local manifest stylesheets, resolved relative to the importing sheet and bounded to eight levels; media queries honoured |
| CSS-wide keywords | `inherit`, `initial`, `unset` and `revert` for supported properties |
| Custom properties | `--name` cascade and inheritance, `var()` with fallback, nested references and cycle rejection |
| Display | `none`, `block` and `inline` layout groups; table/flex/grid values map to their block or inline group |
| Visibility | inherited; a descendant may restore `visibility: visible` |
| Font | `font-style`, `font-weight` (keywords, relative and numeric), `font-size`, `font-family` family hints (serif/sans/mono, bold/demi/light, italic), `line-height`, and the `font` shorthand for style/weight/size/line-height/family |
| Box spacing | `margin` shorthand and `margin-top`/`margin-bottom`; lengths, percentages, `em`/`rem` and font-relative keywords. Margins do not create blank paragraphs |
| Positioning | `position`, `left`, `right`, `top`, `bottom`, `width`, `height`; lengths and percentages for fixed-layout reconstruction |
| Whitespace | `normal`, `nowrap`, `pre`, `pre-wrap`, `pre-line`, `break-spaces` |
| Text | `text-align`, `text-indent`, `text-transform`, `text-decoration: line-through`, `vertical-align: super`/`sub` |
| Lists | `list-style`/`list-style-type`: disc, circle, square, decimal, none |
| Fixed layout | `rendition:layout=pre-paginated` metadata plus geometry detection; page images kept first, text reconstructed, page furniture removed |
| Ignored | colours, backgrounds, borders, `calc()`, `letter-spacing`, page breaks, pseudo-element content |

Unsupported properties are ignored rather than turning into literal text.

## Output differences from calibre

- GFM mode does not escape parentheses, braces or `+` in ordinary text.
- GFM mode escapes `~`, `=`, ordered-list markers and code-span backticks in
  addition to the M1 set.
- Footnote references become GFM `[^n]` links, including notes in other spine
  documents; calibre keeps its own link text.
- Tables are rendered by content shape: transcripts and headerless key/value
  tables become lists, data tables become GFM pipe tables, matrices become
  long-format tables, and only cells with unsupported block content fall back
  to raw HTML. Calibre flattens or drops most of these distinctions.
- Tables keep their `<caption>` as a paragraph line and use an empty header row
  when the source has no `<th>`; calibre flattens cells into loose lines.
- MathML, inline SVG and ruby are emitted as raw HTML.
- GFM mode writes `![](src)` for images without alt text; calibre writes
  `!(src)`.
- GFM mode uses `-` bullets and four-space nesting; calibre uses `+` and tabs.
- Blank lines between blocks are normalized to one. Margin-only scene-break
  spacing is not reproduced; explicit `<hr>` and textual markers are.
- Fixed-layout page images are kept, and the positioned text layer is
  reconstructed. Calibre may only keep one or the other.
- Multi-column fixed-layout pages are read column by column; contents rows
  become list entries. Complex infographics linearize into readable text
  blocks rather than reproducing the graphic.
- Ordered list styles other than decimal keep decimal markers; Markdown has no
  portable representation for alpha or roman labels.
- Inline file links are reduced to text; calibre also drops them in text mode.
- Ordinary internal links and same-document anchors are dropped in both modes;
  the output is standalone. Footnote references are the exception.
- Image sets are the referenced images plus cover. Calibre may include all
  manifest images after its own trimming pass.
- Scene-break spacing from CSS margins is not reproduced; explicit markers are.
- `metadata.opf` does not reproduce calibre's timestamp, chapter-tour metadata
  or contributor string.
- Language codes are kept as found in the OPF (`en`), not converted to
  calibre's three-letter form (`eng`).
- `--markdown-compat=calibre` is normalized, not byte-identical. All six
  quick-start books pass visible-text and image-hash parity; differences are
  trailing spaces, blank-line runs, inline emphasis spacing and TOC marker
  spacing.

## CLI behavior

- Extension inference matches calibre: `.txt`, `.txtz`, `.md`/`.markdown`.
- The `.EXT` shorthand (`book.epub` + `.txtz`) is supported.
- `.md` implies Markdown and image extraction unless explicitly overridden.
- `.txtz` defaults to plain text.
- Output directories are created as needed.
- Exit code 0 on success, 1 on error.
