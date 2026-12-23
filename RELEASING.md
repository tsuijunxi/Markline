# Releasing Markline

This checklist produces a release candidate without publishing credentials.
Run it from a clean checkout with no generated build directories present.

## 1. Prepare

1. Update `VERSION` using semantic versioning.
2. Move the matching `CHANGELOG.md` section from `Unreleased` to the release date.
3. Run `ruby scripts/check_release.rb`.
4. Confirm `git status --short` contains only intended release changes.
5. Before making the repository public, enable GitHub Private Vulnerability
   Reporting and require the CI workflow on the default branch.

## 2. Validate iOS

```sh
cd sample/ios
pod install
cd ../..
pod lib lint Markline.podspec --allow-warnings
scripts/ci_ios.sh
```

## 3. Validate Android

Use JDK 11 and an Android SDK containing API 29, build tools 29.0.3, CMake
3.10.2, and NDK 21.3.6528147.

```sh
scripts/ci_android.sh
scripts/ci_android_instrumentation.sh
```

The instrumentation script requires a running emulator or connected device.
Pull-request CI creates an API 29 emulator automatically.
It runs both the library suite and the sample app's image-loader integration
and QA chat playback tests, plus the 20-document WebView comparison and
two-round streaming loop. The image-loader test uses a local resource.
The package script also runs Debug/Release unit tests and checks diagnostic
isolation in the unshrunk AAR and sample APK. Android logs and test reports
are saved locally under `artifacts/android/` even on failure.

## Portable Adapters

Run `scripts/ci_portable.sh` with CMake, Node headers and suitable local fonts.
The CI matrix covers Linux/macOS C ABI tests and HarmonyOS Native API host tests;
its macOS job also runs Flutter 3.50.4 analysis and native-backed package tests.
Keep the native library and all bindings on the same C ABI version.

Pending for the current readiness changes: rerun Flutter analysis, native-backed
package tests and device image-loading integration tests with a complete SDK.
The local iOS, Android and portable host results do not cover these Flutter gates.

Before publishing Flutter or HarmonyOS artifacts, additionally complete each
adapter's documented device/runtime and packaging gates. Host Native API tests
do not validate ArkUI. Review the [Flutter](src/adapter/flutter/README.md) and
[HarmonyOS](src/adapter/harmonyos/README.md) status sections and record any unmet
gates in the release notes. The source adapters are not automatically published
by the native release-candidate workflow.

## 4. Review

- Exercise the syntax gallery, mixed-script text, selection, overflow, images,
  events, accessibility, and long streaming documents on both platforms.
- Check search with worker queries, document replacement,
  and code scrolled to both ends. Verify actual code text and highlights, not
  only result counts or colored regions.
- Inspect the release AAR with `:markline:marklinePublishDryRun`.
- Check summary previews after width/stream updates,
  including host height updates, native-control clipping and screen-reader output.
- Check opt-in playback under bursty updates,
  pause/show-all, scrolling off/on screen, and final-result delivery. Compare
  completed output with ordinary rendering, and profile CPU/power on devices.
- Do not claim full formula or footnote support based on parser recognition alone:
  formula spans fall back to text, and footnotes lack numbering and navigation.
- Confirm the CocoaPods archive contains all licenses and no local paths.
- Review FriBidi LGPL obligations for every distributed binary format.

## 5. Tag

Create an annotated `v<version>` tag only after the release commit is on the
default branch. The tag must match `VERSION` exactly. Push the tag to trigger
the release-candidate workflow, which stores the validated Android AAR as a
workflow artifact for release-owner review.

Registry publication is intentionally separate. Publishing to CocoaPods or a
Maven repository requires release-owner credentials and an explicit approval.
