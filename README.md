# Markline

[![CI](https://github.com/tsuijunxi/Markline/actions/workflows/ci.yml/badge.svg)](https://github.com/tsuijunxi/Markline/actions/workflows/ci.yml)

Markline is a dynamic, cross-platform, and embeddable Markdown rendering library for displaying rich text, including streaming responses. Its shared C++ core handles Markdown parsing, text layout, streaming updates, search, hit testing, and text selection while its platform adapters provide fonts, drawing, native views, and user interaction. The library can be embedded in applications on various platforms (iOS, Android, Flutter, Windows, Linux...). As far, we have implemented the interface declared in base/platform for iOS and Android. The support for the other platforms such as Flutter、Windows、Linux is under planning.

[iOS](#ios-quick-start) | [Android](#android-quick-start) |
[Samples](#run-the-samples) | [Architecture](#architecture)

## Features

| Area | Support |
| --- | --- |
| Markdown | Headings, paragraphs, emphasis, links, images, quotes, nested lists, task lists, tables, and fenced code blocks |
| Text layout | Font fallback, bidirectional text, shaping, and Unicode-aware line breaking |
| Streaming | Incremental parsing with stable-block reuse; optional paced reveal through `MarklinePlaybackView` |
| Code and tables | Horizontal scrolling; pinned code line numbers, syntax highlighting, copy controls, and optional code wrapping |
| Interaction | Links, text selection and copying, rendered-text search, and heading navigation |
| Native content | Asynchronous images and host-defined inline views |
| Presentation | Per-document styles, asynchronous appearance updates, and expandable summaries |
| Accessibility | Paragraph reading, links, headings, task state, code copying, and image retry actions |

### Boundaries

- Embedded HTML supports a limited set of tags and registered custom tags.
  Browser HTML/CSS layout and JavaScript execution are outside the engine's scope.
- Mathematical notation and footnotes do not currently have dedicated layout;
  unsupported syntax uses text fallback.
- Streaming can reparse an unfinished tail or fall back to a full parse when
  later input changes earlier semantics, such as reference-link definitions.
  Each accepted update contains a complete document.
- Paced reveal presents an already-built document. Text advances by text cluster,
  code and tables by row, and images and custom views as whole attachments.
  Pausing playback does not pause input or construction.
- Collapsed summaries still build the full document; they do not provide partial
  parsing or layout.
- Layout logic is shared, but system fonts and rasterization can differ between
  platforms. Link routing and native-view behavior remain host-controlled.

## Requirements

| Component | Requirement |
| --- | --- |
| iOS SDK | iOS 12.0+; the sample app targets iOS 15.0+ |
| Android SDK | API 21+ |
| Shared core | C++14 |
| Bundled Android build | JDK 11, Gradle 6.1.1, Android Gradle Plugin 3.5.3, Kotlin 1.4.32 |

## Article

### EN

1. [How Markline Works (1): Design Goals and Architecture](https://tsuijunxi.github.io/en/markline-principles/architecture/)
2. [How Markline Works (2): Syntax Tree](https://tsuijunxi.github.io/en/markline-principles/semantic-tree/)
3. [How Markline Works (3): Render Objects and Block Layout](https://tsuijunxi.github.io/en/markline-principles/render-object/)
4. [How Markline Works (4): Cross-Platform Text Layout](https://tsuijunxi.github.io/en/markline-principles/text-layout/)
5. [How Markline Works (5): Render Plans and Platform Integration](https://tsuijunxi.github.io/en/markline-principles/painting/)
6. [How Markline Works (6): Hit Testing and Interaction](https://tsuijunxi.github.io/en/markline-principles/interaction/)
7. [How Markline Works (7): Streaming Rendering](https://tsuijunxi.github.io/en/markline-principles/streaming/)

### CN

1. [Markline 原理（一）：设计目标与整体架构](https://tsuijunxi.github.io/markline-principles/architecture/)
2. [Markline 原理（二）：语法树](https://tsuijunxi.github.io/markline-principles/semantic-tree/)
3. [Markline 原理（三）：布局对象与块级排版](https://tsuijunxi.github.io/markline-principles/render-object/)
4. [Markline 原理（四）：跨平台文本排版系统](https://tsuijunxi.github.io/markline-principles/text-layout/)
5. [Markline 原理（五）：绘制计划与平台适配](https://tsuijunxi.github.io/markline-principles/painting/)
6. [Markline 原理（六）：事件交互](https://tsuijunxi.github.io/markline-principles/interaction/)
7. [Markline 原理（七）：流式渲染](https://tsuijunxi.github.io/markline-principles/streaming/)

## iOS Quick Start

### Install

Add Markline to your application's `Podfile`, then run `pod install`:

```ruby
pod "Markline", :git => "https://github.com/tsuijunxi/Markline.git", :branch => "main"
```

The default subspecs are `Core`, `TextEngine`, and `Extension`. They include the
shared text pipeline and the SDWebImage-backed image downloader. Applications
with their own image pipeline can select `Core` and `TextEngine` and register an
`ImageDownloaderDelegate` before building:

```objc
[MarklineEngine registerImageDownloader:imageDownloader];
```

### Build and Display

Import `<Markline/Markline.h> `In a view controller, keep the mounted view in a
strong `MarklineView *marklineView` property. Call this method on main after the
container has its final width:

```objc
- (void)renderMarkdown:(NSString *)markdown {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = markdown;
    param.maxWidth = CGRectGetWidth(self.view.bounds);
    param.fontSize = 16.0;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        dispatch_async(dispatch_get_main_queue(), ^{
            MarklineView *view = [[MarklineView alloc] initWithDocument:document];
            view.frame = CGRectMake(0, 0, document.width, document.height);
            [self.view addSubview:view];
        });
    });
}
```

`buildDocumentWithParam:` runs synchronously on its calling thread. Create and
mount UIKit views on main. The document retains its build parameters, so the view
needs only `initWithDocument:`. Documents and views are managed by ARC.
This example shows a single build; hosts issuing overlapping requests should
discard results for superseded requests.

### Stream Input

Keep a strong `MarklineStream *stream` property. Reuse the same stream for all
chunks of one response; completion callbacks run on main:

```objc
MarklineParam *param = [[MarklineParam alloc] init];
param.maxWidth = CGRectGetWidth(self.marklineView.bounds);
param.fontSize = 16.0;
self.stream = [[MarklineStream alloc] initWithParam:param];
__weak typeof(self) weakSelf = self;
[self.stream appendChunk:chunk completion:^(MarklineStreamUpdate *update) {
    if (update.isPublished) [weakSelf.marklineView applyStreamUpdate:update];
}];
```

When the response ends, request the final update:

```objc
[self.stream finishWithCompletion:^(MarklineStreamUpdate *update) {
    if (update.isPublished) [weakSelf.marklineView applyStreamUpdate:update];
}];
```

When discarding the response or leaving its screen, cancel the stream and release
the host's references:

```objc
[self.stream cancel];
self.stream = nil;
[self.marklineView removeFromSuperview];
self.marklineView = nil;
```

`finishWithCompletion:` ends input and requests a final build. Cancellation
invalidates pending updates without synchronously interrupting an in-flight build.
For paced reveal, use `MarklinePlaybackView`; the samples show playback controls
and how to update the host layout through `displayHeight`.

## Android Quick Start

### Install

Android uses source integration. From your host project's root directory:

```sh
git clone https://github.com/tsuijunxi/Markline.git ../Markline
```

In the host's `settings.gradle`:

```groovy
apply from: file("../Markline/attach.settings.gradle.kts")
```

In the application module's `dependencies` block:

```groovy
implementation project(":markline")
```

Adjust `../Markline` to the checkout location. The attachment script includes only
the library, not the sample app. The host must provide the Android library,
Kotlin Android, and Kotlin kapt plugins, and the Google and Maven Central
repositories. See the bundled toolchain in [Requirements](#requirements);
compatibility with newer toolchains must be checked separately.

### Build, Display, and Release

Initialize once in `Application.onCreate()`:

```kotlin
MarklineInitializer.init(this)
```

The following Activity code assumes a `MarklineView` with ID `marklineView` in
the content layout. Build after its width is available, then bind on main:

```kotlin
private val buildExecutor = Executors.newSingleThreadExecutor()
private var disposed = false
private var document: MarklineDocument? = null
private var stream: MarklineStream? = null
private lateinit var markdownView: MarklineView

// Call on main after setContentView(...).
private fun displayMarkdown(markdown: String) {
    markdownView = findViewById(R.id.marklineView)
    markdownView.post {
        if (disposed) return@post
        val param = MarklineParam(
            markdown,
            MLSize(markdownView.width.toFloat(), TypedValue.COMPLEX_UNIT_PX),
            MLSize(16F, TypedValue.COMPLEX_UNIT_SP)
        )
        buildExecutor.execute {
            val built = MarklineEngine.buildDocument(param) ?: return@execute
            runOnUiThread {
                if (disposed) {
                    built.close()
                } else {
                    markdownView.bindMarklineDocument(built)
                    document?.close()
                    document = built
                }
            }
        }
    }
}

override fun onDestroy() {
    disposed = true
    stream?.close()
    if (::markdownView.isInitialized) markdownView.release()
    document?.close()
    buildExecutor.shutdown()
    super.onDestroy()
}
```

Import `java.util.concurrent.Executors`, `android.util.TypedValue`, and the
Markline types from `com.tsuijunxi.markline.api`. This is a single-request example;
hosts issuing repeated requests should also reject superseded results.

`buildDocument` runs synchronously on its calling thread. A document bound with
`bindMarklineDocument` stays owned by the caller. Release the view before closing
that document. If a build finishes after the screen is disposed, close its unused
result as shown above.

### Custom Native Views

Register tag callbacks through `MarklineParam.customViews`, for example
`customViews = mapOf("badge" to CustomViewParam(layoutFunc, renderFunc))`.
`layoutFunc` runs on the build thread and returns `CustomViewSize` in dp:
width, height above the baseline, and depth below it. `renderFunc` receives the
normalized dimensions and creates an unattached Android View on main when needed.
The document retains these callbacks for streaming and background width or
appearance rebuilds. The legacy `registerViewGenerator()` API remains supported;
its attachments still require a host relayout handler.

### Stream Input

Create one stream for a response and append its incoming chunks. Callbacks run on
main. The view takes ownership only when it accepts an update:

```kotlin
val param = MarklineParam(
    "",
    MLSize(markdownView.width.toFloat(), TypedValue.COMPLEX_UNIT_PX),
    MLSize(16F, TypedValue.COMPLEX_UNIT_SP)
)
stream = MarklineStream(param)
stream?.appendChunk(chunk) { update ->
    if (disposed || !markdownView.applyStreamUpdate(update)) update.document?.close()
}
```

Request the final update when input ends:

```kotlin
stream?.finish { update ->
    if (disposed || !markdownView.applyStreamUpdate(update)) update.document?.close()
}
```

`finish()` ends input; it does not release the stream. Keep the `close()` and
`release()` calls in the screen's cleanup path, as in the Activity example.
Use `MarklinePlaybackView` instead of `MarklineView` when paced reveal is desired.

### Images and Fonts

Register an `IImageLoader` before building documents that contain images:

```kotlin
MarklineEngine.registerImageLoader(imageLoader)
```

Report decoded dimensions through `onLoadSuccess(width, height)` so affected
documents can relayout with the correct aspect ratio. The no-argument callback
remains supported. Loaders receive a request-local measured view; use
`IImageLoader.Cancellable` to clear cancelled requests. Network loaders need the
host application to declare `INTERNET` permission.

Register bundled fonts before building, then select the family in
`MarklineParam.fontName`:

```kotlin
MarklineEngine.registerFont(
    family = "AppSans",
    regularAssetPath = "fonts/AppSans-Regular.ttf",
    semiBoldAssetPath = "fonts/AppSans-SemiBold.ttf",
    boldAssetPath = "fonts/AppSans-Bold.ttf"
)
```

Paths are relative to `src/main/assets`. Use `registerFontFaces` for italic faces,
TTC face indices, and script, locale, or emoji font metadata.

## Run the Samples

Open `sample/ios/Markline.xcworkspace` after `pod install`, or open
`sample/android` in Android Studio. Both apps include **Markline QA 聊天**, a
local conversation demo with reusable message rows, streaming answers, stop,
retry and reset controls. See [the chat scenario guide](sample/CHAT_DEMO.md).

## Architecture

```text
Markdown + build parameters
    -> SyntaxNode: parsed structure and source ranges
    -> SpecNode: layout construction and style configuration
    -> RenderNode: measurement and layout
         ParagraphLayoutTransaction: text shaping and line breaking
    -> RenderTree / RenderSnapshot: published geometry and interaction data
    -> RenderPlan: platform-neutral drawing commands
    -> MarklineDocument: document exposed to the host application
    -> iOS / Android views and drawing backends
```

Paragraph layout runs during RenderNode measurement/layout, before the render
snapshot is produced. A published document bundles the tree, render plan, source
text, and related query data. Drawing and hit testing use that same result.

Streaming reuses eligible syntax blocks, RenderNodes, and paragraph results while
building the next document. Views accept complete results; paced reveal is a
separate presentation step and does not rebuild the input for every displayed
character. Per-document styles use `MarklineParam.layoutStyle`; global defaults
can be captured through `MarklineConfig.snapshot()`.

## Contributing

Build and test instructions are in [CONTRIBUTING](CONTRIBUTING.md).
See also the [changelog](CHANGELOG.md), [release checklist](RELEASING.md), and
[security policy](SECURITY.md).

## License

Vendored source versions are listed in [the dependency inventory](src/base/thirdparty/VERSIONS.md).

Markline is available under the [MIT license](LICENSE). It includes md4c,
libunibreak, utf8proc, FriBidi, HarfBuzz, and Tree-sitter components; see
[NOTICE](NOTICE) for third-party licenses and attribution.
