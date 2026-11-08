# HarfBuzz 14.2.1

Markline vendors the upstream 14.2.1 release under `src/` for the opt-in mature text backend.

- Source: https://github.com/harfbuzz/harfbuzz/releases/tag/14.2.1
- Archive SHA-256: `a54a5d8e9380a41fbb762ce367bcbf7704792dfca0d93f1bbca86c5a57902e0e`
- License: old MIT style; see `COPYING`

`Markline/Core` excludes this tree. `Markline/TextEngine` compiles `src/harfbuzz.cc` and defines `MARKLINE_HAS_HARFBUZZ`. Android CMake applies the same source detection. The fallback shaper remains available when the opt-in package is absent.
