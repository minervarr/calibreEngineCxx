# Third-party dependencies

All dependencies are git submodules pinned to a release tag. They are built
from source; the CLI has no runtime system-library dependency beyond the C and
C++ standard libraries.

| Path | Version | License | Why |
| --- | --- | --- | --- |
| `miniz` | 3.1.2 | MIT | ZIP reading/writing |
| `zlib-ng` | 2.3.3 | zlib | Raw DEFLATE compression/inflate and hardware CRC-32 |
| `pugixml` | 1.16 | MIT | OPF/NCX/XML parsing |
| `lexbor` | 3.0.1 | Apache-2.0 | HTML5 parsing, CSS parsing, selector matching |
| `catch2` | 3.16.1 | BSL-1.0 | Unit tests only |

## Updating

```bash
git -C third_party/<name> fetch --tags
git -C third_party/<name> checkout <tag>
git add third_party/<name>
```

Update this table and `NOTICE` in the same commit.
