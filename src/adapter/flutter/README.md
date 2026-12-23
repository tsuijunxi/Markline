# Markline Flutter adapter (in progress)

The integration follows Onetex's direct Dart FFI approach. It does not embed the
iOS/Android Markline view. The shared C++ pipeline performs parsing and layout;
Flutter Canvas consumes native glyph paths and bitmap-color emoji. Hosted tables and
code blocks have horizontal scrolling, fixed line-number gutters and code copying.
Published reading nodes also supply Canvas text semantics, including headings and hosted code/table text. Inline and table images mount through Flutter ImageProvider with retry and native resource relayout. Declarative business containers mount host widgets around a Markdown body in the same document; arbitrary foreign layout callbacks remain pending. Selection uses the native resolver with Flutter handle overlays and a copy/select-all menu.

Implemented source: owned engine/document/stream wrappers, background construction,
UTF-8 byte spans, ordered streaming updates, native paint snapshots and explicit
disposal with native finalizers. Paint resources are prepared off the UI isolate;
decoded Canvas images stay alive until their drawing is replaced. Dart analysis and 54 real native-library/widget tests pass on the host.
The included iOS simulator runner also builds and displays the sample document.
The native ABI has separate host regression tests under `../common/tests`.

Build `../common` with CMake to obtain `libmarkline_ffi`. During host integration,
pass that library's absolute path as `libraryPath`. The Android arm64 example APK builds and runs on an API 33 emulator with Impeller/OpenGLES. iOS/macOS use the shared source target
`MarklinePortable.podspec` at the repository root. The iOS simulator runner builds
and runs; macOS target integration still needs verification. Progressive glyph playback, selection, activation, search and summary widgets are implemented; target screen-reader coverage remains incomplete.
`MarklineView(document: document)` paints at the document's existing layout width;
the host can call `document.relayoutToWidth(width)` when that width changes. It does not perform automatic relayout.
This package is not ready to publish or to claim iOS/Android feature parity.

```dart
final engine = await MarklineEngine.create(
  fonts: [
    MarklineFontAsset('Body', bodyFontBytes),
    MarklineFontAsset('Symbols', fallbackFontBytes),
  ],
  libraryPath: nativeLibraryPath,
);
try {
  final document = await engine.build(
    '# Markline\n\nA **native** document.',
    config: const MarklineConfig(width: 320),
  );
  try {
    print(document.size.height);
    print(document.text);
  } finally {
    document.dispose();
  }
} finally {
  engine.dispose();
}
```

### Device system fonts

On iOS/macOS/Android, use the device's installed fonts without copying font files
into Dart or shipping the sample font assets:

```dart
final engine = await MarklineEngine.createSystemFonts();
final document = await engine.build(
  '# System fonts\n\n中文 **Bold** 👩🏽‍💻 🇨🇳',
  config: const MarklineConfig(width: 360),
);
```

Dispose documents and the engine as in the asset-font example. The demo defaults
to this mode; `DemoRuntime.load(bundledFonts: true)` retains the bundled-font
comparison path. System fonts are not redistributed. Apple uses retained Core Text
font tables and descriptors, uses native glyph contours, and converts original
color glyphs to PNG resources when system color tables are unavailable. Android maps its installed font files and explicitly
selects the split flag font for regional-indicator sequences. Both still use
shared C++ layout and Flutter Canvas painting, without platform views.

System fonts vary across OS versions and Android vendors. This mode aims to
follow the native app on each device; it does not promise identical iOS/Android
line breaks or pixels. Android currently follows the native adapter's known
Roboto/Noto catalog; devices with different font catalogs need further coverage.
Recreate the engine to refresh the font environment. Other hosts must supply
font assets; unsupported system-font creation fails explicitly.

For explicit asset fonts, register fonts covering the content and generated Markdown markers, including
U+25CF for bullet lists. Missing glyphs are rejected instead of silently dropping
content. System fonts used in host tests are not distributed with this package.

## Native integration tests

After building `markline_ffi`, set `MARKLINE_TEST_LIBRARY` to its absolute path
and `MARKLINE_TEST_FALLBACK_FONT` to the same local Unicode fallback used by the
native regressions, then run `flutter test` from
this package. Tests use the actual C ABI and background isolates, not mocks.
An absent native library/SDK is an unmet gate, not a passing test.

The widget regression uses a real native library, paints to a Flutter image,
checks for visible ink, exercises hosted scrolling and disposes the caller's
document during preparation. Dart analysis is clean. Forty-two tests pass with Flutter 3.50.3 / Dart 3.14.3,
including real bitmap-color emoji (ZWJ family and flag), inline/table image pixels, resource relayout, retained decoding and retry.
Set `MARKLINE_TEST_COLOR_FONT` to a local supported bitmap-color font to include
the color test; an absent font produces an explicit skipped test. No system
font is distributed. The test image is optionally written to
`MARKLINE_TEST_ARTIFACTS`.

## Minimal example

The default `example/lib/main.dart` home has the same eight entries and order
as the native iOS demo: extended grammar, production gallery, streaming, QA chat,
large message, three-scope text comparison, business card and large-stream stats.
The galleries contain the same 24/26 sources; large message joins the production
samples into one selectable document. QA uses the same local questions, answers,
input cadence and time-based glyph playback. The business gallery, Markdown body
and two buttons remain in a single document.

Run `python3 scripts/sync_portable_demos.py` at the repository root to regenerate
both Flutter and Harmony sample assets from iOS; `--check` detects drift.
The multilingual renamed font subsets and original gallery photos are Demo-only
assets with bundled licenses. They do not increase the SDK library artifact.
Other image URLs use the normal network loader.

The comparison page uses the native text fixtures with Flutter Text as its local
baseline. It reports C++ build/TextPainter layout, visible subtree CPU paint,
and a mount-to-frame-end proxy, with the scopes stated on screen. The proxy does
not measure GPU completion or actual display. UIKit/YYText are unavailable here.
Detailed parse/layout/publish probes are unavailable in the portable stream
binding; the profile page labels them as such rather than displaying zeros.

The former small technical playground is retained for adapter regression checks.
Use `--dart-define=MARKLINE_DEMO_ROUTE=/adapter-checks` to launch it. Debug builds also expose an `适配检查` toolbar action; the existing iOS
UI tests use this explicit action. Release builds show only the eight demo entries. Historical
technical-screen UI scripts must use this route; ordinary builds open the new
home. `integration_test/demo_catalog_test.dart` validates the default eight-entry
home, all 50 sources, single-document large message, card expansion, anonymous
native tags, stream/chat/profile and the local benchmark.

The included iOS runner uses CocoaPods explicitly in project-local configuration.
From `example`, run `flutter pub get` and `flutter run -d <simulator-id>`.
It has been built and its document screen inspected on an iPhone simulator.
No personal signing Team is stored in the project.

For desktop manual loading, generate a host runner first and use
`--dart-define=MARKLINE_LIBRARY=/absolute/path/to/libmarkline_ffi.dylib`.
Android Debug and ARM64 Release APK packaging pass. Release runtime checks are recorded below; full cross-platform parity remains pending.

## Apple source integration

The Flutter plugin depends on `MarklinePortable`, a C++-only Pod that excludes
the UIKit view adapter. Until it is published to a specs repository, declare its
local repository path in the example/host Podfile alongside Flutter's generated
pod installation:

```ruby
pod 'MarklinePortable', :path => '/path/to/Markline'
```

The C ABI entries are retained for FFI calls even in stripped builds. The plugin
metadata supports iOS and macOS; there is no platform channel or native View
wrapper. This remains monorepo/local-path integration rather than a publishable
standalone pub.dev package.

## Device UI regression

The iOS `RunnerTests` target is a system UI test client. It launches the ordinary
example, waits for a visibly different intermediate stream frame, compares the
final document's raw pixels with the whole-document baseline, and checks that
a horizontal code drag changes the document image. This test passes on the
dedicated iPhone simulator. Its CocoaPods dependencies are intentionally separate
from the application: the UI client does not consume the C++ engine.

A Flutter `integration_test` case is also included for iOS/Android. It builds on
iOS, but local Flutter log-based VM discovery currently stalls before execution;
it is not counted as passing. Host rendering tests and system UI results are
recorded separately.

The Android runner uses Flutter 3.50's standard Gradle/AGP/NDK versions. The
plugin can match a host's AGP and NDK using `markline.agpVersion` and
`markline.ndkVersion` Gradle properties; the example declares its versions locally.
The Android arm64 debug example has been built with SDK/Build Tools 36, NDK 28.2 and CMake 3.22.1. Its API 33 emulator smoke test verifies intermediate streaming, exact final-document pixels, horizontal code motion and fixed line-number pixels. This is functional verification, not a performance measurement. The root aggregate build and standalone AAR packaging checks remain pending. Tests select `emulator-5554` explicitly and do not require a USB
phone.

For Android runtime checks, select the emulator explicitly:

```sh
cd src/adapter/flutter/example
ANDROID_SERIAL=emulator-5554 flutter run -d emulator-5554
```

Use the same explicit serial for `adb` installation, screenshots and log capture
(`adb -s emulator-5554 ...`). A connected physical device must not become the
implicit target, and a phone's USB-debugging approval is not a test prerequisite.

## Reading semantics

Canvas reading labels and geometry come from the existing C++ accessibility
snapshot, prepared on the worker and copied as owned values. Structural nodes
with empty labels are omitted. Hosted block nodes live inside the actual scroll
content, and their document rectangles are converted into block-local coordinates.
The widget test checks actual semantic labels for a heading, paragraph and code
while the caller's document is already disposed. Native tests cover bounds, roles
and concurrent queries. Screen-reader activation, richer table roles and target
VoiceOver/TalkBack verification remain separate parity work.

## Android emulator screenshot regression

Run `flutter pub get` after creating/updating a runner so generated plugin
registration is refreshed. Install and open the example on an arm64 emulator.
The screenshot regression uses Python with Pillow, selects its emulator explicitly
and never restarts ADB or falls back to a USB phone:

```sh
cd src/adapter/flutter/example
python3 tool/android_ui_smoke.py --adb /path/to/adb \
  --serial emulator-5554 --output /tmp/markline-flutter-ui
```

It waits for real reading labels, captures the document region, checks a visible
intermediate stream frame followed by two frames exactly matching the original
whole-document pixels, then drags code and checks that its image moves while the
line-number pixels stay fixed. Saved PNGs and `result.json` make the result
reviewable. Use `--require-images` for the current bundled-image example; this also checks
actual decoded PNG pixels and the inline image aspect ratio. Selection, progressive
glyph playback, multilingual fonts and release performance remain separate gates.

## Images and resource layout

Published image rectangles and hosted-block identities come from C++, alongside
the same document's text geometry. Flutter uses its normal ImageProvider/cache
for loading; an optional `MarklineView.imageProvider` maps semantic URLs to
business-owned assets or authenticated providers. Images inside links keep their original image resource URL and use the parent
reading label to avoid duplicate announcements. The catalog uses real HTTP(S)
providers, relative URLs use registered Flutter assets, and the business-card
URLs map to their bundled photographs. Android hosts must declare
`android.permission.INTERNET` in the main application manifest for network
images in Release as well as Debug; the example includes this permission.

The adapter-validation screen and offline widget regressions use bundled/memory
images. Separately, `example/integration_test/image_loading_test.dart` exercises
the actual demo provider on a device: a bundled asset and all four catalog HTTPS
image URLs, each inline and inside a table. Run from the example directory:

```sh
flutter drive --driver test_driver/integration_test.dart --target integration_test/image_loading_test.dart -d emulator-5554 --no-dds
```

This device test passed on the Android emulator. Unlike offline decoding tests,
it depends on network availability and reports download failures explicitly.

A decoded size enters the existing bounded native resource registry. The view
coalesces reports and rebuilds resource geometry on a worker, preserving original
source, normalized parameters and any incomplete-stream presentation boundary.
It retains the visible native document, rejects stale work and keeps unchanged
image widgets/decoded handles during append updates. Failed images show a retry
action without discarding the document. Aspect fitting matches the native iOS
image view.

For manual integration, `document.images` returns published image metadata;
`publishImageSize(index, size)` returns whether that publication needs rebuilding.
It can return true even when a cache entry already existed: the document may
have been built before that entry. `await document.rebuildResources()` returns a
separately owned document; dispose it when no longer used. Existing documents
are immutable. The widget handles these operations automatically.

Image regressions pass in the host, iPhone simulator and Android API 33
emulator. Target checks verify decoded inline/table images and intrinsic-size
relayout, intermediate streaming, identical final-document pixels, horizontal
code scrolling and fixed line numbers. These functional checks use bundled
image bytes; external network I/O and release performance remain unverified.

## Link activation

Pass `MarklineView(onLink: (link) { /* host navigation */ }, ...)` to receive
`MarklineLink.url` and `.label`. The adapter does not launch URLs automatically.
Touch input uses the shared native interaction index, including hosted table
content coordinates after horizontal scrolling. Semantic link nodes expose the
same callback for assistive activation. `document.linkAt(Offset(x, y))` is also
available for custom hosts; coordinates are logical document/content units.
The visible view retains its document across asynchronous updates.

The current C ABI is version 8, adding owned business measurement dispatch. Version 7 added fixed-size custom attachments. Version 6 added paragraph alignment. Version 5 added detached selection text, fragments
and caret positions. Version 4 added native complete/background/foreground layers. Version 3 added native glyph playback geometry.
Version 2 introduced URL spans in reading-node views. Rebuild
the native library together with the Dart adapter; older native binaries are
rejected before reading their structs. Host regressions cover native hit misses,
text/image links, scrolling table activation, semantic activation and caller
disposal. Target-runtime link checks are separate from host tests.

The iPhone simulator system UI test activates the `Flutter` link and verifies
the exact URL received by the example host. Its image/stream/code regression
also passes with ABI 2. The Android API 33 emulator also passes the real link-click callback check,
alongside decoded images, streaming final-pixel equality and fixed code gutters.

## Headings and literal search

```dart
final headings = await document.headings();
final matches = await document.findText('query', caseSensitive: false, limit: 1000);
```

Both operations run on a worker and retain the document until completion. Results
are detached immutable Dart values and remain usable after document disposal.
Heading identifiers come from the shared engine, including duplicate-title
anchors. Search uses the existing Unicode case-folding/normalization rules and
only published visible text. Empty query or zero limit returns an empty list.

Ranges are UTF-8 byte offsets into original Markdown; they are not Dart String
indices. A match may contain multiple visual fragments. Each fragment carries
its hosted block identifier and logical content rectangle, so a highlight must
follow that block's scroll offset. These APIs provide query data; scroll-to-match is opt-in through the view.

The iPhone simulator query entry is system-UI verified: one heading and two
`Flutter` matches reach the business host, with the image/stream/link/code tests
also passing. On the Android API 33 emulator, a direct screen tap on Query and
inspection of the resulting real screenshot verify the same result. The full
UIAutomator query loop has not passed because of intermittent shell/dump timeouts;
the direct interaction check is recorded separately from that automated gate.
No emulator-memory root cause has been established.

## Search highlighting

```dart
MarklineView(
  document: document,
  searchQuery: 'query',
  searchCaseSensitive: false,
  activeSearchMatch: 0,
  onSearchResults: (matches) { /* update the host search controls */ },
)
```

The view queries its retained visible publication on a worker. Query or document
changes discard stale results; decoded-image relayout re-runs the query against
the replacement geometry. Empty query clears highlights. `onSearchResults` emits
detached results for the current input publication, not late results from an old
one. Matching is limited to the native default of 1000 results.

`searchHighlight` and `activeSearchHighlight` control overlay colors. An out-of-
range `activeSearchMatch` selects no special match. Changing the active index
only repaints; it does not rebuild layout or re-run search. Hosted highlights
move in the actual horizontal scroll content and share its clipping/gutters.
Overlays ignore touch and semantics, leaving links, image retry and reading
nodes intact. The host still owns search controls and navigation.

Real native-library widget tests inspect exact pixels after table scrolling,
active-index changes and image resource relayout. They also activate links through
the overlay and replace an in-flight query before accepting its result.

The iPhone simulator system UI regression verifies an actual link-region pixel
change after Query and successfully activates that highlighted link. Its
image/stream/code regression also passes. The Android highlight APK builds and
installs; this new overlay's target-screen check is still outstanding because
ADB activity/screenshot commands timed out. Earlier Android query/link checks
do not establish the new overlay's runtime behavior.

## Revealing the active match

Set `revealActiveSearchMatch: true` together with `activeSearchMatch`. After
layout, the selected match's first visual fragment requests visibility through
Flutter's existing `showOnScreen` chain. Hosted horizontal scrolling and an outer
vertical scroll view are resolved together. Code requests reserve the pinned
leading gutter. Scrolling is immediate and respects ancestor implicit-scrolling
physics; the default is false. Changing the index does not repeat the search.
Out-of-range indices do not move the viewport.

The Long search example starts at a deep table match. Its Query action cycles
between the two matches. Native-library widget tests verify simultaneous
horizontal/vertical reveal, backward code reveal outside the gutter, unchanged
query counts and disabled/out-of-range behavior. Target navigation results are
recorded separately from host tests.

The iPhone simulator long-search test verifies a deep hosted-table match is
revealed and can invoke its URL, then cycles back to the top match, verifies its
frame is inside the viewport and activates it with a physical coordinate tap.
One platform accessibility issue remains: the returned visible virtual link can
report `isHittable=false` despite working touch input. This is recorded as an
accessibility gate, not considered fixed by the navigation result. The temporary
reveal-margin experiment did not resolve it and was removed. Android emulator UI checks also pass deep-table navigation and return-to-top activation; this does not establish screen-reader behavior.

## Native glyph playback

```dart
await document.preparePlayback(); // Worker prepares the core index once.
var frame = document.playbackFrame(0);
final progress = document.advancePlayback(frame.progress, 60 * elapsedSeconds);
frame = document.playbackFrame(progress); // No visible-prefix text allocation.
```

The host owns elapsed time, rate and pause state. `MarklinePlaybackViewport`
provides hosted horizontal offsets, so hidden code/table units do not consume
visible-character budgets. `sourceExtends(previous)` and
`playbackFrame(0, resumeSource: oldFrame.sourceEnd)` reuse the core's append
continuity. Source offsets are UTF-8 byte boundaries. Request `includeText: true`
only when needed; detached frame values remain valid after document disposal.
First preparation safely retains the document while its worker runs.

`MarklineView` can now drive this geometry directly:

```dart
MarklineView(
  key: ValueKey(messageId),
  document: publishedDocument,
  playbackEnabled: true,
  playbackPaused: paused,
  playbackRate: 60,
  playbackFinal: inputFinished,
  onPlaybackChanged: (frame, height) { /* business-owned scrolling */ },
  onPlaybackComplete: () { /* latest final publication is fully visible */ },
)
```

Keep the same key while appending one message. Use a new key for a new playback
session or a replay. Set `playbackFinal: false` while input may still arrive;
pause affects reveal, not source arrival/building. A prepared appended revision
waits for the current snapshot, then resumes from its UTF-8 source boundary.
Obsolete pending snapshots are released. Decoded-image reflow uses the visible
publication and preserves already-revealed source and minimum visible height.
The host still supplies documents at the actual available width.

A framework Ticker spends elapsed time, capped at 150 ms per tick; it stops for
pause, app background, disabled TickerMode and offscreen ancestor viewports.
The zero-height initial view bootstraps its first row. Fractional budget changes
that do not reveal another unit do not schedule a new picture. Index and native
background/foreground layers are prepared on the worker once per publication;
frame ticks do not parse, shape or rebuild paint resources.

The view exposes only the visible text prefix to accessibility while revealing;
child link/copy/scroll interactions return when that snapshot finishes. Code and
table backgrounds use native chrome clips while their foreground glyphs use the
source-derived mask, including horizontal content coordinates and fixed gutters.
The widget adds no bottom padding and does not own business auto-follow policy.
The example's Streaming input timer now feeds this playback path; its Play and
Pause/Resume controls exercise whole-document reveal too. Auto-follow is example
code, not an SDK scroll policy.

Four native-backed widget tests cover pause/resume, lifecycle and TickerMode,
nested viewport suspension, prefix buffering, detached ownership, future-text
semantics, independent code chrome and exact final pixels versus normal mode.
The full Flutter suite now has 21 passing tests. Native C/NAPI regression and
ArkTS/HAP builds remain independent checks. Android emulator checks capture a
nonempty intermediate frame, unchanged paused pixels and resumed final pixels
matching normal rendering. Two iPhone simulator system-UI tests also pass for streaming final-pixel
equality, horizontal code scrolling and deep-table search/return. HarmonyOS
view playback remains a separate, unverified gate. Rebuild all native libraries and adapters together for ABI 8.

The latest Android playback replay was also checked with fresh screenshot-based
coordinates, real ADB touches and captured frames. Legacy UIAutomator hierarchy
export still intermittently times out on this emulator; those failed script runs
are not counted as passing search/gesture checks. Direct playback verification
checks nonempty intermediate output, exact paused frames and resumed final pixels.

## Selection and copy

`document.resolveSelection(anchor, focus)` resolves a bounded word hit on a
worker. `mode: MarklineSelectionMode.grapheme` selects user-perceived characters;
`clampToContent: true` extends an established drag outside content bounds.
`document.selectAll()` selects all published visible content, including hosted
code/tables. `MarklineView` enables long-press selection, draggable handles and a
copy/select-all menu by default. Set `selectionEnabled: false` to opt out.

The detached result has `valid`, logical `text`, UTF-8 source offsets, visual
`fragments`, `backward`, and `start`/`end` caret positions. Each position includes
block identity, direction/affinity and custom-region identity/offset. Hosts must
convert scroll coordinates; they must not use source offsets as Dart indices.
Neither query changes shared gesture state. Results survive caller disposal;
the worker retains the document until it has copied the native result.

Native and Dart regressions cover mixed prose/table/code selection, reverse
drags, empty hits, invalid input, disposal and combining accents split across
fallback fonts. Five native-backed widget regressions cover the menu/clipboard message, hosted
scroll coordinates, cross-block drag and handle crossing, parent edge scrolling
and stale results after selection is disabled. The iPhone simulator verifies
actual long press, select-all and copy, with copied text checked separately
through `xcrun simctl pbpaste` on that dedicated simulator. The background
UI-test runner cannot reliably read another app's pasteboard directly.
The Android emulator smoke check also performs real long press, select-all and
copy-menu actions, checking changed word/table pixels and menu dismissal. It
reports OS clipboard payload verification separately as false; payload dispatch
is covered by the native-backed widget test. Run this isolated gate with:

```sh
python3 example/tool/android_ui_smoke.py --serial emulator-5554 \
  --output /tmp/markline-selection --require-images --selection-only
```

Use `--require-selection` with the full smoke test to exercise selection after
streaming, links, search and playback. Each gate records only what it executes.
The full API 33 arm64 emulator check passes with all those gates enabled:
streaming reaches identical whole-document pixels, code moves while its gutter
stays fixed, decoded images are visible, host links/native queries work, deep
search returns to the top, playback pauses/resumes, and selection still works
following those mode changes. This does not verify HarmonyOS/ArkUI or OS-level
Android clipboard payload access.



The view exposes `onSelectionChanged` and `selectionColor`. Selection clears on
publication replacement, loss of focus or a tap outside; incomplete glyph
playback disables selection. There is at most one in-flight native query and one
newest pending request. An older result cannot reappear after a document change
or disposal. Native source/caret coordinates remain unchanged; the view converts
hosted offsets for handles, while highlights live in the real scroll content.

Selection uses Flutter's `SelectionOverlay`, leader links and
`EdgeDraggingAutoScroller`; the small default handle/menu widgets require only
Widgets, not Material/Cupertino packages or a platform view. An ancestor Overlay
is required for handles and the menu. The example now uses the WidgetsApp route
navigator to provide it. Other drawing and link use remains possible without an
Overlay. Parent scroll physics remain authoritative; the SDK adds no bottom
padding. Arrow-key selection extension and broader accessibility actions remain parity gates.

### Hardware keyboard selection

With focus inside the document and selection enabled, Ctrl/Command+A selects
all published text, Ctrl/Command+C copies the current native selection, and
Escape clears it. These shortcuts are disabled while progressive playback is
revealing content. Clipboard data uses the same detached native text as the
touch menu. Arrow-key navigation/extension and screen-reader editing actions
remain separate parity work. The native-backed keyboard regression covers
Control and Command modifiers, Escape, and the exact clipboard payload.

### Native summaries

`await document.summarize(lineLimit: 3)` returns detached `MarklineSummary`
values: rendered text, clipping height, total visual line count and truncation.
Zero means unlimited; negative limits are rejected. The query retains its
publication and runs off the UI isolate, so disposal by the caller does not
invalidate a query already started. It uses the same core summary contract as
iOS/Android. The query itself does not clip rendering; `MarklineSummaryView` supplies
preview clipping, static accessibility and expand/collapse controls.

### Collapsed preview widget (initial integration)

`MarklineSummaryView(document: document, lineLimit: 3)` shows a clipped static
preview and a Show more/Show less footer. Collapsed content ignores pointer
interaction and exposes only the native summary text to accessibility. Expanding
restores the complete `MarklineView`, including selection and link callbacks.
Labels and expansion callbacks can be supplied by the host. Document/limit
changes reject stale summary query results. Summary geometry refreshes after
image decoding publishes a new native layout.
Native-backed widget regressions cover clipping height, preview semantics,
selection gating, expansion/collapse and decoded-image relayout. Target-runtime
verification remains a separate gate. HarmonyOS has summary presentation source and strict build checks, with actual ArkUI behavior still unverified.

`MarklineView.onSummaryChanged` optionally reports summaries after each prepared
layout, including resource relayout; `summaryLineLimit` chooses the visual-band
limit. Query work remains on a worker and stale publications are rejected. This
callback alone does not clip a `MarklineView`.

### Unified activation data API

`document.activationAt(point)` returns an owned `MarklineActivation` or null;
use document/content coordinates (including hosted scroll offsets).
`activationForTarget(id, origin: MarklineEventOrigin.accessibility)` supports
explicit targets. The event exposes detached target/parent, source byte range,
path, label/URL/task mark, origin and sequence/publication identity. Complete
against the currently displayed document with `completeActivation`, choosing
proceed, preventDefault or handled. Check the returned `shouldExecute` before
performing a host action. Completion never opens links or edits task source.
Dispose the event after use; metadata remains readable but completion after
disposal throws. Native events may outlive the originating document; completing
against a replacement returns stale. The native-backed test covers links,
images, tasks, explicit accessibility targets, all dispositions and disposal.
`MarklineView.onActivate` intercepts touch and accessibility activations;
`onDefaultAction` receives ready decisions. The view releases native events after
synchronous dispatch, while detached metadata remains readable. When no new
default handler is supplied, ready link decisions retain the existing `onLink`
behavior. Hosted touches use scrolled content coordinates, and existing native
link/hosted-scroll regressions remain green. Image, task and link semantics use
the unified API. Target-device screen-reader verification remains pending.

### Request-local layout styles

Pass `MarklineConfig(width: width, layoutStyle: MarklineLayoutStyle(...))` to
both `build` and `createStream`. Options include six heading font scales,
heading before/after spacing, paragraph spacing, code font scale, line numbers,
language/copy chrome and line wrapping. Heading arrays are copied into an
unmodifiable list. Native validation rejects invalid metrics. Styles are local
to the request and survive stream publications and decoded-image resource
rebuilds; ordinary builds retain defaults. The native-backed widget regression
checks geometry differences, configuration ownership, stream/full/rebuild parity
and visible code language/copy controls. Additional block metrics and color overrides are described below.

### Additional block metrics

Request-local layout style now also exposes table border width and cell insets,
quote rule width and content insets, code content insets, list left padding,
underline width/bottom-padding factor and strike-through width. Insets use
logical top/left/bottom/right units, are copied per request, and reject negative,
non-finite or oversized values. Flutter uses immutable `MarklineInsets` values;
HarmonyOS uses typed `LayoutInsets` with omitted sides retaining defaults.
Native-backed regressions include quote text position changes, table/code
fixtures and preservation through streams/resource rebuilds. Color overrides are described below.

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

### Business containers (declarative integration)

Declare `MarklineContainerDefinition(tag: 'business-card', key: 'trip',
markdown: businessMarkdown, chromeInsets: MarklineInsets(top: 100, bottom: 44))`
in `MarklineConfig.customContainers`. Business supplies Markdown explicitly;
the original HTML card body stays opaque to the engine. The same configuration
works for whole and streamed builds and survives resource relayout.

Supply `MarklineView.containerBuilder`, returning `MarklineContainerChrome`
with optional top/bottom/left/right widgets. Each slot is sized and clipped
outside the measured Markdown body, so it cannot paint or receive gestures over
engine text. Region/card keys preserve chrome identity. `document.containers`
exposes detached mounting geometry. Summary views forward the same builder.
A missing builder fails explicitly rather than silently dropping chrome.

The native-backed widget regression covers business control taps, body link
activation and long-press selection, cross-document-visible text, region identity
and stream/resource rebuild geometry. Live streams support declaration updates as described below. Arbitrary business
layout callbacks and full target-runtime coverage remain pending.

### Mixed business-card example

The example's Cards entry renders a horizontal three-image gallery, an engine
Markdown description and two business buttons in the same document, with text
before and after the card. Example business code extracts its own `<markdown>`
slot and passes a definition; no engine-side mask/extraction is involved.
`android_ui_smoke.py --container-only --output /tmp/card-check` exercises this
entry on an explicitly selected emulator. It checks business button callbacks,
body link activation, gallery pixel movement, long-press/full-selection pixels
outside both sides of the card and copy-menu dismissal. System clipboard payload
is not read by this Android UI check.

On the dedicated iOS 26.5 simulator, `RunnerTests/testBusinessCardChromeAndCrossCardSelection`
passes with the current native library: business buttons, body link, gallery pixel
movement and selection pixels before/after the card are checked through XCTest.
Host `simctl pbpaste` additionally confirms that the copied text contains both
outside paragraphs and the Markdown body, excluding business images/button labels.
Refresh local Pods with `cd ios && pod install --no-repo-update` after adding
native source files; an older generated Pods project omits the container file
and fails to link. HarmonyOS UI behavior and broader screen-reader coverage remain
unverified.

The current iOS integration also passes all six RunnerTests UI cases: card
interaction/selection, heading/literal-query highlights, host link callbacks,
long-press/select-all/copy, deep hosted-table search navigation, and streaming
final-pixel equality with decoded images and horizontal code scrolling. The
linked simulator framework exposes all 58 declared C ABI functions without
additional public C++ symbols. These checks do not cover summary/theme UI,
keyboard extension or VoiceOver editing, and are not timing/memory benchmarks.

### Updating business containers during streaming

`await stream.updateContainers(definitions)` replaces the complete declaration
list and returns an owned `MarklineStreamUpdate` for the current source. Pass
unchanged cards too. The call captures the list before queueing, uses the same
serialized worker path as append/replace/finish, and rebuilds the parsing/layout
baseline only for declaration changes. Regular appends retain normal reuse.

This updates business Markdown and reserved chrome dimensions without resetting
outer source, captured style or the stream. Existing documents keep their own
content/geometry. Dispose or publish the returned document as for append. Resource
rebuilds retain the declarations of that publication. A rejected update keeps the
previous declarations and permits subsequent operations; build failure may consume
a revision. Updating after finish is rejected. This is a fixed-inset protocol;
arbitrary foreign layout callbacks are not implemented yet.


The example includes `integration_test/container_stream_test.dart` to exercise
live declaration updates through the target ABI, retained old documents, view
replacement, body links, business controls and failed-update recovery. From the
example directory run:

```sh
flutter drive --driver test_driver/integration_test.dart --target integration_test/container_stream_test.dart -d emulator-5554 --no-dds
```

This target run passes on the API 33 ARM64 emulator with the isolated 37.3.10
emulator component: real C ABI calls, declaration updates, view reuse, width
relayout and clicks after relayout, retained old publications, failed-update
recovery and final/full-build parity. It also long-presses the body, selects all, copies through the real toolbar and verifies the system clipboard includes text before, inside and after the card. It is a functional test, not a performance
measurement. The local Flutter 3.50.3 `flutter test` host still fails its custom
Golden event-stream initialization without DDS, while its default DDS run stalls
before running the suite; the validated command above uses the official driver.
Android builds also require the declared lint-tool artifacts in the Gradle cache
or an available Maven connection. UI smoke checks
now record blocking Android ANR/crash dialog titles explicitly. A blocked system
UI must not be counted as an SDK rendering result. The card-only smoke does not
require an unrelated code block to enter the viewport before opening Cards.


### Relayout at a new width

`final resized = await document.relayoutToWidth(availableWidth);` returns a
separately owned publication on a worker. Bind it to `MarklineView` and dispose it
when no longer needed. Width accepts finite logical values in 1..32768. The source,
font options, captured style, business container declarations and current streaming
presentation boundary are retained. The previous document stays unchanged. Later
resource rebuilds of `resized` use its new width.

This method changes a published snapshot; an existing stream retains the width
with which it was created. The example's Reflow button toggles the current snapshot
between 320 and 240 logical units. Native and Flutter regressions verify narrow
layout/full-build agreement, images, business regions, caller disposal and held
stream suffixes. A focused iOS UI run additionally verifies the real width change,
body link callback and exact document pixels after returning to the original width.
That run executes one test; the existing six UI cases pass in a separate run.

### Publication geometry ownership

Container rectangles and tag/key/region strings are captured when each native
publication is created. Later image-size updates and stream appends may reuse
syntax nodes, but cannot change a retained document's container metadata.
Native, NAPI and Flutter regressions cover this case, including the first query
of an old document after a newer layout and disposal of the newer publication.
The metadata copy is proportional to the number of mounted business containers;
ordinary documents without container declarations skip the fragment scan.

### Android Release build

From `example`, use `flutter build apk --release --target-platform android-arm64`.
When changing from integration tests to Release, allow Flutter to refresh its
platform tooling: in Flutter 3.50.3, `--no-pub` also skips plugin-registrant
regeneration and can retain a Debug-only test registration. Keep `integration_test`
as a dev dependency; do not add it to production dependencies to mask that error.
Use a complete Flutter SDK, including its matching `font-subset` artifact.

The ARM64 example Release build passes Dart AOT, native optimized compilation and
packaging. The actual APK contains `libapp.so`, `libflutter.so`,
`libmarkline_ffi.so` and `libc++_shared.so`. Its native engine retains all 59 C ABI
exports, has no additional public C++ exports, and uses filename-only Android
runtime dependencies. The manifest is not debuggable. The example uses the
template's local debug signing configuration; this is a validation artifact,
not a production-signed distribution. APK size includes Flutter and the sample,
so it is not the SDK's incremental size. Runtime verification is separate from
these package checks, and no timing or memory claim follows from this build.

The ordinary ARM64 Release APK also passes actual API 33 emulator UI checks:
intermediate streaming, exact final-document pixels, decoded inline/table images,
link callbacks, document queries, fixed code gutters with horizontal scrolling,
deep-table search and return to the top, native glyph playback pause/resume with
exact final pixels, and long-press/select-all/copy-menu dispatch. This run does
not inspect the system clipboard payload; that is verified separately by the
Debug integration driver. Release native compilation uses the Android toolchain's
`RelWithDebInfo` flags (`-O2 -g -DNDEBUG`) followed by APK symbol stripping, while
Dart uses Release AOT. These are functional checks, not performance measurements.

The same ordinary Release APK also passes the Cards page checks: business buttons,
body-link dispatch, horizontal gallery pixels and select-all highlights spanning
text before and after the engine-owned card body.

### iOS Release build scope

`flutter build ios --release --no-codesign` passes for a generic ARM64 iOS target.
Inspection of the produced `MarklinePortable.framework` confirms all 59 C ABI
exports and no extra public C++ symbols. This proves device-architecture build
and packaging, not execution on an iPhone; simulator UI results above are separate.
No personal signing identity is configured for this check.

The example's Release app still embeds `integration_test.framework`: this SDK's
iOS plugin generation does not filter dev-only plugins, unlike its Android path.
`integration_test` is only an example dev dependency, not a dependency of the
Markline Flutter package. The current example artifact must not be presented as
a test-free production distribution. An independent production-only consumer build now passes without that framework; the evidence is recorded below.

### Independent consumer verification

A new Flutter host outside the repository was generated from the standard template.
Its only direct dependencies are Flutter and a local path to the public Markline
package; it has no dev dependencies or test plugin. The screen and licensed asset
fixtures were copied from the example and use only public `markline.dart` APIs.

Android ARM64 Release and unsigned ARM64 iOS Release both build successfully.
Both retain all 59 C ABI exports without extra public C++ symbols, and both actual
application notice bundles contain the complete generated portable license text.
The iOS host contains only App, Flutter, MarklinePortable and markline frameworks;
`integration_test.framework` is absent.

The independent Android Release host also passes emulator UI checks for streaming
final pixels, inline/table images, links, document queries, code horizontal scroll
and fixed gutters, search navigation, playback pause/resume, selection menus, and
business-card gallery/buttons/body-link/cross-card selection. The smoke helper's
`--package <application-id>` selects the host explicitly and records its ID in the
result. Copy-menu dispatch does not itself prove system clipboard contents.

The verified Flutter 3.50.3 host uses Gradle 9.5.0, AGP 9.3.1 and NDK 28.2.13676358.
Match the host's actual versions using `markline.agpVersion` and
`markline.ndkVersion` in its `android/gradle.properties`; the adapter defaults do
not override the host's Android toolchain. The source Pod integration above was
verified with CocoaPods 1.16.2 and Xcodeproj 1.27.0. An old parser that does not
recognize `XCLocalSwiftPackageReference` cannot open the new Xcode template.

### Packaged license texts

`LICENSE` is generated from the repository notices and the original component
license files. Flutter collects it into each consuming application's `NOTICES.Z`.
The independent Release APK and iOS app were unpacked to check the complete text,
not just the presence of a notice filename. Regenerate/check after vendor updates:

```sh
python3 scripts/generate_portable_licenses.py
python3 scripts/generate_portable_licenses.py --check
```

Run these from the repository root. The same generator maintains HarmonyOS's
package license and its namespaced runtime resource. The source list includes the
sample font notice as well as the native dependencies.

### Host selection menu actions

`MarklineView` accepts `selectionActions` and `onSelectionAction(identifier, text)`:

```dart
MarklineView(
  document: document,
  selectionActions: [
    MarklineSelectionAction(identifier: 'review', title: 'Review'),
  ],
  onSelectionAction: (identifier, selectedText) {
    // The selection and menu are already cleared; text is detached native text.
  },
)
```

Identifiers/titles must be nonempty and the `markline.` prefix is reserved.
The view captures the action list on bind/update; the first occurrence of each ID
wins. Copy, Select all and Cancel remain available. Long menus wrap within the
viewport. Callback errors go to `onError`. Actions removed from the current list,
old selection/publication callbacks and callbacks during an active drag/query
cannot act on a newer selection. A host action does not write the clipboard.
`MarklineSummaryView` forwards the same properties when expanded; the collapsed
preview does not permit selection.

The native-backed tests cover these rules and summary forwarding; all 42 Flutter
cases pass. The example's Review action is also exercised through real Android
Release UI and iOS simulator UI. The focused iOS run executes two cases: the new
host action and the existing copy menu. HarmonyOS's corresponding source/state
and strict HAR/HAP builds are separate evidence from target UI execution.

### Scheduled stream input and publication

`createStream` defaults to `MarklineStreamSchedulingPolicy.playbackBuffered`.
Input is accepted in order while a single worker builds publications. An input
future can resolve with `status == stale` and `document == null` when a newer
revision supersedes it; dispose only documents returned by published updates.
Do not await every append in the input producer if input must continue while
layout is running. Consume each result separately and await `finish()` after the
last input. Handle errors for both input and publication futures.

`stream.setBuildDemand(false)` buffers ordinary appends after the first
publication. Set it to true when playback needs a newer publication. Initial
publication, replacement, container declaration updates and finish bypass this
buffering. Connect `MarklineView.onBuildDemandChanged: stream.setBuildDemand`
while this stream owns the displayed publications. The example forwards this
callback through its current stream, so late frames cannot call a disposed
stream. Omitting the callback keeps demand enabled. `coalesced` uses the configured `coalescingInterval`
(default 80 ms), independently of build demand; `adaptive` follows the core's
ready decisions. Switching policy requires a new stream.

`updateContainers` is an ordered force-build barrier: it retains accepted source
and commits declarations only on successful publication. A failed declaration
update rejects its future without poisoning later input. `cancel`/`dispose`
invalidate pending delivery, settle queued results as stale and safely discard
an in-flight worker's document. Already returned documents remain owned by the
caller and readable after cancellation. Appending after finish/cancel rejects.

The latest native-backed Flutter run passes 54 tests, including blocked-input
merging, declaration barriers/failure recovery, timer wakeups and cancellation.
The focused iOS simulator test also passes final stream/full-document pixel
identity and horizontal code scrolling. These are functional gates, not latency
or memory measurements. Target libraries must include the new scheduling symbols
(72 C entry points; ABI version 8).

The view derives refill demand from the native weighted playback query and hosted
block viewport offsets. Paused/background/offscreen playback blocks ordinary
input; pending painting/publications also hold demand. Preparation and mounting
cost use the native adapters' decaying peak estimate (0.5 s initial lead, then
50 ms plus 1.5 times the observed preparation/mount cost). Querying this horizon
does not advance visible glyphs. Waiting for pending playback is excluded from
preparation samples. Callbacks dispatch only changed values after a frame;
background blocking dispatches immediately on the lifecycle event because no
further frame is guaranteed. Callback errors reach `onError`. Native-backed widget coverage checks pause,
automatic refill and finish bypass with actual streamed documents.

### Paragraph alignment

Use `MarklineConfig(width: 240, alignment: MarklineAlignment.center)` for whole
builds and streams. Natural (the default), left, right, center and justified map
directly to the shared core's alignment enum. Natural follows the paragraph's
first strong direction; `rightToLeft` separately selects RTL container defaults.
Justified retains the core's current limited expansion behavior.

The setting is captured with the build parameters and preserved by streaming,
container updates, image-resource rebuilds and `relayoutToWidth`. Native-backed
geometry tests check text/selection positions, centered/right edge offsets,
stream/full parity, changed-width parity and RTL-container independence.

This adds a field to `MarklineOptions`: rebuild all C libraries, FFI bindings and
Native API bridges together for the current ABI 8. Older libraries are rejected
before reading build options. The current C export count is 72.

### Programmatic selection

Create one `MarklineSelectionController` for a view lifecycle and pass it as
`MarklineView(selectionController: controller, document: document)`. The controller
provides `isAttached`, `selectedText`, `await selectAllText()` and
`clearSelection()`. All-selection uses the same C++ text/geometry, highlights,
handles and menu as touch/keyboard selection, including hosted tables/code and
business Markdown. This is view selection, not a separate document query.

`selectAllText()` returns true only when the native result has been applied.
Unbound/unprepared/disabled views and incomplete playback return false. Clear,
newer selection work, document replacement, controller replacement and unmount
settle superseded commands as false; late worker results cannot repaint the view.
An unbound controller returns empty selected text. After `dispose`, new commands
and text reads throw; a command already pending resolves false. The controller
owns no document and disposal clears/detaches selection without disposing the view.
Do not share it between simultaneously mounted views; use a fresh controller when
creating a new view lifecycle. Call commands from event/async handlers, not build.

`MarklineSummaryView` forwards the controller only to an interactive expanded
view; collapsed previews remain unbound. Expanding/collapsing and document
replacement clear old selection without binding the controller twice.
Native-backed widget tests cover commands, menus, cancellation, replacement,
unmount and summary transitions. The example's Select all and Clear buttons use
only this public API. The focused iOS simulator run passes both programmatic
select/clear (including exact restored heading/table pixels and link activation)
and the existing long-press/copy case.

The Android Release controller-button smoke test also passes: native selected
text reaches the host, heading/hosted-table highlights appear, and clearing
restores exact pixels and closes the menu. Its separate Cards regression passes
business buttons/link/gallery scrolling, cross-card selection, built-in copy and
Review dispatch. Neither check claims to read the system clipboard payload.

### Fixed-size custom attachments

Declare a business attachment before building the document:

```dart
final document = await engine.build(
  'An inline <badge id="offer" title="Offer"/> attachment.',
  config: const MarklineConfig(
    width: 320,
    customViews: [
      MarklineCustomViewDefinition(
        tag: 'badge', key: 'offer', width: 100, height: 24, depth: 4,
      ),
    ],
  ),
);
```

Pass `customViewBuilder` to `MarklineView` (or `MarklineSummaryView`) to return the
business widget for each `MarklineCustomView`. The host owns its content, actions
and semantics. The adapter mounts/clips it at the C++ rectangle, including table
horizontal offsets and playback masks. A missing builder for actual attachments
is an error. `document.customViews` returns detached metadata with immutable
attributes; do not derive layout from widget screenshots or measured text.

Dimensions are logical units: total height is `height + depth`, with `height`
above the text baseline. Definitions match source tag/id; an occurrence identifier
uniquely identifies each mounted leaf. Attributes follow the shared HTML policy,
so arbitrary `data-*` attributes are not a separate business transport. Definitions
are captured for stream creation, image-resource rebuilds and width relayout.
For width-dependent sizing, supply `measure` as described below.

The Attachments example uses a host-owned clickable badge inline and in a wide
table. Actual Android Release and iOS simulator UI checks verify callbacks,
horizontal table scrolling, width changes, final playback pixels and restored
interaction. Native/widget tests additionally cover immutable old publications,
source escaping and incomplete-tag suppression. The current ABI is 8 with 72 C
exports; all native binaries must be rebuilt together with these bindings.

To reproduce the focused iOS UI gate, run from `example/ios` with a bootable
simulator destination. Use the exact identifier from Xcode's test enumeration,
including `()`; some Xcode versions otherwise report success with zero tests:

```sh
xcodebuild test -workspace Runner.xcworkspace -scheme Runner \
  -destination 'platform=iOS Simulator,id=YOUR_SIMULATOR_ID' \
  '-only-testing:RunnerTests/RunnerTests/testCustomViewsMountScrollAndRelayout()' \
  -parallel-testing-enabled NO CODE_SIGNING_ALLOWED=NO
```

Check the executed-test count, not only `TEST SUCCEEDED`. The verified focused
run executed one test with zero failures; the existing streaming/final-pixel and
code-scroll regression passed separately on the same ABI 7 build.

### Constraint-aware custom attachment measurement

For attachments whose dimensions depend on available width or typography, set
`measure` instead of fixed dimensions:

```dart
MarklineCustomViewDefinition(
  tag: 'badge', key: 'offer',
  measure: (attributes, context) {
    final width = context.maxWidth > 0 && context.maxWidth < 100
        ? context.maxWidth : 100.0;
    return MarklineCustomViewSize(width, context.fontSize + 8, 4);
  },
)
```

`MarklineCustomViewMeasureContext` supplies min/max width/height and resolved
`fontFamily`, `fontSize`, `fontStyle`. A non-positive maximum is unconstrained,
including table intrinsic probes; later cell layout supplies its local width.
`height` is above the baseline, `depth` below it. Width and total height must be
positive, finite and at most 32768; individual height/depth must be nonnegative.
Attributes are detached and immutable. A supplied callback takes precedence over
fixed dimensions and survives stream creation, declaration/resource updates and
`relayoutToWidth`, even after the stream or original document has been disposed.

Sizing is synchronous on the isolate that submitted the configuration, through a
native listener; the background layout worker waits. Keep it pure and fast: no
widget access, async work, recursive builds, or waiting for another build. An
exception/invalid size fails that build; it does not hang the worker or publish
placeholder dimensions. Later valid builds can recover. Captured business state
must remain valid and sizing should be deterministic for the supplied inputs.
Native ownership closes the listener only after all retained definitions are gone.

The Attachments example now uses this callback. The 54-test Flutter suite covers
real width/font constraints, table sizing, old snapshot immutability, failures,
stream disposal and cancellation during a callback. Android Release and iOS
simulator UI checks pass with the callback actually enabled. Rebuild native
libraries for ABI 8 (72 exports); an ABI 7 library is rejected before struct reads.

Dispose every returned document and stream when finished. Retained native
measurement definitions keep their callbacks and captured business state alive
until the last owning publication/stream is released. These regression results
verify functionality and ownership, not callback latency or memory performance.

### Semantic activation verification

Wrapped links activate by published reading-node identity, not by a point in the
union of their line rectangles. Hosted table semantics use the same mapping after
horizontal scrolling. The active publication/input checks suppress activation
while a replacement document is still being prepared. Callback disposition and
native event release follow the existing activation path.

`example/integration_test/reading_activation_test.dart` runs real semantic actions
in the target app, including caller document disposal and a horizontally scrolled
table. It passes on Android/iOS simulators. Reproduce from `example`:

```sh
flutter drive --no-dds --driver=test_driver/integration_test.dart \
  --target=integration_test/reading_activation_test.dart -d YOUR_SIMULATOR_ID
```

The explicit `--no-dds` avoids an observed tool-side connection wait before the
isolate was resumed. The Android check was completed by the standard integration
driver attached directly to the already-running VM service; iOS passed the above
command. These checks verify Flutter semantic dispatch, not end-to-end
VoiceOver/TalkBack behavior. Use a native library containing the additive ABI 8
reading-node activation function (72 C exports).

### Portable stability regression

`integration_test/portable_stability_test.dart` runs the existing 20 render-corpus
sources plus four independent long-text batches, the large message and the
profile source. It compares whole/stream final text, layout height and exact
first/last viewport pixels on the actual Flutter Canvas. Images use a bundled
offline fixture, so this does not validate remote image servers or four-platform
visual parity. The test also covers chat resize/stop/clear/disposal and standalone
stream resize/pause/resume/reset.

From `example`:

```sh
MARKLINE_TEST_TIMEOUT_MINUTES=8 flutter drive --no-dds \
  --driver=test_driver/integration_test.dart \
  --target=integration_test/portable_stability_test.dart -d <simulator-id>
```

Set `MARKLINE_TEST_RESULT_FILE` to separate JSON output paths when using multiple
simulators. `--dart-define=MARKLINE_STABILITY_CHAT_ONLY=true` skips the long corpus
and runs only the chat and standalone-stream lifecycle checks. Both simulator
platforms pass these checks. These are functional results, not timing or memory
measurements. Regenerate assets after changing corpus sources; font subsets must
also cover any newly introduced characters.
