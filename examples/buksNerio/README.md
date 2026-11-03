# buksNerio — live test folder

Put EPUBs here, run a script, and watch the converter work.

## Requirements

Build once from the repository root:

```bash
cmake --preset release
cmake --build --preset release
```

The scripts build the release binary automatically if it is missing.

## Convert one book

```bash
cd examples/buksNerio
./run.sh
```

With no arguments it lists the EPUBs in this folder and lets you choose one.
You can also pass a path:

```bash
./run.sh "Learning_Teaching_Third_Edition_Level_2_Teacher_s_eBook.epub"
./run.sh /path/to/any/book.epub
```

Outputs:

```text
out/<name>.txtz        index.txt + images/ + metadata.opf
out/<name>.md          Markdown + <name>_images/
out/logs/<name>.log    watch-mode log
```

The script runs the converter with live progress (`-v`), prints the time,
shows the TXTZ contents and previews the first 100 lines of Markdown.

## Watch in realtime

```bash
./watch.sh
```

Every EPUB in this folder is converted once at startup. After that the folder
is polled every second; drop or copy a new EPUB in and it is converted
automatically. Logs are written to `out/logs/`.

The watcher uses polling rather than `inotify`, so it works everywhere. Stop
it with Ctrl-C.

## Notes

- EPUBs in this folder and everything under `out/` are gitignored. They are
  your local test data.
- The engine itself has no Python or calibre dependency.
- For a strict comparison against calibre, see `tools/conformance.sh` in the
  repository root.
- The Markdown is GFM-style by default. Use
  `--markdown-compat=calibre` for the best-effort calibre-compatible mode.
