# Fuzz targets

These targets are built only on request and with Clang:

```bash
cmake -S . -B build/fuzz -G Ninja \
  -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
  -DCE_BUILD_TESTS=OFF -DCE_BUILD_FUZZERS=ON
cmake --build build/fuzz
./build/fuzz/fuzz_html -max_total_time=60
./build/fuzz/fuzz_epub -max_total_time=60
./build/fuzz/fuzz_deflate -max_total_time=60
```

`tests/fuzz/seeds/html` contains a 600-deep document that exercises the
post-parse depth limit; pass it as a corpus directory when running `fuzz_html`
locally:
`./build/fuzz/fuzz_html tests/fuzz/seeds/html -max_total_time=60`.

`fuzz_html` feeds arbitrary bytes to the HTML parser and style resolver.
`fuzz_epub` writes each input to a temporary EPUB and exercises the container,
OPF and manifest readers. `fuzz_deflate` feeds arbitrary bytes to the raw
inflate and streaming-verify wrappers. No target may crash or hang; malformed
input must produce a caught `ce::Error`.
