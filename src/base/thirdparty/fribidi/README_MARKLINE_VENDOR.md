# FriBidi 1.0.16

Markline vendors the upstream 1.0.16 release under `lib/` as a required text-engine dependency.

- Source: https://github.com/fribidi/fribidi/releases/tag/v1.0.16
- Archive SHA-256: `1b1cde5b235d40479e91be2f0e88a309e3214c8ab470ec8a2744d82a5a9ea05c`
- License: LGPL-2.1-or-later; see `COPYING`

`Markline/Core` depends on `Markline/TextEngine`; Android always links the FriBidi shared library. The bundled `common.h` directly includes the portable `config.h` in this directory, and the redundant conditional config include in `fribidi-arabic.c` is removed. These local build adaptations avoid exposing `HAVE_CONFIG_H` to HarfBuzz or other sources. Binary distributors must document the chosen LGPL linking/relinking compliance path before release.
