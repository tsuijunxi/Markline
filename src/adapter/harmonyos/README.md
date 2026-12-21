# Markline HarmonyOS adapter (in progress)

This adapter reuses the shared C++ font, parsing, layout, streaming and render-plan
pipeline. It does not embed Android/iOS views. No global numeric handle registry
or second Markdown parser is introduced.

- `src/main/cpp/MarklineNapi.cpp`: tagged, owned Native API objects and async workers.
- `src/main/ets/Markline.ets`: typed engine/document wrappers and serialized stream queue.
- `src/main/ets/MarklineCanvas.ets`: native glyph paths and bitmap-color PNG consumption.
- `src/main/ets/MarklineView.ets`: fixed Canvas viewport, horizontally scrolling hosted
  blocks, pinned code gutters, code-copy header and stale-result protection. Reading bounds/labels come from the shared accessibility snapshot and move with hosted scroll content.

These are implementation sources, not a verified HAR release. Native arm64
cross-compilation and SDK semantic checking now pass with the OpenHarmony API 20
public SDK, component version 6.0.0.47 Beta1. This is not commercial HarmonyOS
compatibility or target execution evidence. Hvigor 6.0.5 now passes strict ArkTS
compilation and Debug/Release bytecode HAR packaging with the shared native
engine and C++ runtime included. Simulator/device drawing and interaction
remain required. The Canvas
implementation has not run on ArkUI. Themes, custom attachments, target-verified selection/search navigation, full accessibility actions/roles and the
target-verified time-based progressive playback are still parity gates.

## Build the HAR

The module follows the standard `src/main/ets` and `src/main/cpp` layout.
`sample/harmonyos` contains the HAR build workspace and a stage-model `entry` app.
The example Debug/Release unsigned HAP builds pass; actual target execution is
still unverified. See the example README for its build and runtime gates.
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
build artifact for validation, not a published release: target execution,
consumer integration on a real runtime and complete SDK license/notice packaging
still need checking. The source-linked example now builds an entry HAP through
the public package exports, with the native libraries and fixtures included.

## Source integration

Include `src/main/cpp/CMakeLists.txt` as the host module's `externalNativeOptions.path`.
It builds `libmarkline.so` and its shared `libmarkline_ffi.so` dependency; package
both for the selected ABI, along with the matching toolchain shared C++ runtime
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
the cached labels and document rectangles. ArkUI compilation and actual assistive
reading remain unverified until a HarmonyOS SDK/runtime is available.

## Image sources and resource relayout

`MarklineImage.ets` mounts native ArkUI Image components at published inline or
table coordinates. `MarklineView.imageSource` may map a semantic URL to a local
ResourceStr. Decoded dimensions feed the common resource registry and an async
rebuild; retry recreates the failed image. The callback uses original decoded
pixel dimensions from [ArkUI Image.onComplete](https://developer.huawei.com/consumer/en/doc/doccenter-references/api/ts-basic-components-image).
These ArkUI sources have not been SDK-compiled or device-verified.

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
The bridge requires C ABI version 5 and rejects mismatched libraries at startup.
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
  --bridge /tmp/markline-ohos-arm64/libmarkline.so \
  --engine /tmp/markline-ohos-arm64/common/libmarkline_ffi.so
node src/adapter/harmonyos/tools/check_ets.cjs --sdk "$OHOS_SDK"
```

The ELF check validates AArch64, stable SONAMEs, device dependency names and all
45 declared C exports. The build explicitly supplies SONAMEs because external
CMake versions without an OHOS platform module can otherwise embed
`common/libmarkline_ffi.so` in `DT_NEEDED`. Device dependencies must use the
packaged `libmarkline_ffi.so` name.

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
not instantiate Scroller/Canvas; ArkUI runtime behavior, HAR packaging and
strict ArkTS lint remain unverified.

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
All native libraries and bridges must use ABI 5 together, including the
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
search-fragment Canvas, with the same gutter/header clipping. Selection chrome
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
