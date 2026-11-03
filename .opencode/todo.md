# Mission TODO

## M1: EPUB → Markdown/TXT/TXTZ | status: completed

### T1.1: Foundation | status: completed

- [x] S1.1.1 Initialize git, pin miniz/pugixml/lexbor/Catch2 submodules
- [x] S1.1.2 CMake + Ninja presets, release and ASan/UBSan dev builds
- [x] S1.1.3 Option registry, logging, CLI skeleton
- [x] S1.1.4 AGENTS.md, README.md, ROADMAP.md, docs skeleton

### T1.2: EPUB reader | status: completed

- [x] S1.2.1 ZIP reader/writer and container.xml
- [x] S1.2.2 OPF2/OPF3 metadata, manifest, spine, guide, cover
- [x] S1.2.3 Manifest loading, path resolution, UTF-8/UTF-16 decoding
- [x] S1.2.4 DRM detection and clear errors
- [x] S1.2.5 Minimal EPUB unit fixture
- [x] S1.2.6 NCX and EPUB3 nav TOC parsing

### T1.3: CSS and renderers | status: completed

- [x] S1.3.1 lexbor HTML parsing and DOM wrapper
- [x] S1.3.2 CSS parsing, selector matching, cascade subset
- [x] S1.3.3 Markdown renderer: headings, emphasis, lists, quotes, code,
      links, images, tables, rules, scene-break margins
- [x] S1.3.4 Plain text renderer
- [x] S1.3.5 Inline TOC from NCX/nav
- [x] S1.3.6 CSS unit test; Markdown rendering test

### T1.4: Writers and CLI | status: completed

- [x] S1.4.1 TXT writer with newline/encoding handling
- [x] S1.4.2 TXTZ writer with index.txt, images/, metadata.opf
- [x] S1.4.3 Markdown bundle writer with sidecar images
- [x] S1.4.4 Calibre-style extension inference and .EXT shorthand
- [x] S1.4.5 Deterministic ZIP timestamps
- [x] S1.4.6 Front matter, metadata overrides, image-dir
- [x] S1.4.7 Debug pipeline input/output dump

### T1.5: Verification and polish | status: completed

- [x] S1.5.1 Release build and ctest: 9/9 pass
- [x] S1.5.2 ASan/UBSan build and conversion pass; leak check clean
- [x] S1.5.3 MEE benchmark: ~0.2 s, 114 images
- [x] S1.5.4 docs/architecture, formats, markdown, compatibility, testing
- [x] S1.5.5 Conformance harness + manual quick-start/MEE comparison
- [x] S1.5.6 LICENSE, NOTICE, pinned dependency documentation

## M2: Markdown quality and conformance | status: pending

### T2.1: Recorded calibre corpus | status: pending

- [ ] S2.1.1 Commit small redistributable conformance EPUBs
- [ ] S2.1.2 Record normalized calibre outputs and image hashes

### T2.2: Byte-level calibre-compatible mode | status: pending

- [ ] S2.2.1 Match quick-start index.txt whitespace and list spacing
- [ ] S2.2.2 Document every remaining deviation

### T2.3: Remaining TXT options | status: pending

- [ ] S2.3.1 `--max-line-length` / `--force-max-line-length`
- [ ] S2.3.2 Evaluate Textile output
