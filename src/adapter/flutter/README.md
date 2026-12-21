# Markline Flutter adapter (in progress)

The integration follows Onetex's direct Dart FFI approach. It does not embed the
iOS/Android Markline view. The shared C++ pipeline performs parsing and layout;
Flutter Canvas consumes native glyph paths and bitmap-color emoji. Hosted tables and
code blocks have horizontal scrolling, fixed line-number gutters and code copying.
Published reading nodes also supply Canvas text semantics, including headings and hosted code/table text. Inline and table images mount through Flutter ImageProvider with retry and native resource relayout. Custom-widget attachments remain pending. Selection uses the native resolver with Flutter handle overlays and a copy/select-all menu.

Implemented source: owned engine/document/stream wrappers, background construction,
UTF-8 byte spans, ordered streaming updates, native paint snapshots and explicit
disposal with native finalizers. Paint resources are prepared off the UI isolate;
decoded Canvas images stay alive until their drawing is replaced. Dart analysis and fifteen real native-library Flutter tests pass on the host.
The included iOS simulator runner also builds and displays the sample document.
The native ABI has separate host regression tests under `../common/tests`.

Build `../common` with CMake to obtain `libmarkline_ffi`. During host integration,
pass that library's absolute path as `libraryPath`. The Android arm64 example APK builds and runs on an API 33 emulator with Impeller/OpenGLES. iOS/macOS use the shared source target
`MarklinePortable.podspec` at the repository root. The iOS simulator runner builds
and runs; macOS target integration still needs verification. Progressive glyph playback and interaction widgets are not yet available.
`MarklineView(document: document)` paints at the document's existing layout width;
the host must rebuild when that width changes. It does not perform automatic relayout.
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

Register fonts covering the content and generated Markdown markers, including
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
document during preparation. Dart analysis is clean. Fifteen tests pass with Flutter 3.50.3 / Dart 3.14.3,
including real bitmap-color emoji (ZWJ family and flag), inline/table image pixels, resource relayout, retained decoding and retry.
Set `MARKLINE_TEST_COLOR_FONT` to a local supported bitmap-color font to include
the color test; an absent font produces an explicit skipped test. No system
font is distributed. The test image is optionally written to
`MARKLINE_TEST_ARTIFACTS`.

## Minimal example

`example/lib/main.dart` switches between whole-document and ordered streaming
builds. Its source-append demonstration uses elapsed time, not characters per
display frame; it does not yet implement the existing native progressive-glyph
playback. The example uses the repository's licensed Roboto font and English
content. Add Unicode fallback and emoji fonts for multilingual content.

The included iOS runner uses CocoaPods explicitly in project-local configuration.
From `example`, run `flutter pub get` and `flutter run -d <simulator-id>`.
It has been built and its document screen inspected on an iPhone simulator.
No personal signing Team is stored in the project.

For desktop manual loading, generate a host runner first and use
`--dart-define=MARKLINE_LIBRARY=/absolute/path/to/libmarkline_ffi.dylib`.
Android debug APK packaging and runtime smoke checks pass; release builds and full cross-platform parity remain pending.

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
reading label to avoid duplicate announcements. The example deliberately maps
its HTTP(S) semantic URLs to a bundled PNG, so its decoding/UI regression is
independent of external network availability. That does not test network I/O.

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

The current C ABI is version 5: native selection returns detached text, fragments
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
reveal-margin experiment did not resolve it and was removed. The Android
navigation APK builds; this entry's target interaction remains unverified while
its emulator package service is unavailable.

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
view playback remains a separate, unverified gate. Rebuild all native libraries and adapters together for ABI 5.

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
padding. Keyboard selection and broader accessibility actions remain parity gates.
