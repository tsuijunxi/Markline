# FriBidi 1.0.16

Markline vendors the upstream 1.0.16 release under `lib/` for the opt-in mature text backend.

- Source: https://github.com/fribidi/fribidi/releases/tag/v1.0.16
- Archive SHA-256: `1b1cde5b235d40479e91be2f0e88a309e3214c8ab470ec8a2744d82a5a9ea05c`
- License: LGPL-2.1-or-later; see `COPYING`

`Markline/Core` excludes this tree. `Markline/TextEngine` and the Android mature backend compile the prepared C sources with `HAVE_CONFIG_H` and define `MARKLINE_HAS_FRIBIDI`. The fallback resolver remains available when the opt-in package is absent. Binary distributors must document the chosen LGPL linking/relinking compliance path before release.
