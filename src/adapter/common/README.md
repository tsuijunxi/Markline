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

The remaining parity gates are explicit:

- HarmonyOS target execution: installation, actual ArkUI Canvas/images, gestures,
  playback cadence and selection still need a working target. HAR/HAP compilation
  and Node-hosted native tests do not satisfy this gate.
- Screen-reader behavior with VoiceOver/TalkBack/Harmony accessibility services.
  Flutter semantic actions run on Android/iOS simulators, including wrapped and
  hosted links; these checks do not replace actual screen-reader traversal.
- Arbitrary business-container layout callbacks. Containers currently declare one
  Markdown body with chrome insets/slots; constraint-aware leaf sizing is supported,
  but arbitrary body-region placement does not yet match native custom containers.
- SVG/COLR color-font glyphs. Monochrome outlines and bitmap-color emoji are covered.
- The full long-document/streaming corpus across both new target runtimes, plus
  latency and memory measurements. Target functional cases cover only their stated
  fixtures and are not performance or full-corpus evidence.

Passing the host font/C-ABI tests proves the native font/layout/stream foundation. It does
not prove Flutter or HarmonyOS UI integration, rendering parity or performance.

## Verified boundaries

Five native host suites pass: font/layout ownership, C ABI/stream concurrency,
C-header compatibility, portable business containers and actual bitmap-color emoji
(including ZWJ/flags).
The emoji suite uses a locally installed, read-only mapped font; no system font
is copied into this repository. SVG/COLR glyphs, styled/clipped legacy text and
native view attachments currently fail explicitly when unsupported.

The HarmonyOS bridge also has host tests of its shared Native API subset using
Node. Those tests cover asynchronous build/update ownership and paint snapshots,
but do not prove HarmonyOS ABI compatibility or ArkUI rendering. Flutter 3.50.3 analysis and 54 native-library/widget tests now pass, including
actual bitmap-color emoji. The C ABI declares 72 entry points; target binaries must be rebuilt alongside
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
requires target verification. All consumers must be rebuilt for ABI 8.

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

### Summary query

`markline_document_copy_summary` exposes the same core visual-band summary used
by native adapters. `line_limit=0` is unlimited; the caller receives total line
count, truncation and precise clipping height. Query buffer size with NULL/zero;
`required` includes the UTF-8 NUL. An undersized buffer is left untouched. Both
calls read the immutable publication; hosts run this query on a worker and copy
the result before releasing the document. This is an additive ABI 5 export.

### Unified activation protocol (native foundation)

The additive ABI 5 activation functions preserve core event sequence/publication
identity, target/parent, source range, origin, path, URL/label and task mark.
`markline_document_activate` supports point hits and explicit accessibility
or programmatic target IDs. A miss returns OK/NULL. The owned event survives
source-document disposal. Complete against the currently displayed document
using Continue, PreventDefault or Handled; the returned decision proposes an
action but never opens a URL, edits source or changes task state itself. Old
publication events are rejected by the core generation check. Release events
explicitly after copying borrowed view data.

Native regressions cover link/image/task hits, explicit accessibility targets,
all dispositions, stale publication rejection, finite coordinate validation and
event lifetime. The task fixture registers a locally installed checkbox-capable
font (DejaVu Sans or Apple Symbols); Arial alone is insufficient. No system font
is bundled. Dart/ArkTS event bindings and target UI dispatch remain pending.

### Request-local layout configuration (native foundation)

Initialize `MarklineLayoutStyle` with `markline_layout_style_init`, then override
heading scales/before-after spacing, paragraph spacing, code font scale and
line-number/language/copy/wrapping options. `markline_document_build_styled` and
`markline_stream_create_styled` capture these inputs; NULL preserves defaults.
Existing build/create entry points remain source/ABI compatible. Configuration
never mutates process-wide defaults. Invalid metrics/flags are rejected before
building. Both ordinary and styled publications retain a full layout-style
snapshot for resource rebuilds; streamed publications retain their stream style.

Native regression evidence covers changed geometry and code chrome, independent
default builds, snapshot isolation after caller mutation, final stream/full
agreement, resource rebuild agreement and NaN rejection. Dart/ArkTS config
bindings, remaining table/quote/inset/decorative options and theme palettes
remain open parity work.

### Additional block metrics

Request-local layout style now also exposes table border width and cell insets,
quote rule width and content insets, code content insets, list left padding,
underline width/bottom-padding factor and strike-through width. Insets use
logical top/left/bottom/right units, are copied per request, and reject negative,
non-finite or oversized values. Flutter uses immutable `MarklineInsets` values;
HarmonyOS uses typed `LayoutInsets` with omitted sides retaining defaults.
Native-backed regressions include quote text position changes, table/code
fixtures and preservation through streams/resource rebuilds. Theme colors and
syntax palettes remain separate configuration work.

### Theme and syntax color overrides

Layout style accepts table background/header/border, quote rule/text, code
background/line-number, link, underline and strike-through colors. Ten code
syntax colors cover plain, keyword, string, comment, number, operator, type,
function, property and preprocessor tokens. Flutter uses optional `Color`
values; HarmonyOS uses optional unsigned 32-bit ARGB numbers. Omitted colors
retain the engine default; transparent zero is an explicit override, preserved
with presence bits in the C ABI. Colors are captured in the same request-local
style snapshot used by streams and resource rebuilds.

Regression evidence includes native paint commands, actual Flutter background
and glyph pixels, NAPI paint tags, transparent-background behavior and invalid
numeric color rejection. This does not prove all token languages or dark-mode
contrast on devices. Hosted widget controls (copy/retry/selection/summary), full
corpus rendering and target-runtime theme verification remain separate work.

### Business containers: shared C++ node foundation

`PortableCustomContainer` reuses the existing core custom-container region and
layout contracts. A business resolver owns the opaque HTML body and returns a
Markdown region identity/source, a build-thread layout callback and a deferred
chrome attachment. The engine does not extract `<markdown>` or mask business
HTML. Layout measures the real child Markdown at a chosen width, then places
that measured body inside the card. The node preserves concrete clone type and
region source identity across publications.

The native-backed regression covers a 100-unit gallery area, same-document
Markdown, a 44-unit action area, selection across outside/card/outside text,
region-local UTF-8 positions, search, link activation and publication lifetime.
The test chrome is deferred; this does not prove mounting any Flutter/ArkUI
widget. C ABI transport, worker-safe Dart/ArkTS business declarations, actual
chrome mounting/clipping and target-runtime mixed-card examples remain pending.
The generic portable painter still rejects unsupported native attachments rather
than silently losing the card chrome.

### Declarative container C ABI (initial transport)

`markline_document_build_containers` and `markline_stream_create_containers`
accept copied business definitions keyed by allowed lowercase tag and `id`.
Business supplies the Markdown source and region identity explicitly; the
engine never extracts `<markdown>` from opaque HTML. The current declarative
layout reserves top/left/bottom/right chrome and measures the real Markdown
child inside it. This initial transport does not replace the generic C++
business layout callback contract or close arbitrary-layout parity.

`markline_document_container_count/container` returns card bounds, relative body
bounds, tag/key, unique region identity and source range. Host widgets MUST leave
the body out of chrome painting, hit-testing and accessibility, while the
engine-owned child continues to supply text, links, selection and search. Known
portable chrome markers are omitted from engine paint lists for host mounting;
unrecognized native views still fail explicitly. Definitions survive caller
memory changes, stream publication and resource rebuild. Duplicate keys,
invalid insets and source budgets are validated. Native C-ABI regressions cover
mount geometry, body paint commands, cross-card copy, stream/full/rebuild parity
and declaration ownership. Dart/ArkTS transport, chrome widget mounting,
dynamic declaration updates and target mixed-card verification remain pending.

## Portable package license texts

`scripts/generate_portable_licenses.py` copies 17 original repository/component notice and
license texts into Flutter's package-level `LICENSE` and both
the HarmonyOS package-level and runtime resource files. Run it after changing
vendor sources or notices; `--check` rejects missing or stale generated files.
Flutter's actual APK/iOS notice bundles and HarmonyOS HAR/HAP resources are
inspected separately from engine tests. No render or layout API is involved.

### Scheduled streaming C API

Scheduling was introduced as additive ABI 5 functions; the current ABI 8 header declares
72 exported functions. Configure scheduling before the first input, submit source
with `markline_stream_submit`, then consult `markline_stream_next_build_decision`.
It returns Idle, Ready, Wait (with a delay) or DemandBlocked. Leave workers idle
when blocked; call `markline_stream_set_build_demand` when playback needs a refill.
Render the chosen revision on one worker with `markline_stream_render_revision`.
Only Published results own a document; other render statuses have none. Before
asynchronous delivery, `markline_stream_is_published_revision` rejects a result
invalidated by replacement, cancellation or a newer publication.

Input/control can run while a build is active; the adapter must serialize builds,
retain the stream throughout native calls and release every returned document.
Do not interleave scheduled rendering with the legacy direct append/replace/finish
build functions. Container declaration replacement is a serialized force-build
barrier. This transport does not implement viewport demand detection: each UI
adapter must supply demand from its own playback lifecycle.

### Paragraph alignment (ABI 6)

`markline_options_init` initializes `alignment` to `MARKLINE_ALIGN_NATURAL`.
Explicit Left/Right/Center/Justified values map to `md::Align`; unknown integers
reject the request. Natural uses the paragraph direction, not a forced container
edge. Parameters are retained by stream contexts and document resource/width
rebuilds, so no secondary layout or paint-time translation is introduced.

ABI 6 adds this field to `MarklineOptions`; all consumers must rebuild together.
The export count stays 66. Native header/default/invalid-value tests and both
frontend real-engine geometry tests cover the contract. Justified uses the core's
existing limited implementation, rather than promising full justification.

## Portable custom attachments (ABI 7)

Declare fixed-size leaves through `MarklineOptions.custom_views` and
`custom_view_count`. A definition matches an allowlisted HTML tag and `id`, e.g.
`<badge id="offer" title="Offer"/>`. Width, height above the baseline and depth
below it are logical layout units. The shared core uses its existing custom-view
SpecNode/render node; the portable painter skips this known host-owned marker.
Unknown platform-native attachments still fail explicitly.

`markline_document_custom_view_count` and `markline_document_custom_view` expose
publication-frozen geometry, baseline, source range, occurrence identifier,
hosted-block identifier and parser-sanitized attributes. The returned spans are
borrowed until document release; adapters detach them before asynchronous UI use.
Caller definitions are copied at build/stream submission. Width/resource rebuilds
and container declaration updates retain these definitions, and cannot mutate
metadata already published by an older document. Duplicate tag/id declarations
across container and leaf kinds are rejected.

Incomplete registered HTML tag prefixes are held by the shared stream
presentation rules until the tag closes, respecting quoted `>` characters.
Escaped tags, unregistered tags and comparisons remain literal text. This uses
parser extension tags rather than a second frontend parser. Playback treats a
leaf as an atomic attachment; hosts clip it to the native reveal geometry and
keep it noninteractive until playback completes.

ABI 7 extends `MarklineOptions` and adds two query functions (68 C exports).
Rebuild the engine and both adapters together; ABI 6 binaries are incompatible.
Five native suites, 52 Flutter native/widget tests and 15 Harmony host suites
pass. Android Release and iOS simulator attachment UI checks pass. Release
Harmony HAR/HAP and AArch64 package checks pass; these do not prove ArkUI runtime
behavior. Constraint-aware leaf measurement is available in ABI 8 as described below.

### Constraint-measurement foundation

The C++ portable definition can also carry `PortableCustomViewMeasure`. This
reuses `CustomContentMeasure` through the existing custom SpecNode/render node;
it receives sanitized attributes, actual local layout constraints and resolved
font family/size/style. Table intrinsic probes may have a non-positive maximum
(unconstrained); final cell layout supplies its assigned local width. This is not
an estimate based on the document's root width. No host UI is constructed during
measurement.

The native portable regression exercises width and font-size rebuilds, table
cell constraints and unchanged geometry in retained old publications. ABI 8 now
exposes this protocol to Dart and ArkTS through owned dispatch handlers below.

## Owned business measurement dispatch (ABI 8)

A `MarklineCustomViewDefinition.measure` handler takes precedence over fixed
sizes. Create it with `markline_custom_measure_handler_create`; the caller owns
one reference and releases it with `markline_custom_measure_handler_release`.
Copied native definitions retain it across stream creation, publications,
resource rebuilds and relayout. A final dispatch with a NULL request means all
native references are gone; only then may the host close its callback resource.

A non-NULL request contains sanitized attributes and the core's actual local
constraints/resolved font. Dispatch may occur on a build thread; the host can
route it to its owning runtime. It must call `markline_custom_measure_complete`
exactly once, including on exceptions or runtime shutdown. Request fields are
borrowed until completion. Do not retain them, synchronously reenter a build, or
wait for a build inside the callback. Invalid/nonfinite dimensions fail the build
without publishing provisional geometry. The native render node retains its
existing per-context measurement cache.

Dart uses `NativeCallable.listener`; ArkTS uses a Native API thread-safe function.
Only pure synchronous business sizing runs on the owning runtime, while the
native worker waits. Widgets/ArkUI components are still created after publication.
Callbacks are retained independently of the originating language build-options
object. Queue and active-runtime shutdown tests unblock the native worker, and
cancelling a stream during sizing invalidates its result safely.

Rebuild every consumer for ABI 8: the definition struct changed and three handler
functions and reading-node activation are available (72 C exports). Five native suites, 54 Flutter tests, all 15
Harmony host suites, and actual Android Release/iOS simulator attachment checks
pass. The iOS run executed two tests (attachments and original streaming/code
scrolling), with zero failures. Strict Harmony HAR/HAP builds and package checks
pass; actual ArkUI runtime validation remains outstanding.

## Reading-node activation and semantic roles

A multiline link's merged reading rectangle can contain whitespace. For example,
`WWWW [WWW x](https://example.test/wrapped) suffix` at width 110 has a semantic
bounds center outside the link's actual hit regions. Both adapters now resolve
reading-node identifiers through `markline_document_activate_reading_node` to the
existing native interaction target, rather than hit-testing that center. Touch
input continues to use actual document/content coordinates. Existing activation
origin, disposition, generation checks and ownership remain in use.

This additive ABI 8 function brings the current C export count to 72. No struct
layout changed for this fix; consumers of the new path still need the matching
native library. Native tests demonstrate the missed center and successful mapped
activation, including image/task targets. Flutter's 54-test suite covers actual
semantic actions, retained views and hosted scrolling. The dedicated target
integration test passes on Android API 33 and iOS simulators. Harmony host tests
and strict HAR/HAP builds pass; ArkUI runtime remains unverified.

## Device system font source

`markline_engine_create_system` creates a device-font engine on Apple/Android;
`markline_engine_create` continues to accept explicit immutable assets. Other
hosts return `MARKLINE_INVALID_FONT` for the system entry point. No platform view
or Dart/JNI callback is needed for font selection or painting. Apple retains
Core Text descriptors/tables and uses native contours when outline tables are
unavailable; Android maps the native adapter's known system-font catalog. Color
emoji use supported bitmap data, including Android's separate flag face.
Documents retain the font source after engine release. Recreate the engine when
refreshing the device font environment. OS/vendor font differences remain visible.
