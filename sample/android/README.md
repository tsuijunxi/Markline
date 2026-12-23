# Android Sample

Open this directory directly in Android Studio and select **JDK 11** as the
Gradle JDK. The build uses Gradle 6.1.1 and Android Gradle Plugin 3.5.3; the IDE's
bundled JDK 17 is not suitable for this toolchain.

In **Settings > Build, Execution, Deployment > Build Tools > Gradle**:

- Set **Use Gradle from** to **gradle-wrapper.properties**.
- Set **Gradle JDK** to an installed JDK 11 (use **Add JDK** if it is not listed).
- Click **Sync Project with Gradle Files**, then build or run `app`.

The terminal's `JAVA_HOME` does not set Android Studio's Gradle JDK. Keep the
wrapper at 6.1.1: upgrading only the wrapper to 7.x leaves AGP 3.5.3 incompatible
with Gradle's task validation and generated-source providers. Errors can surface
in `checkDebugManifest` or `options.generatedSourceOutputDirectory`.

The project includes `app` and `markline`. The App build configuration lives in
`app/build.gradle`; its source, manifest, resources and tests remain in `src/`.
The SDK source remains in `../../src/adapter/android/markline`.

Both platforms load the streaming demo from `../resource/markline_streaming.md`.
They send chunks of approximately 240 UTF-16 code units every 0.8 seconds;
playback rates are 30, 60 and 180 units per second. Edit the shared resource to
update both demos; the native badge is implemented separately on each platform.
The Android badge and input field use `MarklineParam.customViews` with paired
`CustomViewParam` callbacks. `layoutFunc` computes dp width and baseline metrics
on the build thread; `renderFunc` creates the native View on main when displayed.
The document retains these callbacks for background width and appearance rebuilds.
Ordinary `buildDocument()` stays synchronous; run it on a worker thread. Streams
already build on their own worker queue. Playback consumers should create their
stream with `preparesPlayback = true` so the index is ready before UI callbacks;
ordinary streams can retain the default `false`.
Build failures stop input and show the failed batch while retaining the last
published content. Reset the demo before retrying. The streaming instrumentation
tests cover all ten chunks and final publication, automatic playback completion,
paused playback with continued reception, emoji punctuation and task markers.
Body text, code and tables reveal by text cluster. Horizontally invisible code
and table text advances without consuming reveal time. A hardware-window
PixelCopy regression checks within-row reveal without a playback-container background,
matching the demo's rendering path.
Playback advances on display frames through Choreographer. The demo follows the
latest laid-out height using the same exponential approach as iOS, pauses following
when the reader scrolls up, and resumes after scrolling settles near the bottom.
Diagnostic-panel height changes preserve the reader's position in the body.

The gallery uses 16sp body text. Retained glyph drawing uses the same font size
as shaping, rather than the Canvas paint's default size. System images without
separate Roboto bold/italic files can use available Source Sans Pro style faces;
the fonts and rasterization remain platform-specific.
Code blocks resolve `monospace` to the system's Droid Sans Mono face when available.

```sh
./gradlew :app:assembleDebug
```

The APK is written to `app/build/outputs/apk/debug/app-debug.apk`.
SDK, NDK and CMake versions are declared in the module build files. Configure
your local Android SDK through Android Studio or `local.properties`; do not
commit machine-specific paths.
