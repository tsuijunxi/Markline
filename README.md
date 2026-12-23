# Markline

Markline is an embeddable, cross-platform Markdown rendering engine for rich text and streaming responses. Its shared C++ core handles parsing, text layout, streaming updates, search, hit testing, and text selection, while platform adapters provide fonts, drawing, native views, and interaction.

iOS and Android provide native integrations. Flutter and HarmonyOS adapters are
available for source integration and remain in active validation; they are not
published registry releases. See each adapter's status and verification limits:

[iOS](#ios-quick-start) | [Android](#android-quick-start) |
[Flutter](src/adapter/flutter/README.md) | [HarmonyOS](src/adapter/harmonyos/README.md) |
[Shared C ABI](src/adapter/common/README.md)

Windows and Linux UI integrations remain planned. Host-side portable-engine tests
do not constitute a desktop UI adapter.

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
- Formula delimiters are disabled by default to preserve Markdown escapes.
  Set `param.enableMath = YES` on iOS or `enableMath = true` in Android build
  parameters to recognize them. Formula bodies use text fallback, not mathematical
  typesetting. Footnotes do not currently have dedicated layout.
- Streaming can reparse an unfinished tail or fall back to a full parse when
  later input changes earlier semantics, such as reference-link definitions.
  Each accepted update contains a complete document.
- Paced reveal presents an already-built document. Text advances by text cluster,
  including code and table text. Horizontally clipped code/table text does not
  consume reveal time; images and custom views appear as whole attachments.
  Pausing playback does not pause input or construction.
- Collapsed summaries still build the full document; they do not provide partial
  parsing or layout.
- Layout logic is shared, but system fonts and rasterization can differ between
  platforms. Link routing and native-view behavior remain host-controlled.

## Requirements

| Component | Requirement |
| --- | --- |
| iOS SDK | iOS 12.0+ |
| Android SDK | API 21+ |
| Shared core | C++14 |
| Bundled Android build | JDK 11, Gradle 6.1.1, Android Gradle Plugin 3.5.3, Kotlin 1.4.32 |

## Articles

### English

1. [How Markline Works (1): Design Goals and Architecture](https://tsuijunxi.github.io/en/markline-principles/architecture/)
2. [How Markline Works (2): Syntax Tree](https://tsuijunxi.github.io/en/markline-principles/semantic-tree/)
3. [How Markline Works (3): Render Objects and Block Layout](https://tsuijunxi.github.io/en/markline-principles/render-object/)
4. [How Markline Works (4): Cross-Platform Text Layout](https://tsuijunxi.github.io/en/markline-principles/text-layout/)
5. [How Markline Works (5): Render Plans and Platform Integration](https://tsuijunxi.github.io/en/markline-principles/painting/)
6. [How Markline Works (6): Hit Testing and Interaction](https://tsuijunxi.github.io/en/markline-principles/interaction/)
7. [How Markline Works (7): Streaming Rendering](https://tsuijunxi.github.io/en/markline-principles/streaming/)

### 中文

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

Import `<Markline/Markline.h>`. In a view controller, keep the mounted view in a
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

Streams default to `PlaybackBuffered`. For paced reveal with a
`MarklinePlaybackView`, connect its `buildDemandHandler` to the stream's
`setBuildDemand` method; input can then accumulate while playback has enough
buffer. Without feedback, construction remains enabled. First content,
replacement and finish bypass demand.

With an existing `MarklineView`, keep one strong `MarklineStream *stream` property
for each response. Callbacks run on main:

```objc
MarklineParam *param = [[MarklineParam alloc] init];
param.maxWidth = CGRectGetWidth(self.marklineView.bounds);
param.fontSize = 16.0;
self.stream = [[MarklineStream alloc] initWithParam:param];

__weak typeof(self) weakSelf = self;
MarklineStreamCompletion publish = ^(MarklineStreamUpdate *update) {
    if (update.isPublished) [weakSelf.marklineView applyStreamUpdate:update];
};
[self.stream appendChunk:chunk completion:publish]; // Repeat for incoming chunks.
[self.stream finishWithCompletion:publish];        // Call once when input ends.
```

Update the host layout as the view's `displayHeight` changes. When leaving the
screen, call `[self.stream cancel]` and release the stream and view references.
For paced reveal, use `MarklinePlaybackView` and enable worker-side playback
preparation when creating its stream:

```objc
self.stream = [[MarklineStream alloc]
    initWithParam:param
    renderObjectReuseEnabled:YES
    schedulingPolicy:MarklineStreamSchedulingPolicyPlaybackBuffered
    preparesPlayback:YES];
```

Bind prepared documents with `bindDocument:` or apply streamed publications with
`applyStreamUpdate:`. ARC manages iOS document references. `preparesPlayback`
defaults to `NO`; ordinary streams do not prepare an unused playback index.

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
MarklineEngine.init(this)
```

The following Activity code assumes a `MarklineView` with ID `marklineView` in
the content layout. Build after its width is available, then bind on main:

```kotlin
private val buildExecutor = Executors.newSingleThreadExecutor()
private var disposed = false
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
                if (disposed || !markdownView.adoptDocument(built)) built.close()
            }
        }
    }
}

override fun onDestroy() {
    disposed = true
    stream?.close()
    if (::markdownView.isInitialized) markdownView.release()
    buildExecutor.shutdown()
    super.onDestroy()
}
```

Import `java.util.concurrent.Executors`, `android.util.TypedValue`, and the
Markline types from `com.tsuijunxi.markline.api`. This is a single-request example;
hosts issuing repeated requests should also reject superseded results.

`buildDocument` runs synchronously on its calling thread. `adoptDocument` transfers
ownership only when it returns true; replacement and `release()` close accepted
documents automatically, as with `applyStreamUpdate`. Close rejected or unused
results yourself. To reuse prepared content in another view, pass `document.retain()`
to `adoptDocument`; the returned reference shares native layout data and closes
independently. Keep the source reference open while creating further references.

### Images

To display images, register your application's `IImageLoader` before building:

```kotlin
MarklineEngine.registerImageLoader(imageLoader)
```

See the [sample image loader](sample/android/src/main/java/com/tsuijunxi/markline/MarklineImageLoader.kt).
Network images require the host's `INTERNET` permission.

### Stream Input

Keep one stream per response and reuse the callback for chunks and the final
update. Callbacks run on main; close documents the view does not accept:

```kotlin
val param = MarklineParam(
    "",
    MLSize(markdownView.width.toFloat(), TypedValue.COMPLEX_UNIT_PX),
    MLSize(16F, TypedValue.COMPLEX_UNIT_SP)
)
stream = MarklineStream(param)
val publish: (MarklineStreamUpdate) -> Unit = { update ->
    if (disposed || !markdownView.applyStreamUpdate(update)) update.document?.close()
}
stream?.appendChunk(chunk, publish) // Repeat for incoming chunks.
stream?.finish(publish)            // Call once when input ends.
```

`finish()` ends input; keep the `close()` and `release()` calls in the Activity's
cleanup path above. For paced reveal, use `MarklinePlaybackView`, connect its
`buildDemandHandler` to `stream.setBuildDemand`, and create the stream with:

```kotlin
stream = MarklineStream(param, preparesPlayback = true)
```

`preparesPlayback` defaults to `false`. Playback preparation runs on the stream's
worker before callbacks; drawing and native view operations remain on main.

On both native platforms, loading dots and newly revealed text fading are opt-in
through `loadingIndicatorEnabled` and `textFadeEnabled` on `MarklinePlaybackView`.
Both default to disabled. Playback completion waits for any enabled text fades;
input completion and playback completion are separate events.

## Contributing

Build and test instructions are in [CONTRIBUTING](CONTRIBUTING.md).
See also the [changelog](CHANGELOG.md), [release checklist](RELEASING.md), and
[security policy](SECURITY.md).

## Author

[tsuijunxi](https://github.com/tsuijunxi)

## License

Vendored source versions are listed in [the dependency inventory](src/base/thirdparty/VERSIONS.md).

Markline is available under the [MIT license](LICENSE). It includes md4c,
libunibreak, utf8proc, FriBidi, HarfBuzz, and Tree-sitter components; see
[NOTICE](NOTICE) for third-party licenses and attribution.
