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

## 4. Validate portable adapters

Flutter and HarmonyOS use source integration today. Validate each adapter included
in a release; do not treat the iOS/Android CI workflow as portable-platform coverage.

- Build the C ABI and run the host tests in [common](src/adapter/common/README.md).
- Run Flutter native-backed tests and build the Android/iOS examples using the
  [Flutter instructions](src/adapter/flutter/README.md). Supply the matching native
  library and test fonts; report skipped tests explicitly.
- Run HarmonyOS host N-API tests, the SDK semantic check and the packaged-library
  check from the [HarmonyOS instructions](src/adapter/harmonyos/README.md). Validate
  a target HAR/HAP and emulator/device behavior separately from host tests.
- Rebuild each language binding and native library together after ABI changes.
  Record checked toolchain versions, targets and any unverified capabilities.
- Package licenses with every distributed native library, Flutter plugin or HAR.
  Publishing to pub.dev or a HarmonyOS package registry is a separate release step.

## 5. Review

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

## 6. Tag

Create an annotated `v<version>` tag only after the release commit is on the
default branch. The tag must match `VERSION` exactly. Push the tag to trigger
the release-candidate workflow, which stores the validated Android AAR as a
workflow artifact for release-owner review.

Registry publication is intentionally separate. Publishing to CocoaPods or a
Maven repository requires release-owner credentials and an explicit approval.
