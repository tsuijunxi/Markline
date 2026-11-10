# Markline

[![CI](https://github.com/tsuijunxi/Markline/actions/workflows/ci.yml/badge.svg)](https://github.com/tsuijunxi/Markline/actions/workflows/ci.yml)

Current development version: `0.2.0`. The public API is in release-candidate
stabilization and follows semantic versioning from the first tagged release.

Markline is a cross-platform Markdown layout and rendering engine. A shared C++
core parses Markdown and embedded HTML, builds layout objects, and produces a
platform-neutral render plan. Native adapters paint that plan on iOS and
Android.

## Architecture

```text
Markdown / HTML
    -> semantic SyntaxNode tree
    -> SpecNode tree
    -> RenderNode / RenderTree
    -> ParagraphLayoutTransaction
    -> RenderPlan
    -> MarklineDocument
    -> iOS / Android renderer
```

`SpecNode` preserves semantic nesting. `RenderNode` owns measurable layout
structure and delegates mature paragraph shaping and line breaking to
`ParagraphLayoutTransaction`. `RenderPlan` is the single platform-neutral
drawing command stream consumed by `MarklineDocument`.

The shared text pipeline can integrate FriBidi, HarfBuzz, libunibreak,
utf8proc, and Tree-sitter without moving platform drawing code into the core.

## Runtime Behavior

- Streaming keeps the full-parse API and adds an incremental path. Stable block
  AST, `RenderNode`, and committed paragraph layout are reused; each accepted
  revision still publishes one complete immutable document snapshot.
- Intermediate streaming work is latest-only and adaptively coalesced. Calling
  `finish` always requests the final publication.
- Images use a bounded placeholder before their intrinsic size is known. A
  successful native image load publishes the real dimensions and relayouts only
  documents that reference that resource.
- Tables and code blocks keep their own horizontal viewport. Selection may
  remain inside a viewport during horizontal dragging or continue into the
  surrounding document when the gesture leaves it vertically.
- Hit testing, selection, accessibility, bidirectional text layout, and render
  commands are resolved by the shared C++ publication. Native adapters provide
  input gestures, scrolling, drawing primitives, fonts, images, and system UI.

Use `MarklineStyle` through `MarklineParam.layoutStyle` for per-document block
styles. `MarklineConfig.snapshot()` captures global defaults once; ordinary and
streaming builds retain their own style for later width relayouts.
Mounted views also expose asynchronous appearance updates for typography and
colors, with stale-result checks and explicit host rebuilding for custom views.
Text selection supports select-all, cancellation, host menu actions, and vertical
edge scrolling during long-document selection.
Code blocks support pinned line numbers, optional language/copy controls,
opt-in soft wrapping, and complete-body copying.
Screen-reader descriptions group logical paragraph text, retain link boundaries,
and expose headings, task state, whole-code copying, and image retry controls.
Published documents also expose ordered heading metadata and unique identifiers;
views can resolve anchors inside supported vertical scroll containers. See
the public heading APIs for anchor resolution; link routing remains host-owned.
Rendered-text search supports Unicode normalization and case folding, range
geometry, independent highlights, and guarded adoption of worker results.
Views also provide opt-in read-only summaries with expand/collapse controls,
published-layout line bands, display-height updates, and preview-only accessibility.
Full parsing and layout still occur when a summary is displayed.
Opt into `MarklinePlaybackView` for paced reveal without extra input builds.
It keeps the current layout and latest pending result, and reveals text, code
rows and table rows independently of parsing.

## Platforms

- iOS 12.0+
- Android API 21+
- C++14

## iOS

### Installation

Add Markline to the application's `Podfile` directly from GitHub. This does not
require a CocoaPods Specs release or a local source checkout:

```ruby
pod "Markline", :git => "https://github.com/tsuijunxi/Markline.git", :branch => "main"
```

Then run `pod install`. The example tracks the development branch; use a fixed
commit when reproducible builds are required.

For local development only, use a checkout instead of the Git dependency:

```ruby
pod "Markline", :path => "../Markline"
```

The local path is relative to the application's `Podfile`; adjust it to the
actual checkout location. Do not add both declarations for the same pod.

The default installation includes `Core`, `TextEngine`, and `Extension`.
`TextEngine` provides HarfBuzz/FriBidi shaping and bidi support, while
`Extension` provides the default SDWebImage-backed image downloader.
Applications with their own image pipeline can select `Core` and `TextEngine`
explicitly and register an `ImageDownloaderDelegate`.

### Usage

```objc
MarklineParam *param = [[MarklineParam alloc] init];
param.content = @"[Markline](https://github.com/tsuijunxi/Markline)";
param.maxWidth = CGRectGetWidth(self.view.bounds);
param.fontName = @"PingFangSC";
param.fontSize = 16.0;

MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
if (document) {
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    if (view) {
        view.frame = CGRectMake(0, 0, param.maxWidth, document.height);
        [self.view addSubview:view];
    }
}
```

The document retains a snapshot of its build parameters; the view reads it through
`initWithDocument:` without a second parameter argument. For large documents, build
`MarklineDocument` away from the main thread and mount the view on the main thread.

Register a custom image downloader when the host application owns image
loading, caching, authentication, or retry policy:

```objc
[MarklineEngine registerImageDownloader:imageDownloader];
```

Append streaming input from any queue. The completion is delivered on the main
queue, where a published snapshot can be applied atomically:

```objc
self.stream = [[MarklineStream alloc] initWithParam:param];
[self.stream appendChunk:chunk completion:^(MarklineStreamUpdate *update) {
    [self.marklineView applyStreamUpdate:update];
}];

[self.stream finishWithCompletion:^(MarklineStreamUpdate *update) {
    [self.marklineView applyStreamUpdate:update];
}];
```

### Example

The iOS demo uses CocoaPods static frameworks (`use_frameworks! :linkage => :static`),
including Markline and SDWebImage. Open `sample/ios/Markline.xcworkspace` after
installing the pods; no manual framework embedding is required.

The demo targets iOS 15.0+ for current Xcode SDKs; the SDK podspec still declares
iOS 12.0+ support. For a device build, choose your development team on the
`Markline_Example` app target. Pod resource bundles do not require a separate
signing team.

```sh
cd sample/ios
pod install
cd ../..
xcodebuild \
  -workspace sample/ios/Markline.xcworkspace \
  -scheme Markline-Example \
  -destination 'generic/platform=iOS Simulator' \
  build CODE_SIGNING_ALLOWED=NO
```

## Android

### Installation

Android currently uses source integration; no Maven coordinate is advertised.
From the host Android project's root directory, clone the SDK alongside it:

```sh
git clone https://github.com/tsuijunxi/Markline.git ../Markline
```

Include the SDK from the host project's `settings.gradle`:

```groovy
apply from: file("../Markline/attach.settings.gradle.kts")
```

`../Markline` is the checkout location relative to the host's settings file,
not a fixed installation path. Adjust it if the checkout lives elsewhere.
The attachment script resolves the library relative to its own location and
does not include the sample app.

Source integration requires the host build to provide the Android library,
Kotlin Android and Kotlin kapt plugins, plus the Google and Maven Central
repositories. The bundled build uses Android Gradle Plugin 3.5.3, Kotlin 1.4.32,
and JDK 11; compatibility with newer toolchains must be checked separately.

Then add the library to the application module:

```groovy
implementation project(":markline")
```

### Usage

Initialize Markline once from the application:

```kotlin
MarklineInitializer.init(application)
```

Build the document away from the UI thread for large documents:

```kotlin
val param = MarklineParam(
    "[Markline](https://github.com/tsuijunxi/Markline)",
    MLSize(screenWidth, TypedValue.COMPLEX_UNIT_PX),
    MLSize(16F, TypedValue.COMPLEX_UNIT_DIP)
)

val document = MarklineDocumentBuilder(param).use { it.build() }
```

Bind the completed document to a `MarklineView` on the UI thread:

```kotlin
val view = findViewById<MarklineView>(R.id.marklineView)
document?.let(view::bindMarklineDocument)
```

Documents passed to `bindMarklineDocument` remain owned by the caller and must be
closed when no longer needed. A successful `applyStreamUpdate` transfers the
published document to the view; call `view.release()` when disposing the view.

Register an `IImageLoader` when the document contains images:

```kotlin
MarklineEngine.registerImageLoader(imageLoader)
```

When the loader knows the decoded dimensions, report them through
`onLoadSuccess(width, height)`. Markline will preserve the aspect ratio and
relayout the affected document. The no-argument callback remains supported.
Loaders receive a measured request-local view, not the mounted image view.
Implement optional `IImageLoader.Cancellable` to clear cancelled requests;
stale and duplicate callbacks cannot replace the current image or its dimensions.

Register application fonts stored under `src/main/assets` before building an
document:

```kotlin
MarklineEngine.registerFont(
    family = "AppSans",
    regularAssetPath = "fonts/AppSans-Regular.ttf",
    semiBoldAssetPath = "fonts/AppSans-SemiBold.ttf",
    boldAssetPath = "fonts/AppSans-Bold.ttf"
)
```

Use `registerFontFaces` for TTC face indices, italic faces, script or locale
hints, a default sans face, or an emoji face.

For streaming content, apply only published updates. A successful call
transfers ownership of the update's document to the view:

```kotlin
val stream = MarklineStream(param)
stream.appendChunk(chunk) { update ->
    view.applyStreamUpdate(update)
}
stream.finish { update ->
    view.applyStreamUpdate(update)
}
```

Markline itself does not add storage or network permissions to the host
application. If the registered image loader uses the network, declare the
`INTERNET` permission in the application manifest.

### Example

Open `sample/android` with Android Studio. It is a complete Gradle project with
the `app` sample module and the `markline` library module. The library sources
remain in `src/adapter/android/markline`. To build from the command line:

```sh
cd sample/android
./gradlew :markline:assembleDebug :app:assembleDebug
```

The current Android project uses Android Gradle Plugin 3.5.3 and Kotlin 1.4.32.
Use JDK 11 with this toolchain.

The repository-root `./gradlew` and the former `src/adapter/android` entry point
also resolve to this sample build.

## Source Manifests

The files in `config/` are explicit source manifests shared by CocoaPods and
Android CMake. They keep production, platform, optional dependency, and test
support sources separated without broad source globs.

## Third-Party Code

Markline includes md4c, libunibreak, utf8proc, FriBidi, HarfBuzz, and
Tree-sitter components. See [NOTICE](NOTICE) and the license files alongside
the vendored sources.

## Project Policies

- [Changelog](CHANGELOG.md)
- [Contributing](CONTRIBUTING.md)
- [Release checklist](RELEASING.md)
- [Security](SECURITY.md)

## License

Markline is available under the MIT license. See [LICENSE](LICENSE).
