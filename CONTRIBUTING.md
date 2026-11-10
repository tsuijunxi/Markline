# Contributing To Markline

Thanks for helping Markline move toward a mature cross-platform Markdown engine.

## Scope

Good first contributions usually improve documentation, release checks, parser fixtures, sample gallery coverage, or small platform adapter fixes. Larger text-layout changes should follow the boundaries in the [architecture overview](README.md#architecture) and include a focused regression test.

## Source Manifests

The files in `config/` are explicit source manifests shared by CocoaPods and
Android CMake. They separate production, platform, optional dependency, and test
support sources. Add new C++ source and header files to the relevant manifest;
placing a file in the source directory alone does not include it in a build.

## Platform Adapter Naming

Implementations of shared C++ platform interfaces use the interface name followed
by `_iOS` or `_Android`, for example `RenderTarget_iOS` and `RenderTarget_Android`.
Dedicated implementation files use the same name. Platform-internal helpers that
do not implement a shared C++ interface are not subject to this suffix rule.

## Local Checks

Validate the CocoaPods metadata and explicit source manifests before opening a
pull request:

```sh
ruby scripts/check_release.rb
ruby scripts/check_dependencies.rb
ruby scripts/tests/check_dependencies_test.rb
ruby scripts/test_core_boundaries.rb
ruby scripts/test_entity_source_mapping.rb
```

The parser check also starts eight workers together, compares 800 documents with
serial AST/source-identity baselines, and exercises a shared fallback shaping
cache. It does not validate native font providers or UI callbacks. With a
supported Clang ThreadSanitizer runtime, run the same checks with:

```sh
MARKLINE_THREAD_SANITIZER=1 ruby scripts/test_entity_source_mapping.rb
```

The iOS suite keeps parser/builder checks as internal regressions. Its six
`testPublicBuildAPI...` cases call `MarklineEngine.buildDocumentWithParam:` directly:
different inputs and layout options, identical inputs, mixed document lengths,
over-budget failure isolation, repeated batches with object-release checks, and
custom attachment callbacks without UI creation. Valid public dimensions/text
and core paint results are compared against serial builds. Object-release checks
do not establish a bound on process RSS or global font-cache memory.

`MarklinePublicAPIConcurrencyMatrixXCTest` adds 324 independently named XCTest
cases: 12 content categories x 3 font families x 3 widths x 3 font sizes. Each
case starts four workers together and compares direct `buildDocumentWithParam:` calls
against serial public-API baselines. Two workers contend on identical input;
the other two vary request content, style, alignment, and direction. These are
324 separately reported cases, not 324 iterations inside one test method.

`MarklinePublicAPIMarkdownCorpusXCTest` separately exercises 300 distinct Markdown
strings from `scripts/tests/public_api_markdown_corpus.inc`. These are authored
syntax/Unicode/boundary samples, not copies with numbered prefixes or different
layout parameters. A corpus-integrity test checks uniqueness and UTF-8 validity.
Each sample has its own XCTest selector and is built alongside three other
samples on four workers through the public API. Coverage includes partial input,
nested blocks, URL policies, image placeholders, and literal extension fallback.
Image tests do not mount native views or initiate downloads. Resource identity,
placeholder geometry and view-wrapper presence are compared; independently
allocated wrapper addresses are not expected to match.
Paint coordinates allow an absolute tolerance of 1e-7 points for floating-point
roundoff; glyph IDs, highlighting spans, colors and publication identities remain
strictly checked.

`MarklinePublicAPILongMarkdownXCTest` adds 24 long-document cases from
`scripts/tests/public_api_long_markdown_corpus.h`: 12 structural profiles at
minimum UTF-8 lengths of 6 KiB and 18 KiB. Complete sections are appended without
truncating UTF-8 or closing delimiters. Profiles include individual long Latin,
CJK, bidi and grapheme-heavy paragraphs, single large tables and code blocks,
nested lists and quotes, inline styles, mixed chapters and many short blocks.
Each case builds four different profiles concurrently through the public API
and checks serial baselines. A separate integrity test checks lengths,
uniqueness and UTF-8 validity. The 300 short boundary samples remain unchanged.

`MarklineArchitectureRegressionXCTest` covers initialization barriers (including
configuration replacement and exception recovery), embedded NUL input, immutable
prepared bidi analysis, text-slice semantics, concurrent cache budget pressure,
and build-stage failure reporting through the existing callback.

Text runtime caches enforce both entry limits and accounted payload-byte limits.
The byte counters estimate retained keys, text, glyphs, source maps and fallback
plans; they are not process RSS limits. Shared font backing is charged to the blob
cache rather than repeatedly to every shaped-text entry. Published documents and
in-flight readers can retain shared data independently of cache eviction.

Android's
`MarklineConcurrentBuildTest` requires a device or emulator and checks parallel
public builds, accessibility geometry, generation identities, and handle cleanup.

Keep portable text algorithms in `src/base/core/text` and platform capability
interfaces in `src/base/platform`. Portable code must not import adapter or native
SDK headers; layout and text code must not depend on Markdown parsing.

Use bare filenames for project headers, for example `#include "RenderTypes.h"`.
The production manifests supply header search directories to CocoaPods, CMake,
and the standalone C++ test scripts. Keep project header filenames unique within
each target, including case-insensitive comparisons, and add new source/header
files to the relevant manifest. Preserve standard SDK and vendor include paths
such as `<UIKit/UIKit.h>` and `"tree_sitter/api.h"`.

For iOS changes, run the example test suite:

```sh
scripts/ci_ios.sh
```

For Android changes, run the package checks with JDK 11. Start an emulator or
connect a device before running the instrumentation script:

```sh
scripts/ci_android.sh
scripts/ci_android_instrumentation.sh
```

The instrumentation script runs the library suite and then the sample app's
real Glide adapter test. They use distinct test application IDs; keep filters
scoped to the intended test task when running a single class.

`MarklineSearchXCTest` and `MarklineSearchTest` cover decoded-text queries,
Unicode normalization/case folding, source geometry, worker-result adoption,
selection isolation, stale documents, and highlight pixels. Inspect a visible
long-code preview as well: colored rectangles alone do not prove that the text
underneath was painted with the measured font.

`MarklineSummaryXCTest` and `MarklineSummaryTest` cover visual bands, blank code
rows, indivisible attachments, publication/width changes, display height, actual
native-content clipping, preview touch interception and accessibility actions.
Test both ordinary short documents and long documents collapsed from the bottom.

`MarklinePlaybackXCTest` and `MarklinePlaybackTest` exercise the optional
presentation clock independently from parsing: Unicode boundaries, code/table
rows, latest-pending ownership, stale/replace results, pause and bounded catch-up,
display-height notifications, final completion, and detach/release. Compare
intermediate pixels and completed output against ordinary rendering. Timing tests
use injected elapsed time except for a bounded attached-view timer check.

## Fixtures

Use synthetic Markdown, stable example domains, and small inputs. Do not add private URLs, local machine paths, credentials, or personal documents to tests, samples, docs, or diagnostics artifacts.

## Pull Request Notes

Include:

- What changed and why.
- Which public API, parser, layout, render, resource, diagnostics, or packaging surface is affected.
- Which conformance or platform checks passed.
- Any accepted risk or known limitation.
