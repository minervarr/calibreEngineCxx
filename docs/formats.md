# Formats

## Input

### EPUB

Supported:

- EPUB 2.x and 3.x containers
- `META-INF/container.xml` with the first rootfile
- OPF2 and OPF3 metadata: title, creators (`file-as`, `role`), language,
  publisher, date, description, identifiers, subjects, series
  (`calibre:series`, `belongs-to-collection`), cover
- Manifest, spine order, `linear` flag, guide cover references
- XHTML content, including invalid XHTML recovered by an HTML5 parser
- Linked CSS, `<style>` blocks, inline styles, common selectors and media
  queries
- JPEG, PNG, GIF, SVG, WebP, AVIF and JXL manifest images; images are copied,
  not decoded
- UTF-8 and UTF-16 text with BOM
- EPUB font obfuscation is ignored (fonts are not needed for text output)

Rejected:

- Adobe rights (`META-INF/rights.xml`)
- Non-font encryption (`META-INF/encryption.xml`)
- Missing container/OPF, empty manifest, missing spine

Known limitations:

- Encrypted/DRM content is never decrypted.
- CSS support is intentionally a subset; unsupported properties are ignored.
- `@supports`, CSS custom properties and `calc()` are not evaluated.
- Percentage margins are treated as zero.
- Only the first rootfile is read.
- No EPUB 3 navigation document parsing yet (inline TOC is M2).
- No font embedding or subsetting.
- No remote resources.

### KEPUB

KEPUB files are EPUB containers with Kobo spans. The EPUB reader accepts
`.kepub` and treats the spans as ordinary inline HTML.

## Output

### `.txt`

Plain text or Markdown text, UTF-8, configurable newline style. Image
references can be kept in Markdown, but images are not written. Use `.txtz` or
`.md` when images are needed.

### `.txtz`

ZIP archive:

```text
index.txt       Markdown or plain text
images/         referenced images plus cover
metadata.opf    OPF1-style metadata, text-formatting, cover path
```

The TXTZ text file is always named `index.txt`, matching calibre. Image names
are deterministic (`000000.jpg`, …) and ordered by manifest href.

### `.md` / `.markdown`

```text
book.md
book_images/
  000000.jpg
  ...
```

Image links point at the sibling directory. The default directory name is
`<stem>_images`; `--image-dir` overrides it.

## Future formats

See `ROADMAP.md`. The next input formats are HTML/TXT/FB2/DOCX, then EPUB
output, then AZW3/MOBI. PDF input will use poppler's `pdftohtml`/`pdftotext`
instead of porting a PDF renderer. PDF output is deliberately out of scope.
