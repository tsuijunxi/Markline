# MD4C 0.6.0 (Markline patches)

- Upstream: https://github.com/mity/md4c/tree/v0.6.0
- Version: `0.6.0`, tag `v0.6.0`
- Archive: https://github.com/mity/md4c/archive/refs/tags/v0.6.0.tar.gz
- Archive SHA-256: `4d151298125a81da3b2efa2e0eed8bdb7a9318569804e4fa4d7a2375ab83ef70`
- License: MIT; upstream license retained as `LICENSE`.

The parser (`md4c.c`, `md4c.h`) and entity lookup (`entity.c`, `entity.h`) come
from this release. The HTML renderer and command-line tool are not bundled.

## Local changes

`markline.patch` is the complete diff against the release's `src/md4c.c` and
`src/md4c.h`, with paths relative to this directory. It preserves:

- Registered business-block callbacks that preserve opaque body bytes, with
  custom line markers reset before each line analysis.
- Source anchors on heading/code callbacks, including empty blocks, and the
  parser-confirmed opening fence position independent of leading blank code lines.
  Nonempty body ranges used by selection and copy remain unchanged.
- Original-input ranges on link, image and inline-code callbacks. Link and image
  callback details use their distinct upstream layouts, including is_autolink.
- Original input addresses for NUL replacement callbacks, without duplicating
  the NUL in the following text callback.
- Matched `\(...\)` / `\[...\]` delimiters and closed display-math blocks.
  Math parsing is opt-in through MarklineParam.enableMath. Math bodies retain
  raw text and line endings. Unmatched delimiters fall back
  to normal Markdown; code/HTML and enclosing container boundaries are respected.

Upstream 0.6.0 features such as footnotes, admonitions and highlight spans remain
subject to Markline's extension registry and AST support. They are not enabled
merely by upgrading the parser. Math rendering still uses Markline's text fallback.

Strikethrough delimiter flanking is corrected for adjacent word/CJK text and
inner whitespace; literal escapes, code spans and paragraph boundaries remain
unchanged. Covered by `scripts/tests/md4c_strikethrough_test.c`.

## Pristine upstream file hashes (SHA-256)

- `md4c.c`: `b9102e0ddfdfd494fdda903f79c554ffaab7e87b4eeb85b4c113057dee3e0728`
- `md4c.h`: `d0c14762f1eac3cd9d1c08c3a287b61d93ee2382e5a22ee48f5a6f3ad2c2349d`
- `entity.c`: `7ea50d695d9210958e01b12b3e4d1db78d783d03d95b040fd7d2d9cfe1f1d39c`
- `entity.h`: `99a8952be6629e4114947cb61a901bf4f73b10d84d1ac5e17ad8299dfbad708e`

## Upgrade verification

Apply the patch to a clean release src/ directory, then compare md4c.c and md4c.h
with the bundled files. entity.c, entity.h and LICENSE must match the release.
Run `ruby scripts/test_entity_source_mapping.rb` from the repository root. For
this upgrade, the patched parser was also tested with the upstream CommonMark,
GFM extension and regression suites, plus ASan/UBSan random-input checks.
