# Vendored dependency versions

These are the versions of the source snapshots bundled with Markline, rather
than claims that every dependency is at its latest upstream release. Component
`VERSION.txt` files carry the upstream release; local adaptations are described in
`README_MARKLINE_VENDOR.md`. Original copyright and license notices are retained.

| Component | Version | Directory | Upstream ref |
| --- | --- | --- | --- |
| MD4C | 0.6.0 | [mdc4](mdc4) | [v0.6.0](https://github.com/mity/md4c/tree/v0.6.0) |
| libunibreak | 7.0 | [libunibreak](libunibreak) | [libunibreak_7_0](https://github.com/adah1972/libunibreak/tree/libunibreak_7_0) |
| utf8proc | 2.11.3 | [utf8proc](utf8proc) | [v2.11.3](https://github.com/JuliaStrings/utf8proc/tree/v2.11.3) |
| HarfBuzz | 14.2.1 | [harfbuzz](harfbuzz) | [14.2.1](https://github.com/harfbuzz/harfbuzz/tree/14.2.1) |
| FriBidi | 1.0.16 | [fribidi](fribidi) | [v1.0.16](https://github.com/fribidi/fribidi/tree/v1.0.16) |
| Tree-sitter runtime | 0.26.13 | [treesitter/runtime](treesitter/runtime) | [v0.26.13](https://github.com/tree-sitter/tree-sitter/tree/v0.26.13) |
| Tree-sitter JSON | 0.24.8 | [treesitter/json](treesitter/json) | [v0.24.8](https://github.com/tree-sitter/tree-sitter-json/tree/v0.24.8) |
| Tree-sitter JavaScript | 0.25.0 | [treesitter/javascript](treesitter/javascript) | [v0.25.0](https://github.com/tree-sitter/tree-sitter-javascript/tree/v0.25.0) |
| Tree-sitter TypeScript | 0.23.2 | [treesitter/typescript](treesitter/typescript) | [v0.23.2](https://github.com/tree-sitter/tree-sitter-typescript/tree/v0.23.2) |
| Tree-sitter Python | 0.25.0 | [treesitter/python](treesitter/python) | [v0.25.0](https://github.com/tree-sitter/tree-sitter-python/tree/v0.25.0) |
| Tree-sitter C | 0.24.2 | [treesitter/c](treesitter/c) | [v0.24.2](https://github.com/tree-sitter/tree-sitter-c/tree/v0.24.2) |
| Tree-sitter C++ | 0.23.4 | [treesitter/cpp](treesitter/cpp) | [v0.23.4](https://github.com/tree-sitter/tree-sitter-cpp/tree/v0.23.4) |
| ICU Unicode header subset | commit `552b01f61127d30d6589aa4bf99468224979b661` | [treesitter/runtime/src/unicode](treesitter/runtime/src/unicode) | [pinned commit](https://github.com/unicode-org/icu/tree/552b01f61127d30d6589aa4bf99468224979b661) |

The ICU subset is identified by its exact upstream commit (`ICU_SHA`); its
release version is not recorded in the imported subset, so no release number
is inferred. Tree-sitter grammar versions are independent of the runtime.
Generated Unicode data versions are separate from library release numbers.

[`utils/adapters`](../utils/adapters) contains Markline-owned C++ wrappers. Their
version follows Markline. SDWebImage is managed by CocoaPods and recorded in
`sample/ios/Podfile.lock`; its source is not bundled here. The sample Roboto
font is version 2.137; its locations, license and checksum are recorded in NOTICE.

When updating a component, update its VERSION.txt, provenance README, this inventory
and the repository NOTICE together. Review and reapply local patches, then run
the parser/source-mapping and relevant text/highlighting tests. MD4C's README
records the exact upstream archive and the patch against that archive.
