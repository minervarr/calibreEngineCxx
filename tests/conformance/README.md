# Conformance notes

The committed corpus and harness are described in `tests/corpus/README.md`.
Start there.

Quick commands:

```bash
tools/record.sh tests/corpus/quick_start/eng.epub
tools/conformance.sh tests/corpus/quick_start/eng.epub
tools/conformance.sh --strict --metadata --keep tests/corpus/quick_start/eng.epub
```

Calibre is a development oracle, not a build or runtime dependency. Large or
copyrighted books can be used locally but must not be committed.

Expected differences until M2 is complete are listed in
`docs/testing.md` and `docs/compatibility.md`.
