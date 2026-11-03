# Compatibility

This is the current M1 option matrix. “Accepted” means the option parses and
has the documented effect. “Ignored” means it parses but does not change output
yet; the CLI warns where it matters.

## Implemented

| Option | Status | Notes |
| --- | --- | --- |
| `--txt-output-formatting=plain` | implemented | default for `.txt`/`.txtz` |
| `--txt-output-formatting=markdown` | implemented | |
| `--txt-output-formatting=textile` | rejected | not implemented |
| `--keep-image-references` | implemented | writes `images/NNNNNN.ext` links |
| `--keep-links` | implemented | external links only |
| `--use-alt-text-for-images` | implemented | when image refs are off |
| `--newline=system\|unix\|windows\|old_mac` | implemented | text outputs |
| `--txt-output-encoding` | UTF-8 only | other encodings rejected |
| `--markdown-compat=gfm\|calibre` | implemented | calibre mode is best-effort |
| `--markdown-front-matter` | implemented | YAML front matter |
| `--image-dir` | implemented | image link prefix |
| `--base-font-size` | implemented | used by CSS length resolution |
| `--title`, `--authors`, `--language`, `--publisher`, `--pubdate`, `--series`, `--series-index` | implemented | metadata overrides |
| `--verbose` / `-v` | implemented | repeatable |
| `--help`, `--version` | implemented | |

## Accepted but not implemented

| Option | Current behavior |
| --- | --- |
| `--input-profile`, `--output-profile` | warning; only `default` semantics |
| `--inline-toc` | implemented | nested list from NCX/nav |
| `--max-line-length`, `--force-max-line-length` | warning; no wrapping |
| `--debug-pipeline` | partial | writes `input/` manifest files and `output.<ext>` |
| `--deterministic` | implemented | fixed ZIP timestamps |

## Unsupported calibre options

Unknown options are rejected with an explicit error. This is intentional: a
silent fallback would produce convincingly wrong output.

Common calibre options that are not part of M1 include `--search-replace`,
`--extra-css`, `--filter-css`, `--change-justification`, `--smarten-punctuation`,
`--remove-paragraph-spacing`, `--insert-blank-line`, `--chapter`,
`--chapter-mark`, `--page-breaks-before`, `--toc-threshold`,
`--no-default-epub-cover`, and all PDF/AZW3/DOCX-specific options.

## Output differences from calibre

- GFM mode does not escape parentheses, braces or `+` in ordinary text.
- GFM mode writes `![](src)` for images without alt text; calibre writes
  `!(src)`.
- GFM mode uses `-` bullets and four-space nesting; calibre uses `+` and tabs.
- Inline file links are reduced to text; calibre also drops them in text mode.
- Image sets are the referenced images plus cover. Calibre may include all
  manifest images after its own trimming pass.
- Scene-break blank lines depend on CSS margin resolution and may differ.
- `metadata.opf` does not reproduce calibre's timestamp, chapter-tour metadata
  or contributor string.
- Language codes are kept as found in the OPF (`en`), not converted to
  calibre's three-letter form (`eng`).
- `--markdown-compat=calibre` is structural, not byte-identical.

## CLI behavior

- Extension inference matches calibre: `.txt`, `.txtz`, `.md`/`.markdown`.
- The `.EXT` shorthand (`book.epub` + `.txtz`) is supported.
- `.md` implies Markdown and image extraction unless explicitly overridden.
- `.txtz` defaults to plain text.
- Output directories are created as needed.
- Exit code 0 on success, 1 on error.
