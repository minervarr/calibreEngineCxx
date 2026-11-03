# Conformance corpus

Large or copyrighted books are not committed. Record cases locally with
`tools/conformance.sh` and keep small redistributable EPUBs here when they are
needed for a bug.

Recommended cases:

- calibre quick-start EPUB (present in the calibre source tree)
- EPUB 2 reflowable novel
- EPUB 3 reflowable book with nav
- fixed-layout/page-image EPUB
- nested lists, tables and footnotes
- malformed XHTML that needs HTML5 recovery
- missing manifest item and empty spine
- Adobe DRM and non-font encrypted EPUB

Run a case manually:

```bash
tools/conformance.sh path/to/book.epub
```

Calibre differences are expected in GFM mode. The script uses
`--markdown-compat=calibre` and reports text and image-list differences.
