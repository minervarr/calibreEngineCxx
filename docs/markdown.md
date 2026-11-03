# Markdown renderer

## Modes

- `--markdown-compat=gfm` (default): cleaner CommonMark/GFM output.
- `--markdown-compat=calibre`: uses calibre's escape set and list marker style
  where practical. It is best-effort, not yet byte-identical.

## Blocks

- `h1`–`h6` → ATX headings (`#`, `##`, …). Headings suppress emphasis markers.
- `p`, `div`, `section`, `article`, `aside`, `header`, `footer`, `nav`, `main`,
  `address`, `center`, `form`, `fieldset`, `legend`, `figure`, `figcaption`,
  `dl`, `dt`, `dd` → blank-line-separated blocks.
- `blockquote` → every line prefixed with `> ` (nested quotes become `> >`).
- `ul`/`ol` → `-` or `N.` items; four spaces per nesting level in GFM, tabs in
  calibre-compat mode.
- `pre` → fenced code block with `language-…` class detection in GFM mode;
  four-space indentation in calibre-compat mode.
- `hr` → `* * *`.
- `table` → GFM pipe table when the table is simple (no `rowspan`/`colspan`).
  Complex tables fall back to flattened cell text.
- CSS margins larger than one line produce scene-break blank lines, capped at
  four extra blank lines.

## Inline

- Text style changes produce `**bold**` and `*italic*` markers. The renderer
  tracks open markers so nested style changes do not double them.
- `br` → two spaces plus newline (a Markdown hard break).
- `code`, `kbd`, `samp`, `tt` → inline backticks with a fence long enough for
  the content.
- `a` → `[text](url)` for external links only. Relative and same-document
  links are reduced to their text because the output is standalone and does
  not preserve source anchors. `--keep-links` is required.
- `img` → `![alt](images/NNNNNN.ext "title")` when image references are
  enabled. Otherwise alt text is used only with `--use-alt-text-for-images`.
- `del`/`s`/`strike` → `~~text~~` in GFM mode.
- `q` → double quotes around the content.
- `script`, `style`, `head`, `title`, `meta`, `link`, `base`, `template`,
  `noscript`, `svg` → skipped.

## Escaping

GFM mode escapes only characters that can change structure:

- `\`, `` ` ``, `*`, `_`, `[`, `]`, `<`, `>`
- `#`, `+`, `-` at the beginning of a line
- `!` before `[`
- `|` inside table cells

Parentheses are **not** escaped, unlike calibre. Calibre-compat mode uses
calibre's broader set: `\ ` `` ` `` `* _ { } [ ] ( ) # + !`.

## Whitespace

- Source whitespace is collapsed to single spaces, except in `pre`.
- Leading spaces after block starts and list markers are removed.
- Blank lines are normalized; more than six consecutive newlines are capped.
- Hard-break trailing spaces are preserved.
- The output ends with exactly one blank line.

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
