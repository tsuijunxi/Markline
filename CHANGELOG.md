# Changelog

All notable Markline changes are documented here.

## 0.2.0 - Unreleased

### Integration updates

- Added source-integrated Flutter and HarmonyOS adapters backed by the shared C++
  engine and C ABI. Their READMEs record platform coverage, host verification,
  packaging and remaining runtime limits; registry publication remains separate.
- Added opt-in worker-side stream playback preparation with `preparesPlayback`
  on iOS and Android. Existing initializers keep this disabled by default;
  progressive native samples enable it before delivering UI callbacks.
- Reduced playback construction work through compact geometry sorting, immutable
  stable-prefix row sharing and layout-owned text structure metadata shared with
  selection. Invalidated source, layout or resource inputs rebuild normally.
- Added opt-in native loading dots and glyph text fading. Playback completion
  includes enabled fades; input completion remains independent.
- Extended CI with Linux/macOS C ABI and HarmonyOS Native API host checks, plus
  Flutter analysis and native-backed package tests on macOS. Release metadata
  now also checks Flutter and portable CocoaPods version ownership.
- Corrected the narrow-line tab carry path to wrap before an overflowing tab and
  recalculate its stop on the new line. Updated late-style regression assertions
  to verify all styled text rather than require a particular fragment grouping.

- Clipped Android overflow layers, including scrollbars and native attachments,
  away from fixed headers and line numbers, and prevented removed code-copy
  buttons from acting on a replacement publication. Regression tests now restore
  the system font catalog after fixture installation and use layout precision
  tolerances for custom attachment dimensions.

### Changed

- Streams now default to PlaybackBuffered scheduling on iOS and Android. Paced
  samples connect playback demand so buffered input can coalesce while content
  is still revealing. First content, replacement and finish bypass demand;
  consumers without feedback continue building normally. Adaptive remains an
  explicit option.

- Streaming defers unfinished reference-definition lines until newline or finish,
  preventing earlier reference images from loading a partial destination URL.

- Formula delimiters are now opt-in through `MarklineParam.enableMath` on both
  platforms. Default parsing preserves Markdown punctuation escapes; parameter
  copies and streaming sessions retain the explicit choice. Formula layout
  remains text fallback.
- Corrected strikethrough flanking next to Latin/CJK words and inner whitespace,
  with explicit escape, code and paragraph-boundary regressions.

- Android CI now runs Debug/Release unit tests, validates diagnostic isolation
  in packaged AARs/APKs, and includes sample QA chat playback, 20-document
  WebView comparison and two-round streaming regressions.
  Build and instrumentation scripts retain local logs and test reports on failure.
- Paced code/table playback advances by text cluster and skips horizontally
  invisible text without spending reveal time. Documentation now reflects this
  behavior instead of the former row-based playback.

- Android now recommends `MarklineEngine.init(application)` for complete setup and
  `MarklineView.adoptDocument(document)` to transfer a newly built document to its
  view. Accepted documents close on replacement/release; rejected documents remain
  caller-owned. Successful `applyStreamUpdate` also transfers ownership. Removed the
  former public borrowing bind and `MarklineInitializer`; use `document.retain()`
  when separate views need independently closeable references to prepared content.
- Android native-handle construction, overflow painting, raw hit maps, accessibility
  identity plumbing and scheduling/handle diagnostics are now internal Kotlin APIs.
  Removed the public standalone builder, generator registration, low-level
  full-document painting and attachment wrapper access APIs. Custom tags are
  configured only through `MarklineParam.customViews`; document construction and
  platform mounting remain internal. `MarklinePlaybackView.adoptDocument` now uses
  the same ownership rules as the ordinary view, replacing its borrowing bind.

- Separated iOS/Android stream profile conversion from session lifecycle code.
  Release updates reuse an empty metrics map and Android skips its detailed-metrics
  JNI call. Font-cache diagnostic counters now have independent Debug-only storage;
  cache limits, font generations and scheduling profiles keep their existing behavior.

- Isolated debug trace formatting and metric export from rendering/streaming code,
  with compile-time no-ops when disabled. Android JNI debug/info logs are Debug-only;
  runtime scheduling durations and failure reporting remain available in Release.

- Streaming paragraphs and reference labels now display their current parse;
  late definitions update earlier links without holding all following content.
  Incomplete inline destinations (including HTML image tags), trailing reference
  definitions and incomplete table rows retain display boundaries. Code bodies
  can publish a growing tail line while possible fence markers wait.
  Multiline inline HTML callbacks are assembled
  before parsing attributes, preserving image sources and original source ranges.
- The iOS QA chat sample now uses progressive playback, sizes rows to revealed
  height, follows the bottom smoothly, and waits for playback before the next turn.
  Row insertion and height updates are coordinated to avoid delayed offset resets.

### Added

- Added matching iOS/Android QA chat samples with shared fixtures, reusable rows,
  background document builds, streamed answers, stop/retry/reset controls and
  scroll anchoring, plus lifecycle regressions.

- Recorded bundled dependency versions, upstream references and MD4C's local patch.

- Added an asynchronous image and an inline native status badge to both streaming demos.

- Added detailed stream build metrics for paragraph projection, node/interaction indexes,
  plan generation, validation, freezing and overflow splitting, plus a reproducible `--stages` benchmark.

- Added optional `MarklinePlaybackView` containers with current/latest-pending
  ownership, a 50ms clock, cached shared geometry, reveal height, pause/show-all,
  and final-display completion. Animation steps do not reparse or relayout.
- Added worker-thread `preparePlayback` and iOS `MarklineView.bindDocument:`
  for replacement without discarding delegates or view configuration.
- Added opt-in whole-document summaries with shared indivisible vertical bands,
  expand/collapse controls, display-height callbacks, and preview-only accessibility.
  Collapsed previews intercept rich-content actions; full document building and
  native resource mounting remain unchanged.
- Added rendered-text search with Unicode canonical normalization/case folding,
  source/cluster geometry, independent highlights, and guarded worker-result adoption.
  Queries preserve active selection and exclude link metadata, code fences and gutters.
- Added shared published heading metadata, Unicode-aware unique anchor identifiers,
  and current-document anchor scrolling for iOS UIScrollView and Android
  ScrollView/NestedScrollView. Hosts retain outline UI and fragment-link routing.
- Added logical accessibility reading groups, heading and task-state metadata,
  whole-code reading/copying, and single-entry native copy/retry controls.
  Publication-aware identities reject stale platform-node actions; Android uses
  typed accessibility actions instead of the legacy action bitmask API.
- Added isolated image request receivers, loading/retry presentation, optional
  loader cancellation, and generation/terminal-state checks on both platforms.
  Unmounted or replaced images cannot publish stale pixels or intrinsic sizes.
  Real SDWebImage and Glide adapter integration tests complement lifecycle regressions.
- Added opt-in code-block soft wrapping through the existing paragraph shaping
  and line-breaking pipeline, preserving logical line numbers, syntax colors,
  source mappings, and complete-code copying. Horizontal scrolling remains the default.
- Added shared fixed-column paint plans for pinned code line numbers, optional
  language/copy headers, published code-body metadata, and complete-code copying
  on both platforms. Selection and accessibility projection exclude fixed UI.
- Added rendered-text select-all, public selection cancellation and selected text,
  host-defined menu actions, and vertical edge scrolling through parent scroll
  containers. iOS selection menus stay within the visible viewport and magnifier
  captures are bounded to the pointer region.
- Added asynchronous view appearance updates for typography and colors, sharing
  width-relayout ownership and generation checks. Pending appearance survives
  width changes; stale, dropped, and duplicate completions cannot replace the
  current document. Android custom handlers receive a parameter-aware overload.
- Added per-document `MarklineStyle`, atomic global-style snapshots, and style
  preservation across ordinary builds, streaming updates, and width relayouts.
- Exposed a copied iOS document parameter snapshot and preserved embedded NUL
  source lengths while binding stream results and relayout requests.
- Added a shared `SpecNode -> RenderNode -> RenderTree -> RenderPlan` pipeline
  for iOS and Android.
- Added HarfBuzz shaping, FriBidi visual ordering, font fallback, selection,
  hit testing, accessibility, tables, code highlighting, and horizontal overflow
  support.
- Added incremental streaming with stable block AST and RenderNode reuse while
  preserving the full-parse path.
- Added release and packaging checks for CocoaPods source manifests and Android
  AAR public API contents.
- Added reproducible iOS, Android package, and Android instrumentation CI, plus
  release metadata and third-party license validation.

### Changed

- Applied paragraph spacing after tables and code blocks, merging it with heading
  margins while keeping the gap outside block backgrounds and scroll viewports.

- Moved Markline-owned library wrappers to `utils/adapters` and renamed their
  internal namespace to `md::adapters`.

- Upgraded MD4C to 0.6.0 while preserving source-range callbacks and math parsing.
  Newly available upstream extensions remain disabled until Markline supports them.

- Unified block container naming across core render plans, iOS/Android views, JNI,
  selection/accessibility identifiers, and build metrics. `BlockContainerView` replaces
  the internal viewport view; public container descriptors and identifier fields now
  use `BlockContainer` / `blockContainer` names.

- Validate the frozen render plan once at document commit and return rejection
  reasons to the builder without a preliminary full-plan validation.
- Reuse one current accessibility projection when populating an Android node;
  hit testing no longer allocates a reversed entry list.

- Removed the unused accessibility semantic-role string and unconsumed diagnostic
  strings from Android glyph paint results. Glyph outline extraction now returns
  `AndroidGlyphOutline` directly, retaining the existing status and fallback behavior.

- Android overflow kinds, accessibility roles/actions and query statuses now use
  enums instead of strings. JNI transfers fixed numeric enum values; event bridges
  no longer look up enum constants by name or depend on Kotlin ordinals.
  The accessibility action callback accepts `MarklineAccessibilityAction`;
  `getAreaInfo()` returns enum-valued `role`/`defaultActionStatus` and drops `type`.
- Removed six unused enum-to-string mappings and the unused JNI string-array writer.

- Shrink inline images to the paragraph's available width without upscaling, and
  mount native attachments at their published layout size on both platforms.
  Nested quotes and lists no longer overflow because of document-wide image sizing.

- Preserved alpha in platform color factories and passed Android ARGB values through
  an integer JNI method instead of float coordinates. Fixed normalized RGBA conversion.
- Removed unused code-block Spec subtrees, UTF-8/wide-string round trips, temporary
  Android drawing-command wrappers, and unused internal fields and methods.

- iOS `MarklineView` now initializes with `initWithDocument:` and reads the document's
  captured parameter snapshot instead of accepting a separate parameter argument.

- Sample menus now retain only extended syntax, the production gallery and streaming;
  removed the basic syntax, embedded HTML, dedicated code and table-overflow entries.

- Streaming demo images now match their source aspect ratio; native badges report
  their text baseline, and Android mounts attachments at ascent plus descent.

- Android main-plan painting now validates the content view width instead of the
  enclosing canvas width; JNI preserves fractional logical widths during builds.

- Avoided inheriting whole syntax-highlight run lists only to discard them during
  transaction-fragment assembly. Ordinary and explicit run inheritance remains unchanged.
- Reused the isolated publication plan as the main plan when no block container placements
  exist; overflow split queries return null in that case. Kept caller-plan isolation.

- Shared immutable paragraph projection templates and glyph payloads for structurally
  retained paragraphs at unchanged absolute positions. Moves and relayouts rebuild;
  published trees are never mutated to populate the cache. Added per-build reuse counters.

- Grouped overflow commands once per publication rather than rescanning the full command list for every host.

- Code-block line numbers are always pinned when visible. Removed the optional
  scrolling-number mode from C++, iOS and Android styles, including its narrow-width fallback.

- Resolved iOS generic `monospace` to Menlo, keeping code painting consistent
  with code-width measurement instead of CoreText's unknown-name fallback.
  Shared code measurement now requests generic `monospace`, avoiding an
  unrecognized Menlo family on Android.
- Preserved zero-advance combining marks and avoided link-title whitespace in
  shared selection/search text mapping. Unicode normalization now preserves embedded NUL bytes.
- Corrected populated code-block descent so ascent plus descent matches the
  measured height, including padding and optional header space.
- Compare platform colors by value when calculating paint damage, preserving
  incremental drawing for independently constructed but visually equal styles.
- Bound Android stream document parameters to the published document's source,
  rather than the session's potentially newer accumulated input.
- Freeze Android stream custom-tag registration at the first input request.
- Contain reuse-baseline commit failures without rolling back accepted documents;
  retain the previous consistent baseline and report the failure to the host.
- Replaced post-construction `SpecNode::applyProperties()` calls with
  constructor metadata initialized by `RenderNode`. Same-node decorators
  forward metadata before construction; ordinary children retain their own
  metadata. C++ SpecNode overrides must adopt the metadata parameter;
  public iOS and Android document-building APIs are unchanged.
- Renamed `LayoutSnapshot` to `RenderSnapshot`, including `renderSnapshot()`
  and the plan's `sourceRenderSnapshot` reference; snapshot responsibilities
  and ownership remain unchanged.
- Renamed document-result APIs from `Icon` to `Document` on both platforms,
  including builders, view binding, stream updates, and native handle telemetry.
  This is a source-breaking rename; no legacy aliases are retained.
- Removed the legacy Box renderer and compatibility layout paths.
- Moved concrete layout and painting orchestration into the shared C++ core;
  platform adapters now provide font, canvas, resource, event, and lifecycle
  implementations.
- Hardened malformed Markdown, incomplete streaming ASTs, invalid public layout
  metrics, stale stream updates, and native object ownership.
- Made diagnostic performance logging opt-in through
  `MARKLINE_ENABLE_DIAGNOSTIC_LOGS`.

### Supported MVP Surface

- Headings, paragraphs, emphasis, links, images, block quotes, lists and tasks,
  horizontal rules, tables, fenced code blocks, inline HTML, superscript and
  subscript.
- Link and task interaction events, word-aware selection, mixed LTR/RTL text,
  accessibility, and horizontally scrollable tables and code blocks.
- Full-document and incremental streaming render entry points.

### Known Issues

- The iOS sample can emit warnings from vendored or CocoaPods dependencies such
  as md4c, libunibreak, and SDWebImage.
- The Android sample still uses an older Gradle/Android Gradle Plugin stack and
  should be run with JDK 11.
- Registry publication is not part of the repository yet; use source checkout
  integration until tagged packages are available.

## 0.1.0 - Initial Open-Source Baseline

### Added

- Shared C/C++ Markdown parsing and layout core.
- iOS Objective-C rendering adapter and sample project.
- Android Kotlin/JNI rendering adapter and sample project.
- Basic Markdown nodes, HTML tag handling, images, links, tables, custom views, and native rendering integration.
