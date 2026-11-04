# Conformance corpus

Small redistributable EPUBs and recorded calibre outputs used by the M2
conformance harness. Large or copyrighted books are not committed.

## Layout

```text
tests/corpus/
  quick_start/          calibre's six quick-start EPUBs
  synthetic/            hand-made cases for specific features
  golden/               exact ce-convert Markdown/TXT output + provenance
  expected/<case>/      recorded calibre output
    index.txt           raw calibre text
    images.sha256       sorted SHA-256 of every extracted image
    metadata.c14n.xml   canonicalized metadata.opf
    case.txt            calibre version, input path, command args
```

Record or refresh a case:

```bash
tools/record.sh tests/corpus/quick_start/eng.epub
```

Compare:

```bash
tools/conformance.sh --recorded tests/corpus/quick_start/eng.epub
tools/conformance.sh --strict tests/corpus/quick_start/eng.epub
tools/conformance.sh --keep tests/corpus/quick_start/eng.epub
```

`--recorded` compares against `expected/` and does not require calibre. The
default mode runs calibre live as the oracle.

## quick_start

Source: the calibre 9.14 installation at `/usr/share/calibre/quick_start/`.
The text is licensed CC BY-SA 4.0 by John Schember; see the copyright page in
each EPUB. These files are test inputs only.

## synthetic

Current cases: `semantics`, `encoding`, `malformed`, `styles`, `paths`,
`layout` and `formatting`. They cover footnotes, definition lists, complex
tables, figures, ruby, MathML, SVG, CSS cascade/conditional rules, legacy
encodings, malformed XHTML, path escapes, fixed-layout reconstruction and
reflowable block hygiene.

Still useful future cases:

- EPUB2 NCX novel and EPUB3 nav book
- KEPUB with Kobo spans
- UTF-16 and UTF-8 without BOM
- missing CSS/image and broken links
- Adobe DRM, non-font encryption and truncated ZIP

## Policy

Calibre is the oracle for visible text and structure, not for whitespace
quirks. By default the harness compares normalized text. `--strict` includes
trailing spaces and blank-line runs. See `docs/markdown-quality.md`.
