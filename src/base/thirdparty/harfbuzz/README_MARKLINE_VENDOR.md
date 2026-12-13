# HarfBuzz 14.2.1

Markline vendors the upstream 14.2.1 release under `src/` as a required text-engine dependency.

- Source: https://github.com/harfbuzz/harfbuzz/releases/tag/14.2.1
- Archive SHA-256: `a54a5d8e9380a41fbb762ce367bcbf7704792dfca0d93f1bbca86c5a57902e0e`
- License: old MIT style; see `COPYING`

`Markline/Core` depends on `Markline/TextEngine`, which compiles `src/harfbuzz.cc`. Android always compiles the same vendored source and fails configuration if it is missing. No availability macro is required; runtime handling for invalid font data remains available.
