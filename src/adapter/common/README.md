# Shared adapters

Flutter and HarmonyOS reuse the existing C++ parser, layout, render plan, streaming,
playback and interaction code. This directory contains their shared native support;
it has no UIKit, JNI, Dart VM or ArkUI dependency.

## Current implementation

`PortableFontCollection` accepts immutable font assets or native table-backed
HarfBuzz faces. Registration order defines fallback priority; family/style pairs
are unique. The collection owns its data, uses a distinct identity per immutable
snapshot and creates the existing `FontFallbackRuntime` / `ParagraphLayoutRuntime`.
It never silently substitutes approximate glyph advances for missing font data.
Old layouts retain their font snapshot when a host replaces its collection.

`CMakeLists.txt` builds the shared core from the production source manifest, with
HarfBuzz, FriBidi and the same optional Tree-sitter language parsers as Android.
It produces the `markline_core` / `markline_portable` static support targets and
`markline_ffi`, a shared C-ABI library. `markline.h` exposes immutable engine setup,
background-safe document construction, serialized streaming, owned document
references, dimensions, UTF-8 text access, cached reading/image nodes, resource-size relayout, hosted-block metadata and immutable
glyph paint resources. `PortablePaintList` records the existing `RenderPlanPainter`;
it does not introduce another layout tree. Repeated glyphs share path/PNG
resources within a list, and published lists can outlive their source document. It is not a finished Flutter plugin
or a production-ready HarmonyOS SDK. The C API has independent real Markdown/stream/concurrency tests.

Host verification (CMake 3.10 or newer). Tests discover a local DejaVuSans/Arial
fallback face; use `-DMARKLINE_TEST_FALLBACK_FONT=/path/to/font.ttf` if necessary.
The fallback must cover the U+25CF list marker and is not packaged/distributed:


```sh
mkdir -p /tmp/markline-portable-build
cd /tmp/markline-portable-build
cmake /path/to/Markline/src/adapter/common \
  -DMARKLINE_BUILD_PORTABLE_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build . -- -j4
ctest --output-on-failure
```

## Integration and parity gates

Flutter follows the existing Onetex integration approach: C ABI / Dart FFI,
`CustomPainter` with Flutter `Canvas`, and native Flutter widgets overlaid using
`Stack`. The implementation is new; Onetex is not a dependency. Background native
layout must not synchronously call Dart UI text measurement. Painting and
selection must consume the same published geometry.

HarmonyOS uses an ArkTS-facing N-API bridge and native drawing/font integration.
Both bindings must retain published documents and release native handles explicitly.

The following work remains before either adapter can claim parity:

- Target-runtime verification of the implemented native ABI, ownership and worker builds.
- Target-runtime verification of paths/bitmap-color emoji, decorations and clipping;
  configurable themes and SVG/COLR color-glyph support.
- Target-runtime image/retry/intrinsic-size verification and custom containers/widgets.
- Target-runtime verification of tables/code blocks, fixed gutters and syntax highlighting.
- Streaming boundaries, time-based playback, pause/resume and QA follow scrolling.
- General activation/custom events, cross-element selection/copy, search navigation and summaries.
  Link callbacks plus native heading/search query data are implemented; HarmonyOS runtime checks remain.
- Accessibility semantics and the existing long-document/streaming corpus.
- Build/install examples and end-to-end checks on both target runtimes.

Passing the host font/C-ABI tests proves the native font/layout/stream foundation. It does
not prove Flutter or HarmonyOS UI integration, rendering parity or performance.

## Verified boundaries

Four native host suites pass: font/layout ownership, C ABI/stream concurrency,
C-header compatibility and actual bitmap-color emoji (including ZWJ/flags).
The emoji suite uses a locally installed, read-only mapped font; no system font
is copied into this repository. SVG/COLR glyphs, styled/clipped legacy text and
native view attachments currently fail explicitly when unsupported.

The HarmonyOS bridge also has host tests of its shared Native API subset using
Node. Those tests cover asynchronous build/update ownership and paint snapshots,
but do not prove HarmonyOS ABI compatibility or ArkUI rendering. Flutter 3.50.3 analysis and 27 native-library/widget tests now pass, including
actual bitmap-color emoji. The C ABI declares 45 entry points; target binaries must be rebuilt alongside
the adapter when its ABI changes. The iOS simulator UI regression verifies visible
streaming, final-image equality and horizontal code scrolling. The Flutter Android arm64 example also passes a real API 33 emulator screenshot regression for final streaming pixels and horizontal code motion. These checks do not establish full feature parity or ArkUI runtime behavior.

The shared target also cross-compiles successfully for Android arm64-v8a using
NDK 21.3. The adapter selects that NDK's LLVM archiver because its legacy GNU
archiver crashes on this macOS host. This verifies compilation/linking, not
Flutter-on-Android runtime behavior.

Images are host attachments, not glyph paint resources. Query their rectangles
with `markline_document_image_count` / `markline_document_image` and mount them
in the reported document or hosted-block coordinates. Decoded size reports use
the existing native resource registry; a worker rebuild preserves source and the
streaming display boundary. A document retains its build parameters and font
collection, so relayout remains valid after its original engine is released.
Native tests cover immutable old geometry, declared HTML sizes, table placement,
linked-image source URLs, late cache updates and subsequent stream appends. Image
queries reference canonical unmerged layout fragments so link semantics cannot
replace the resource URL or hide a linked image.

C ABI version 2 adds URL spans to reading-node views. Exact link hit testing
returns the corresponding cached accessibility array index, or -1 for a miss;
it reuses the engine interaction index rather than merged reading rectangles.
Coordinates are document/content units, so hosted scroll adapters must account
for their content origin. All borrowed spans remain owned by the document.

Heading queries borrow a cached immutable heading vector owned by their document.
Literal search returns an owned `MarklineSearchResults`; release it after copying
its match text, UTF-8 source ranges and visual fragments. Search results outlive
their document. First preparation/search belongs on a worker. Query functions
reuse native Unicode matching, heading anchors and streaming visibility; they do
not parse Markdown again or maintain a second position map.

Heading/search wrappers pass the native, Flutter and NAPI host regressions. The
Flutter example query is system-UI verified on the iPhone simulator and directly
tap/screenshot verified on the Android API 33 emulator. HarmonyOS SDK/runtime
validation is still outstanding; neither host results nor Flutter target checks
prove ArkTS/HAR compatibility.

Search overlays live in the host adapters and consume the existing match
fragments. No shared-core layout, parser, query algorithm or C ABI was changed
for highlighting. Flutter pixel regressions cover hosted scrolling, active-match
color, link hit testing through the overlay and image-induced geometry changes.
HarmonyOS overlay source remains subject to its SDK/runtime gate.

OpenHarmony API 20 native arm64 cross-compilation now passes, as does an SDK
semantic check of all six adapter `.ets` sources (one SDK NAPI warning). The
HarmonyOS tooling README documents the reproducible commands and their limits.
ELF verification caught and now guards against a build-directory dependency in
DT_NEEDED. HAR packaging, ArkTS-specific lint and target execution remain open.

Flutter active-match reveal now uses the host scroll chain (opt-in) and is
covered by two-axis/gutter tests plus iPhone simulator physical-touch verification.
The iOS virtual-link hit-test flag after reverse reveal, HarmonyOS reveal runtime verification
and Android navigation interaction remain open. These are not substitutes for
the remaining selection, custom-container, playback and packaging parity gates.

HarmonyOS source now wires active-match reveal to its horizontal controller and
a business-owned vertical-scroll callback. The SDK semantic check covers six
adapter files and one sample component. Pure viewport geometry is also checked
against real native table matches. Actual ArkUI scroll behavior remains open.

## Native glyph playback bridge (ABI 3)

`markline_document_prepare_playback` builds the existing immutable PlaybackPlan
index on a worker. Later `markline_document_advance_playback` queries spend a
rate-times-elapsed budget, respecting native code/table viewports and optional
horizontal scroll overrides. `markline_document_playback_frame` creates an
owned frame; release it after copying its borrowed `MarklinePlaybackFrameView`.
The frame remains valid after the source document is released. Its source resume
boundary is UTF-8, not a host string index. Row chrome and glyph clips are kept
separate, exactly as in the iOS/Android core API. Source-extends checks also use
the existing core implementation.

ABI 3 requires rebuilding the native library with both adapters. The C, Dart and
NAPI bridges pass functional checks for refresh-independent budgets, wide code
rows, horizontal overrides, source resume, detached data and disposal during
worker preparation. These APIs do not own a clock, schedule redraws, consume new
stream input or implement UI reveal. Flutter now wires these values into its view and has native-backed widget and
simulator checks. HarmonyOS view wiring and full stream/build-demand parity
remain unverified.

A portable regression exposed a pre-existing prose issue: a combining accent in
a different fallback run could be revealed after its base letter. PlaybackPlan
now applies its existing grapheme join to prose rows too, retaining structural
boundaries. The UTF-8/source-prefix test fails before this fix and passes after
it. Parsing, shaping, layout and painting coordinates are unchanged.

## Native paint layers (ABI 4)

Paint-list preparation takes an explicit layer: complete=0, background=1,
foreground=2. Only hosted blocks accept split layers; the main plan requires the
complete layer. This reuses BlockContainerPlanner::playbackLayer, so adapters do
not classify chrome by paint color/type or duplicate the renderer. The changed
C signature requires ABI 4 in every rebuilt consumer; the export count stays 41.

Flutter prepares split resources only when playback is enabled. Its final
combined picture is compared byte-for-byte with normal complete-layer rendering.
Code-row regression checks a filled background with no unrevealed distant glyphs.
Core and NAPI tests also pass with complete-layer preparation. HarmonyOS now
prepares the same split layers for its frame-driven Canvas and image masks.
Its strict SDK builds and native/state tests pass; actual ArkUI output still
requires target verification. All consumers must be rebuilt for ABI 5.

## Native selection queries (ABI 5)

`markline_document_select` returns an owned `MarklineSelection`. Mode is an enum:
grapheme, word or all; the clamp flag applies to established drags. Resolution
uses existing published SelectionResolver geometry, never a new parser or host
font measurer. It does not modify the document gesture controller. First queries
belong on a worker. `markline_selection_view` exposes copy text, UTF-8 ranges,
caret positions and fragment count; `markline_selection_fragment` reuses text
fragment coordinates. Copy borrowed spans before `markline_selection_release`.
Selections outlive their source document. Native, Dart and NAPI regressions
cover detached lifetime and text spanning prose, tables and code.

A native-backed Dart regression found that fallback/style geometry units could
split a combining accent from its base during grapheme selection. SelectionTextIndex
now caches logical grapheme boundaries alongside existing word boundaries, and
range expansion uses them across font runs. Structural boundaries remain intact.
The test fails before the fix and passes afterward; parser/entity/selection
regressions also pass. Painting/shaping/layout are unchanged.

ABI 5 adds four exports (45 total); rebuild all consumers together. Flutter now wires the view-level handles, copy/select-all menu and parent edge
scrolling, with native-backed widget regressions and iPhone simulator checks.
The Android API 33 emulator also passes a full UI regression with selection
following stream, links, search, horizontal scroll and pause/resume playback.
HarmonyOS now wires view-level selection and passes SDK compilation plus native
state/geometry regressions. Parent edge scrolling is now wired through a small existing-scroller host
contract, with timing/coordinate regressions. Actual ArkUI interaction, scrolling
and clipboard verification remain open.
