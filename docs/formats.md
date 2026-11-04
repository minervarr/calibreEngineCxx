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
- Linked CSS, `<style>` blocks, inline styles, common selectors, media
  queries, local `@import`, `@supports`, CSS custom properties and `var()`
- Fixed-layout EPUBs (`rendition:layout=pre-paginated`): positioned text is
  reconstructed into paragraphs, headings, lists, tables and columns; page
  images are kept in source order
- JPEG, PNG, GIF, SVG, WebP, AVIF and JXL manifest images; compressed ZIP
  payloads are copied into TXTZ without decoding or recompression (a source
  entry stored without DEFLATE stays stored, so TXTZ size tracks the input)
- UTF-8 and UTF-16 text with BOM
- EPUB font obfuscation is ignored (fonts are not needed for text output)

Rejected:

- Adobe rights (`META-INF/rights.xml`)
- Non-font encryption (`META-INF/encryption.xml`)
- Missing container/OPF, empty manifest, missing spine

Known limitations:

- Encrypted/DRM content is never decrypted.
- CSS support is intentionally a subset; unsupported properties are ignored.
  `docs/compatibility.md` lists the supported cascade and property set.
- `calc()` is not evaluated. `@supports` evaluates only its boolean structure;
  every feature query is treated as supported.
- Percentage margins are treated as zero.
- Only the first rootfile is read.
- Text encoding detection handles BOMs, XML declarations, HTML meta charset
  and CSS `@charset`; `--input-encoding` overrides detection. Unknown encodings
  are rejected.
- MathML is preserved as raw HTML and inline SVG with visible text is preserved
  as raw HTML; image-only SVG wrappers are skipped. Neither is laid out.
- Fixed-layout reconstruction is geometry-based. Pages that mix a single-column
  prose block with a multi-column block may linearize imperfectly. Complex
  infographics are readable text blocks, not reconstructed graphics; the page
  image is the visual authority. There is no OCR.
- Same- and cross-document footnotes are indexed and emitted as GFM notes.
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

See `ROADMAP.md`. M2 and the format-fidelity pass polish EPUB → Markdown. The
next input formats are HTML/TXT/FB2/DOCX, then EPUB output, then AZW3/MOBI.
PDF input will use poppler's `pdftohtml`/`pdftotext` instead of porting a PDF
renderer. PDF output is deliberately out of scope.
