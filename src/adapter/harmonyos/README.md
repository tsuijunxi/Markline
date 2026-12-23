# Markline HarmonyOS adapter (in progress)

This adapter reuses the shared C++ font, parsing, layout, streaming and render-plan
pipeline. It does not embed Android/iOS views. No global numeric handle registry
or second Markdown parser is introduced.

- `src/main/cpp/MarklineNapi.cpp`: tagged, owned Native API objects and async workers.
- `src/main/ets/Markline.ets`: typed engine/document wrappers and serialized stream queue.
- `src/main/cpp/HarmonyGraphics.cpp`: native glyph TextBlobs and immutable Drawing command recordings.
- `src/main/cpp/HarmonyRenderNode.cpp`: ArkUI custom-node drawing and playback clipping.
- `src/main/ets/NativeDrawing.ets`: internal opaque paint/node resource ownership.
- `src/main/ets/MarklineView.ets`: native drawing layers, horizontally scrolling hosted
  blocks, pinned code gutters, code-copy header and stale-result protection. Reading bounds/labels come from the shared accessibility snapshot and move with hosted scroll content.

These are implementation sources, not a published HAR release. OpenHarmony
API 20 strict ArkTS compilation and Debug/Release packaging pass. The official
HarmonyOS API 21 Release HAP also builds with bundled Hvigor 6.21.1 and was run on
the official Phone ARM64 API 24 emulator (HarmonyOS 6.1.0.126(SP1)). Static rendering, local/network images, business-card expansion, QA and ordinary
streaming through its final visible line have been exercised. See the
[example runtime checks](../../../sample/harmonyos/README.md#source-and-runtime-verification)
for the tested scope and remaining parity gates.

View inputs use ArkUI V2 reference parameters: native resource wrappers and
TypedArray buffers must not be deep-copied by V1 `@Prop`. The shared C++ layout,
render plan and native ownership model remain unchanged by this view fix.

## Build the HAR

The module follows the standard `src/main/ets` and `src/main/cpp` layout.
`sample/harmonyos` contains the HAR build workspace and a stage-model `entry` app.
The example Debug/Release unsigned HAP builds pass. Release runtime smoke checks
also pass on the official Phone emulator; physical devices and full parity
remain separate gates. See the example README for the checked scope.
Use Hvigor / `@ohos/hvigor-ohos-plugin` 6.0.5 and an installed OpenHarmony API 20
SDK. The SDK base directory must contain `20/{ets,native,toolchains,js,previewer}`;
point `OHOS_BASE_SDK_HOME` there. Keep these machine-specific paths outside git.
From `sample/harmonyos`, using your installed Hvigor entry point:

```sh
node /path/to/hvigor/bin/hvigor.js --mode module \
  -p product=default -p module=markline@default -p buildMode=release \
  assembleHar --no-daemon
```

The output is `src/adapter/harmonyos/build/default/outputs/default/markline.har`.
From the repository root, check the actual packaged libraries, not only a
separately built CMake output:

```sh
python3 src/adapter/harmonyos/tools/verify_native.py \
  --readelf "$OHOS_BASE_SDK_HOME/20/native/llvm/bin/llvm-readelf" \
  --har src/adapter/harmonyos/build/default/outputs/default/markline.har --release
```

The public entry point exports the engine/document/stream, result types and
`MarklineView`. No signing configuration is required for this local unsigned HAR
check. SDK NAPI-verification warnings remain; they are not disabled. This is a
build artifact for validation, not a published release: physical-device and
independent consumer integration still need checking. Complete license texts are checked in both HAR and consuming HAP artifacts. The source-linked example now builds an entry HAP through
the public package exports, with the native libraries and fixtures included.

## Source integration

Include `src/main/cpp/CMakeLists.txt` as the host module's `externalNativeOptions.path`.
It links the portable engine statically into `libmarkline.so`; package this
library for the selected ABI, along with the matching toolchain shared C++ runtime
(`libc++_shared.so`) when the host does not already provide it. `libace_napi.z.so`
is supplied by the device; do not package the SDK link stub. Add the native
declaration dependency in the host
module's `oh-package.json5`:

```json
{"dependencies":{"libmarkline.so":"file:/absolute/path/to/Markline/src/adapter/harmonyos/types/libmarkline"}}
```

The absolute path is an integration placeholder, not a path to commit in a
consumer project. Import the `.ets` sources through the host module until the
adapter is packaged as a HAR. Build with the available logical vp width; rebuild
the document on width changes. Provide Unicode/emoji font assets covering the
content, not only a family name. No system fonts are distributed here.

Relevant platform contracts:
[Native build configuration](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides-V5/build-with-ndk-ide-V5),
[Canvas](https://developer.huawei.com/consumer/en/doc/harmonyos-references/ts-canvasrenderingcontext2d/),
[pasteboard](https://developer.huawei.com/consumer/en/doc/harmonyos-guides-V14/use_pasteboard_to_copy_and_paste-V14/).

## Host regression (not HarmonyOS runtime verification)

The native bridge deliberately uses the common Native API subset. On a machine
with Node headers and a built shared C ABI library, its host-only entry point can
be compiled and checked without pretending this is an ArkUI test:

```sh
c++ -std=c++14 -O2 -shared -undefined dynamic_lookup \
  -DMARKLINE_NODE_HOST_TEST=1 -I /path/to/node/include \
  -I /path/to/Markline/src/adapter/common \
  /path/to/Markline/src/adapter/harmonyos/src/main/cpp/MarklineNapi.cpp \
  -L /tmp/markline-portable-build -lmarkline_ffi \
  -Wl,-rpath,/tmp/markline-portable-build -o /tmp/markline_napi.node
MARKLINE_TEST_NAPI=/tmp/markline_napi.node \
MARKLINE_TEST_FALLBACK_FONT=/path/to/local/unicode.ttf \
  node /path/to/Markline/src/adapter/harmonyos/tests/native_bridge_test.cjs
```

The shown link flags are macOS host flags. The real HarmonyOS target uses the
provided CMake file and `libace_napi.z.so`. Host tests exercise real Markdown,
concurrent builds, immutable paint buffers, hosted code/table plans, incomplete
links, stream concurrency rejection and safe disposal during pending work.

The new reading-node bridge is covered by the Native API host regression. It
prepares the C++ snapshot on the native paint worker; the ArkUI layer then copies
the cached labels and document rectangles. Strict ArkTS compilation passes; actual assistive reading remains unverified.

## Image sources and resource relayout

`MarklineImage.ets` mounts native ArkUI Image components at published inline or
table coordinates. `MarklineView.imageSource` may map a semantic URL to a local
ResourceStr. Decoded dimensions feed the common resource registry and an async
rebuild; retry recreates the failed image. The callback uses original decoded
pixel dimensions from [ArkUI Image.onComplete](https://developer.huawei.com/consumer/en/doc/doccenter-references/api/ts-basic-components-image).
SDK compilation and Phone emulator loading of local and remote images pass;
physical-device image behavior remains unverified.

A `MarklinePaintSnapshot` now owns a retained source document for image updates.
Call `snapshot.dispose()` when directly using `preparePaint`; MarklineView does
this automatically for replaced, stale and disappearing snapshots. Native API
host regressions verify image metadata, async rebuild after caller disposal and
cache-generation convergence. They do not validate ArkUI loading or callbacks.

## Link activation

`MarklineView.onLink` receives `{ url, label }`; the business host owns navigation.
`MarklineDocument.linkAt(x, y)` queries the existing native interaction index in
logical document coordinates. Hosted table taps are converted from scroll
content coordinates before querying. Reading nodes also carry their link URLs.
The bridge requires C ABI version 8 and rejects mismatched libraries at startup.
Host NAPI tests verify link hits/misses and disposed-handle rejection. ArkUI
gesture routing and assistive activation remain target verification gates.
The [ClickEvent coordinate contract](https://developer.huawei.com/consumer/en/doc/doccenter-references/api/ts-universal-events-click/)
uses coordinates relative to the clicked component, in vp.

## Headings and literal search

`await document.headings()` and `await document.findText(query, caseSensitive, limit)`
use the same C++ queries as native iOS/Android. Native workers retain the input
while running; completion copies detached values into ArkTS/JS before releasing
native search results. UTF-8 source ranges and hosted block content geometry
are preserved. An empty query or zero limit returns no matches. Host regressions
cover concurrent queries, Unicode folding/normalization and caller disposal.
ArkUI rendering/interaction and scroll-to-match remain unverified.

`MarklineView.searchQuery` and `searchCaseSensitive` query the retained visible
publication. `activeSearchMatch`, `searchHighlight` and `activeSearchHighlight`
control the paint overlay; `onSearchResults` delivers the matching data. The
source implementation rejects stale query results and re-queries after resource
relayout. `MarklineSearchHighlights.ets` consumes native fragment rectangles and
subtracts hosted content origin/scroll offsets under the fixed-gutter clip. It
adds no touch or reading nodes. These new ArkUI sources still require SDK/runtime
validation; Flutter pixel tests do not establish HarmonyOS correctness.

## Reproducible SDK checks

The verified Apple Silicon SDK archive comes from the
[OpenHarmony 6.0 release directory](https://repo.huaweicloud.com/openharmony/os/6.0-Release/).
Its installed `oh-uni-package.json` identifies the components as API 20,
6.0.0.47 Beta1; the archive's release-directory name is not a stronger stability
guarantee. Verify its published SHA-256 before extraction. The checks below do
not install or change a global SDK. From the repository root:

```sh
OHOS_SDK=/path/to/openharmony-sdk
cmake -S src/adapter/harmonyos/src/main/cpp -B /tmp/markline-ohos-arm64 \
  -DCMAKE_TOOLCHAIN_FILE="$OHOS_SDK/native/build/cmake/ohos.toolchain.cmake" \
  -DOHOS_ARCH=arm64-v8a -DOHOS_STL=c++_shared -DCMAKE_BUILD_TYPE=Release \
  -DMARKLINE_BUILD_PORTABLE_TESTS=OFF
cmake --build /tmp/markline-ohos-arm64 --parallel 6
python3 src/adapter/harmonyos/tools/verify_native.py \
  --readelf "$OHOS_SDK/native/llvm/bin/llvm-readelf" \
  --bridge /tmp/markline-ohos-arm64/libmarkline.so
node src/adapter/harmonyos/tools/check_ets.cjs --sdk "$OHOS_SDK"
```

The ELF check validates AArch64, stable SONAMEs, declared C exports and native
Drawing/ArkUI dependencies. HarmonyOS uses one shared library containing the
engine; Flutter's default portable C ABI build remains shared.

The semantic check uses the SDK's modified compiler, official component/kit
declarations and every adapter `.ets` file plus the `sample/harmonyos/entry` page, ability
and components. Official SDK global declarations supply the timer/logging types. It does not substitute mock globals.
The verified SDK emits one NAPI-declaration warning (TS28014) and no errors.
This checker does not emit bytecode, run ArkTS-specific lint or produce a HAR;
those remain separate gates.

## Revealing a search match

Enable `revealActiveSearchMatch` and set `activeSearchMatch`. The selected match's
first visual fragment requests navigation. Hosted code/table components own their
horizontal Scroller, clamp the target to content bounds, and reserve fixed
gutters. Their paint offset comes from the controller after scrolling; the
deprecated `onScroll` callback is not used.

`onRevealSearchMatch(frame)` receives a fresh `[x, y, width, height]` Float64Array
in logical document coordinates after horizontal positioning and viewport
clipping. Root text reports its original document rectangle. The business host
scrolls its vertical page/list and accounts for any content before the Markline
view. The adapter does not add a vertical container or document padding.

`sample/harmonyos/SearchNavigation.ets` demonstrates a document-only outer Scroll,
previous/next controls, query changes and deferred reveal until viewport measure.
The parent still builds/owns the width-matched document and handles links. This
is a source component, not a packaged runnable HAP.

```sh
MARKLINE_TEST_NAPI=/path/to/host/markline_napi.node \
  node src/adapter/harmonyos/tests/search_viewport_test.cjs --sdk /path/to/openharmony-sdk
```

This test runs SDK-transpiled geometry against real native table match rectangles,
including forward/backward reveal, gutters, wide fragments and link-coordinate
conversion. SDK semantic checks include the adapter and sample. These checks do
not instantiate Scroller/native drawing nodes; ArkUI runtime behavior remains unverified. Strict ArkTS HAR/HAP builds pass separately.

## Native glyph playback

`MarklineDocument.preparePlayback()` prepares the existing PlaybackPlan on a
native worker; subsequent `playbackFrame(progress, resumeSource, includeText)`
and `advancePlayback(progress, budget, viewports)` query that same index.
`PlaybackFrame` contains detached numeric fields, UTF-8 source boundary,
Float64Array glyph/chrome clips, active block ID and optional prefix text.
`PlaybackViewport` supplies a native block index and logical horizontal offset.
`sourceExtends(previous)` checks append continuity without a second source map.

The Native API worker owns its document until preparation completes, even when
the caller disposes its wrapper. Frame data is copied before its C frame is
released. Host regressions cover time budgets, 60/120 Hz equivalence, wide code,
scroll overrides, resume, invalid arguments and disposed wrappers:

```sh
MARKLINE_TEST_NAPI=/tmp/markline_napi.node node src/adapter/harmonyos/tests/playback_test.cjs
```

`MarklineView` now accepts `playbackEnabled`, `playbackPaused`, `playbackRate`
(default 60), `playbackFinal`, `onPlaybackChanged` and `onPlaybackComplete`.
Its SDK `postFrameCallback` spends elapsed nanoseconds as a time budget, pauses
outside the viewport or inactive window, and caps stalls at 150 ms. No glyph
progress is accumulated during pause/background time. Native foreground and
row-chrome layers are prepared only for playback; image path masks convert vp
coordinates to physical pixels. Accessibility prefix text is requested only
when assistive services are active. A current and newest pending snapshot
preserve source-boundary continuity; the owned snapshot retains its document.

The example keeps source arrival, follow scrolling and fresh-session component
identity outside the SDK. Pause stops glyph playback while source arrival can
continue. The adapter adds no trailing scroll padding.

The state regression uses SDK-transpiled adapter source and the real native
bridge, not mocked document geometry:

```sh
MARKLINE_TEST_NAPI=/tmp/markline_napi.node \
MARKLINE_TEST_FALLBACK_FONT=/path/to/unicode-font.ttf \
  node src/adapter/harmonyos/tests/playback_state_test.cjs --sdk /path/to/openharmony-sdk
```

Strict ArkTS compilation and Release HAR/HAP builds pass. Actual ArkUI drawing,
frame cadence, touch/scroll interactions and accessibility remain target gates.
All native libraries and bridges must use ABI 8 together, including the
five-argument Native API paint preparation with explicit layer selection.

## Selection and copy (target verification pending)

`document.resolveSelection(anchorX, anchorY, focusX, focusY, mode, clamp)` and
`document.selectAll()` execute the shared native selection resolver on a worker.
`SelectionMode` provides `Grapheme`, `Word` and `All`; clamp is for an established
drag, while initial hits remain bounded. Coordinates include hosted content
scroll offsets. Returned `DocumentSelection` values copy text, UTF-8 ranges,
fragments, direction and caret positions before releasing native storage.
Region-local UTF-8 offsets are preserved for custom Markdown slots.

The worker owns a native document reference, so disposing the caller during a
query is safe. Queries do not drive the shared selection controller. Native API
host regressions cover cross-block ranges, reverse drag, misses and disposal;
strict ArkTS/HAR compilation covers public declarations. The view now wires long press, range drag, handles, copy/select-all menu and
prose/hosted highlight layers. Parent edge auto-scroll is wired through an
optional host contract; actual ArkUI gestures, menu placement, paint and clipboard delivery remain
unverified without a target.

`MarklineView` accepts `selectionEnabled`, `selectionColor` and
`onSelectionChanged`. Native queries are coalesced to one active and one newest
pending point. A cleared/replaced document cannot regain a stale result.
Selection clears on publication replacement and inactive windows; incomplete
playback prevents selection. Tagged gesture rejection leaves unrelated child
scroll gestures available when selection is disabled.

The view converts hosted horizontal offsets before native hit testing and
projects caret positions back for handles. Highlight drawing reuses the existing
search-fragment overlay, with the same gutter/header clipping. Selection chrome
lives outside the clipped paint subtree. The platform menu and pasteboard are
host responsibilities; no new shared parser, geometry map or numeric handle
registry is introduced.

The state regression SDK-transpiles actual adapter source and uses real native
documents, checking latest-point coalescing, clear/replacement/disposal, fixed
gutters and immutable projected caret geometry:

```sh
MARKLINE_TEST_NAPI=/tmp/markline_napi.node \
  node src/adapter/harmonyos/tests/selection_state_test.cjs --sdk /path/to/openharmony-sdk
```

Strict ArkTS and Release HAR/HAP checks validate source/packaging, not actual
ArkUI execution. Target edge-scroll verification, keyboard selection and
accessibility editing actions remain open parity work.

## Selection edge scrolling

ArkUI does not expose the controller of an existing declarative Scroll as Flutter
does. Supply `selectionScrollHost` when the document is inside an existing
vertical scroller. The small `MarklineSelectionScrollHost` contract has only:

- `viewport()`: visible `[x, y, width, height]` in MarklineView logical vp units.
- `scrollBy(deltaY)`: request a vertical vp delta; return false when parent
  bounds, disabled scrolling or other host policy reject it.

The example's document starts at scroll content origin, so its viewport is
`[0, scroller.currentOffset().yOffset, width, viewportHeight]`; the callback uses
the existing Scroller. Both whole/stream and search examples wire this contract.
For a document further down a list, subtract that document's content origin.
The view never binds a replacement parent controller or adds trailing padding.
Keep the host object stable while a gesture is active.

The existing display-frame callback handles playback and edge dragging. Only an
active edge drag requests scroll frames. Elapsed time is measured in nanoseconds,
stalls are capped at 50 ms, and continuous pointer events do not reset the clock.
Native selection is updated from actual committed viewport changes, including
hosts that apply scroll requests on the following frame. Scroll position is never
predicted. Releasing, clearing or backgrounding stops the edge clock.

`tests/selection_edge_test.cjs --sdk /path/to/openharmony-sdk` executes the actual
SDK-transpiled controller with a numerical host, checking 60/120 Hz equivalence,
continuous drag, pause/stall handling, document bounds, rejecting physics and
committed-coordinate projection. This proves timing/contract behavior, not
actual ArkUI scrolling or touch capture. Device/runtime checks remain required.

### Hardware keyboard selection

The focusable document accepts Ctrl+A (select all), Ctrl+C (copy selection),
and Escape (clear selection). Shortcuts are inactive when selection is disabled
or playback is revealing text. Modifier-state errors are forwarded to `onError`.
Actual focus traversal, key dispatch and system clipboard behavior still require
a HarmonyOS runtime. Arrow-key selection extension remains open.

### Native summaries

`await document.summarize(3)` returns `DocumentSummary`: rendered text,
`contentHeight`, total visual `lineCount`, and `truncated`. Zero is unlimited;
negative, fractional and non-finite limits are rejected. The NAPI worker holds
the publication until the result is copied to ArkTS. The native-backed regression
covers truncation, unlimited text and disposal during a pending query. Summary
height preserves fractional layout precision; public document dimensions round
up. Summary presentation is described below; target clipping and interaction still require runtime verification.

### Summary presentation

`MarklineView({ document, summaryLineLimit: 3 })` clips a collapsed preview at
native visual-band height and adds a 44 vp Show more/Show less button. Labels,
`summaryExpanded`, and `onSummaryExpandedChanged` allow host control. Collapsing
clears selection, removes content pointer/keyboard interaction and hides reading
children while exposing the summary text. The expanded document restores its
normal interactions. Each published layout, including image-size relayout,
refreshes the summary on a worker with stale-publication rejection. The summary
presentation is inactive during progressive playback, matching native playback
views. The sample has a Summary entry. Strict SDK compilation and package checks
do not establish ArkUI clipping, accessibility or gesture behavior on a target.

### Unified activation API

`document.activationAt(x, y)` returns an owned `MarklineActivation` or null;
coordinates include hosted content offsets. `activationForTarget(id, origin)`
supports accessibility/programmatic targets. `event.info` copies target/parent,
kind, origin, source byte range, URL/label/task mark and the event path. Sequence
and generation are decimal strings to preserve all 64 bits in ArkTS/JavaScript.
Call `currentDocument.completeActivation(event, disposition)` before executing
a host default, then dispose the event. No navigation, image opening or task
source edit happens automatically. Metadata outlives the source publication;
completion against a replacement rejects stale events. Native-backed tests
cover link/image/task hits, dispositions, target origin, input/type validation
and disposal. Strict Release HAR and device ELF checks pass. `MarklineView.onActivate` now intercepts touch and accessibility activations,
returning an EventDisposition. `onDefaultAction` receives ready decisions; if it
is absent, link decisions retain `onLink` compatibility. Events are released
after synchronous dispatch and exposed metadata is detached. Hosted points use
content coordinates. Selection consumes the first activation; collapsed summary
and incomplete playback block activation. Image/link/task reading nodes use SDK
accessibility-click interception. Strict example integration builds pass, but
actual ArkUI click competition, scroll coordinates and screen-reader dispatch
remain target-runtime gates.

### Request-local layout style

`BuildOptions.layoutStyle` accepts typed heading font scales (six values),
heading before/after spacing, paragraph spacing, code font scale, line numbers,
language/copy chrome and code wrapping. Omitted properties retain core defaults.
NAPI copies all fields/arrays before submitting the native worker, so subsequent
caller mutation cannot alter a queued build or stream. No global defaults are
changed. Styles survive stream publications and resource relayout. Native-backed
regressions cover geometry/chrome changes, immediate caller mutation, stream/full
and rebuild equality, wrong array lengths/types and invalid metrics. The sample
enables language/copy chrome. Additional metrics and color overrides are described below; target rendering still requires ArkUI runtime verification.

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

### Business container transport (native/ArkTS foundation)

`BuildOptions.customContainers` accepts typed `ContainerDefinition` values keyed
by allowed tag and HTML `id`: business supplies Markdown source, a region name
and reserved chrome insets. NAPI copies the complete declaration before worker
submission. `document.containers()` and prepared snapshots expose detached
`ContainerInfo` with card frame, relative body frame, tag/key, unique region ID
and source range. Definitions are retained for stream publication and resource
rebuilds. The engine never extracts `<markdown>` from business HTML.

Native-backed tests cover immediate caller mutation, mount geometry, text/copy
across outside/card/outside content, body link activation, body paint commands,
stream/full/rebuild agreement and invalid definitions. Strict Release HAR builds
and device library verification pass. ArkUI mounting and the mixed-card sample are implemented below; target runtime
verification remains pending. The transport API itself does not create widgets.

### ArkUI business container builder

Pass `containerBuilder: this.businessChrome` to `MarklineView`, using an ArkUI
`@Builder` taking `(info: ContainerInfo, slot: ContainerSlot)`. Top/Bottom/Left/Right
builders receive constraints outside the measured engine body. Each region is
positioned and clipped independently; the host never embeds another Markdown
document. Missing builders fail explicitly for documents containing cards.
Collapsed summaries and incomplete playback retain their existing interaction
and accessibility gating around all child content.

The Cards sample extracts its own `<markdown>` slot and provides a horizontal
three-image gallery plus Details/Save buttons, with engine Markdown and outside
paragraphs sharing the publication. Strict HAR and sample HAP integration builds
pass. SDK-transpiled geometric tests prove the slot partition does not intersect
the body and covers the remaining card rectangle. Native transport/selection
regressions remain green. Actual ArkUI painting, horizontal gestures, business
callbacks, cross-card selection and screen-reader behavior remain target-runtime
gates. Dynamic declarations are supported below; arbitrary layout callback transport remains pending.

### Updating streaming declarations

`await stream.updateContainers(definitions)` captures all declaration fields,
including nested insets, before enqueueing. It replaces the complete list and
returns a new `MarklineUpdate` for unchanged outer source. Like append, the returned
document is owned by the caller. Use the same declaration list for a subsequent
full build when comparing final output.

Declaration changes rebuild the parsing/layout baseline; normal source appends
continue to reuse it. Existing publications, style, source and presentation
boundary stay independent. Rejected updates retain previous declarations and do
not poison the queue; build failures may consume a revision. Closed streams reject
updates. Host NAPI regressions cover caller mutation, failed-update recovery,
source retention and old geometry. Strict HAR/HAP compilation and ELF checks are
build evidence, not proof of live ArkUI interaction.


### Relayout at a new width

`await document.relayoutToWidth(width)` returns another owned `MarklineDocument`;
valid widths are finite logical values in 1..32768. NAPI performs the work off the
UI thread, retaining the native document if its public wrapper is disposed while
the operation is pending. Captured fonts/style, business declarations, source and
streaming visibility are preserved; resource rebuilds keep the resulting width.
This updates a publication, not the configuration of its originating live stream.

Native/NAPI tests cover full-build agreement, old-document ownership, container
geometry, source boundaries and invalid values. Release HAR/HAP builds and AArch64
verification pass with 59 C ABI exports. ArkUI runtime validation remains pending.

### Publication geometry ownership

The shared C ABI freezes container geometry and identifier strings at publication
time. Publishing image dimensions and then appending to a stream cannot mutate
container metadata queried from an older document, even when syntax reuse shares
its deferred chrome. Native and host NAPI regressions verify old/new geometry and
resource changes. This is ownership/transport evidence, not ArkUI rendering proof.

### Packaged license texts

The generated root `LICENSE` contains the project notices and full original
component license texts. The same text is a namespaced module resource at
`src/main/resources/rawfile/markline/LICENSE`, so consuming apps carry it too.
Regenerate or check both portable packages from the repository root:

```sh
python3 scripts/generate_portable_licenses.py
python3 scripts/generate_portable_licenses.py --check
```

Release HAR and sample HAP builds pass. `verify_native.py --har <har> --hap <hap>
--release --readelf <tool>` checks the archive's root license, its runtime resource,
and the HAP's `resources/rawfile/markline/LICENSE` against the generated file.
This adds resource verification to the existing native-library checks; it does
not establish installation or ArkUI execution on a device.

### Host selection menu actions

Pass `selectionActions: [new MarklineSelectionAction('review', 'Review')]` and
`onSelectionAction: (identifier: string, text: string): void => { ... }` to
`MarklineView`. Identifiers/titles must be nonempty; `markline.` is reserved.
First occurrence of each ID wins. Copy, Select all and Cancel stay in the menu.
The selection and menu clear before the host receives detached native text, and
callback errors are forwarded to `onError`. Host actions do not write pasteboard.

Each menu callback captures the selection revision. Replacement, clear, a removed
action, active dragging, or a pending native selection query prevents old actions
from consuming another selection. SDK-transpiled state tests use real native
documents to verify clear-before-dispatch, duplicate IDs, old revisions, removal
and pending queries. The sample imports the class through the public package.
Strict Release HAR/HAP builds pass; actual ArkUI menu interaction still requires
a HarmonyOS target.

### Scheduled stream input and publication

`engine.createStream(options)` defaults to
`MarklineStreamSchedulingPolicy.PlaybackBuffered`; optional second/third arguments
select policy and the coalescing interval in milliseconds (default 80).
Input is serialized independently of a single Native API layout job. Consume
append promises separately from the input producer; awaiting each one prevents
input from accumulating during a build. Await `finish()` after the last input.

`MarklineUpdate.document` is nullable. Inspect `published`/`status`: superseded
revisions return `Stale` with no document. Published documents remain explicitly
owned, including after stream cancellation. Handle rejected promises too.
`setBuildDemand(false)` holds ordinary appends after the first publication;
resuming demand builds the newest accumulated source. First publication,
replacement, declaration updates and finish bypass demand blocking. Connect
`MarklineView.onBuildDemandChanged` to the current stream's `setBuildDemand`, as
the sample does; do not retain a disposed stream in a late callback. Coalesced policy wakes on the core's
deadline and does not use demand; Adaptive follows the core's ready decisions.

`updateContainers` is an ordered barrier with copied declarations, preserving
accepted source and previous declarations on failure. Explicit `undefined`
optional properties are treated like omitted fields, while null/wrong types
remain invalid. Cancellation invalidates queued delivery and safely releases
in-flight work. Late completed native jobs recheck revision validity before
handing ownership to ArkTS.

SDK-transpiled public-stream tests and real Native API worker tests pass for
buffered inputs, declaration failure recovery, timer wakeups, finish parity and
cancellation. Release HAR/HAP compilation and package verification pass with 66
C ABI exports (ABI version 6). These host/build gates do not prove ArkUI runtime
behavior; that remains pending a HarmonyOS target.

The view's automatic refill callback uses native weighted playback/hosted viewport
queries, current visibility/pause state and observed preparation/mounting cost.
Its decaying peak margin follows the native PlaybackBuildBudget policy; pending
publication wait is excluded from samples. The query never advances visible
glyphs. The real-native playback-state test covers active/paused/hidden demand
and verifies that refill queries leave the visible frame untouched. This remains
host state evidence, not an ArkUI on-device result.

### Paragraph alignment

Import `MarklineAlignment` from the package and pass, for example,
`{ width: 240, alignment: MarklineAlignment.Center }` to whole builds or streams.
Natural (default), Left, Right, Center and Justified use the shared core. Natural
follows the first strong paragraph direction independently of RTL container
defaults; justified expansion retains the same limitations as the native SDKs.

Alignment is copied at submission and survives streaming, resource rebuilds,
container updates and width relayout. The SDK-transpiled public API test verifies
these geometry paths and rejects unknown/nonintegral values through the actual
Native API bridge. The current build options require ABI 8 everywhere; rebuild
the engine and bridge together. There are 72 exported C functions. This
geometry evidence is separate from ArkUI target rendering verification.

### Programmatic selection

Import `MarklineSelectionController`, create a stable instance for one component
lifecycle and pass it to `MarklineView({ selectionController: controller, ... })`.
Read `isAttached`/`selectedText`, await `selectAllText()` or call
`clearSelection()`. The view applies native geometry through its existing
SelectionState, highlights and overlay. No second selection model is introduced.

A result of true means applied to the current view. Unbound/unprepared/disabled
views, collapsed summaries and incomplete playback return false. Clear, a newer
query, document replacement and detachment invalidate pending commands; old
workers cannot select replacement content. Empty/unbound selection reads as an
empty string. `dispose` clears/detaches the controller without owning the native
document; subsequent commands/text reads throw. Controllers cannot attach to two
views at once. The controller is a stable component-lifetime input, not a copied
`@Prop`; use a fresh instance for a recreated component. The sample follows this
rule across mode/playback sessions and exposes Select all/Clear host buttons.

Real-Native-API, SDK-transpiled state tests cover command completion, clear,
supersession, replacement, duplicate binding, stale detach and disposal. Strict
HAR/HAP builds pass. Actual ArkUI controller/menu/pixel interaction remains a
target-runtime gate; host state tests do not substitute for it.

### Fixed-size custom attachments

Supply `customViews` in `BuildOptions`, for example
`[{ tag: 'badge', key: 'offer', width: 100, height: 24, depth: 4 }]`, and reference
it as `<badge id="offer" title="Offer"/>` in Markdown. Pass a
`customViewBuilder` accepting `CustomViewInfo` to `MarklineView` to build the actual
business UI. The sample's Attachments mode shows inline and table badges.

The shared native engine lays out each leaf using width, height above baseline
and depth below baseline. `document.customViews()` and prepared snapshots expose
detached rectangles, baseline, stable occurrence id, hosted-block id, source range
and sanitized attributes. ArkUI owns the child UI and actions; the adapter mounts
and clips it using those coordinates, table scroll offsets and native playback
masks. During incomplete playback attachments do not expose interaction or child
accessibility. Missing builders fail explicitly. Supplied dimensions are fixed unless `measure` is provided, as described below.

Definitions are copied before worker dispatch and retained by streaming,
container updates, resource rebuilds and width relayout. Native publication data
stays unchanged when later layouts reuse nodes. Incomplete registered tag prefixes
are held by the core stream rules; escaped/unregistered text remains literal.

ABI 7 extends build options and adds two queries (68 C exports). Rebuild both
native libraries and bridge together. All 15 host suites and strict Release
HAR/HAP builds pass; package verification confirms the AArch64 libraries, public
exports and complete licenses. These are host/build results. Actual ArkUI
attachment mounting, gestures, playback pixels and accessibility are still
unverified without a HarmonyOS target.

### Constraint-aware custom attachment measurement (ABI 8)

A `CustomViewDefinition` can supply `measure(attributes, context): CustomViewSize`
instead of fixed `width`/`height`. For example:

```ts
function measureBadge(_attributes: Record<string,string>, context: CustomViewMeasureContext): CustomViewSize {
  const width: number = context.maxWidth > 0 ? Math.min(100,context.maxWidth) : 100;
  return { width: width, height: context.fontSize + 8, depth: 4 };
}
// BuildOptions.customViews:
// [{ tag: 'badge', key: 'offer', measure: measureBadge }]
```

The context contains min/max width/height and resolved font family, size and
style. Non-positive maxima mean unconstrained, including initial table probes;
cell layout supplies the actual local width. Height/depth are above/below the
baseline. Dimensions must be finite, nonnegative, with positive width/total
height at most 32768. Callback exceptions, promises or invalid dimensions fail
the build and unblock the worker; later valid work can recover.

Native API thread-safe dispatch runs pure synchronous sizing on the owning
ArkTS runtime while layout waits on its native worker. No UI access, async
measurement, recursive builds or waiting for another build is allowed. Host UI
creation remains after publication. Native definitions retain the callback for
streaming, declaration/resource updates, relayout and retained old publications;
the original build-options object need not be retained by business code.

The sample Attachments mode uses this callback. Real Native API tests cover local
table/inline constraints, errors, concurrent builds, cancellation during sizing,
and closing a host runtime with queued or active sizing. All 15 host suites and
strict Release HAR/HAP builds pass. Package checks confirm 72 C exports, licenses
and AArch64 dependencies. This is ABI 8; rebuild the engine and bridge together.
Actual ArkUI interaction/rendering remains a separate target-runtime gate.

Dispose every returned document and stream when finished. Retained native
measurement definitions keep their callbacks and captured business state alive
until the last owning publication/stream is released. These regression results
verify functionality and ownership, not callback latency or memory performance.

### Reading semantics and mapped activation

Reading-node activation now resolves its published node id to the native
interaction target. It does not hit-test the center of a merged multiline
rectangle, which can be whitespace. Links, images and task nodes retain the
existing accessibility event origin and action-disposition checks. Activations
are suppressed while the displayed publication differs from the new input.

The ArkUI reading overlay advertises hyperlink/image/text roles. Task reading
nodes advertise checkbox role and their native checked state; ordinary text does
not receive a checkbox state. Host custom widgets continue to own their own
semantics. Strict SDK compilation verifies these modifier declarations; actual
screen-reader announcement and navigation still require target validation.

The native/host regression contains a wrapped link whose center misses the link
and whose reading-id activation succeeds. Image/task activation is also checked.
The additive C function keeps ABI 8 and makes 72 exports. Rebuild the native
engine/bridge together before using the updated SDK.

### Native Drawing backend validation

Device rendering prepares glyph TextBlobs and an immutable native command record
on the native worker. ArkUI custom nodes retain that publication and replay the
record with the current playback clip. ArkTS receives no glyph outlines or PNG
paint arrays. Image and custom-view overlays remain ArkUI components. Native
font streams own their bytes, and immutable typefaces are shared across active
publications. The Node host bridge retains its portable paint path solely for
ownership/state regression tests; those tests do not validate device Drawing.

The Release Phone API 24 emulator completed the 1,033-batch large-message stream,
including its final `123456789` line. Callback cadence at displayed heights
2,400–3,500 vp averaged 15.94 ms (960 samples), compared with 48.76 ms in the prior
Canvas baseline (360 samples). At 8,500–11,000 vp it averaged 30.76 ms (360 samples),
compared with 40.58 ms in the intermediate Canvas strip-redraw experiment. These
are single-run playback callback intervals, not CPU drawing duration, presented
frames or GPU completion. Sampling logs were temporary and removed afterward.
Late-stream degradation and isolated long pauses remain; this is not a claim of
full performance or visual parity. Some remote corpus images still showed alt
text in this run and require separate loading checks.

### Hosted playback update granularity

HiTrace isolated late-stream cost primarily in ArkUI component rerendering. A
new global playback frame and freshly filtered image/reading/custom-view arrays
invalidated all old code/table components. Evaluating a global frame inside a
child parameter expression also registered that global reactive dependency even
when the derived clip object was reused.

Overlay metadata is now partitioned once per publication. Each hosted block
observes a small local clip state; global playback updates it outside UI build
only when that block's intersected reveal/chrome geometry changes. Bounds retain
horizontal content width so scrolling cannot truncate already revealed text.
Demo image/Builder callbacks and hosted callbacks retain stable references.
No C++ parser, layout or playback-plan algorithm changed in this fix.

In 4-second active tail HiTrace windows on the same Release Phone emulator,
hosted-component updates fell from 2,330 / 2,043 ms to 215 / 505 ms, and main-view
rerendering from 960 ms to 464 ms. These are accumulated wall-time trace slices,
not exclusive CPU samples; nested categories must not be summed. CPU stack
sampling was unavailable because the emulator denied hiperf's perf mmap.
Tail playback callback intervals (displayed height 8,500–11,000 vp) averaged
30.76 ms before (360 samples) and 16.24 ms afterward (720 samples); intervals above
40 ms fell from 50/360 to 4/720. Full-stream completion and final content were
checked. These are single-run measurements, not GPU presentation timing or a
physical-device guarantee. Isolated long intervals remain. All temporary cadence
probes were removed from the final Release source.

### Streaming hosted-block publication replacement

A keyed ArkUI ForEach child can retain the first immutable block captured by its
builder. Replacing the block array alone did not reliably replace that captured
paint resource: the document reserved six code lines while the hosted view still
showed the early two-line publication. The per-block observed holder now carries
both the latest block publication and its reveal frame. Only the frame/publication
update path replaces the block; a retained UI builder never writes its captured
old block back. Dimensions, position and image/reading/custom-view metadata are
read through that holder. Non-appending document replacements change the child
generation; appends preserve horizontal scrolling and block identity.

The Phone emulator QA fourth response was streamed from partial source to its
complete Kotlin fence. All six lines, including bindOnMain, else, document.close
and the final brace, were visually checked afterward. The fix does not change
C++ parsing, shaping or layout and does not restore global per-frame block input.

The ordinary streaming fixture was also replayed independently after the holder
fix. Its stage table displayed the header and all five data rows (Parse, Build,
Layout, Publish, Event), replacing the earlier header/Parse-only stale view.
The table was inspected after playback completion on the Phone emulator.
