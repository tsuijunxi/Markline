# HarmonyOS example

This workspace has the `markline` HAR module and the `entry` stage-model app.
The entry consumes the adapter through its public `markline` package exports.
It builds an unsigned HAP; no certificates, profiles, private keys or personal
SDK paths belong in this directory.

The default home follows the native iOS demo's eight entries, in the same order:

1. Markline 扩展语法 (24 samples)
2. Markline 生产样例集 (26 samples)
3. Markline 流式渲染
4. Markline QA 聊天
5. 大消息测试 (all production samples joined into one document)
6. 文字性能对比（三个口径）
7. 业务组合卡片
8. 大消息流式统计

Run `python3 scripts/sync_portable_demos.py` from the repository root after
changing iOS sample resources. `--check` verifies both portable copies without
writing. Markdown, QA turns, performance fixtures, card content and gallery
photos share the native source. No extra Markdown divider is inserted.

Multilingual renamed font subsets and their licenses live under
`resources/rawfile/demo/fonts`. They cover the shipped samples and are app-only
assets, not a general font service or part of the SDK HAR. Three native gallery
photos are available offline; other image URLs use the normal network loader.

The previous small adapter-check screen remains at `pages/AdapterValidation`;
it is not the default demo home. Selection, search, horizontal code/table
scrolling and business-owned Markdown slots still use the public SDK.

The performance page uses the same plain-text fixtures with a local ArkUI Text
baseline. It distinguishes native build duration, asynchronously observed ArkUI
layout and a subsequent-frame callback proxy. These are explicitly different
scopes. Independent CPU-paint probes and detailed parse/layout/publish counters
are not exposed by this binding and are marked unavailable. Frame callbacks do
not measure GPU completion or actual screen presentation. UIKit/YYText are not
available on HarmonyOS.

## Build

Install the SDK/tool versions described in the adapter README. Keep
`OHOS_BASE_SDK_HOME` and the Hvigor/ohpm executable paths in the local environment.
From `sample/harmonyos`:

```sh
ohpm install --all
node /path/to/hvigor/bin/hvigor.js --mode module \
  -p product=default -p module=entry@default -p buildMode=release \
  assembleHap --no-daemon
```

The artifact is
`entry/build/default/outputs/default/entry-default-unsigned.hap`.
Debug and Release HAP builds pass with OpenHarmony API 20 (6.0.0.47 Beta1),
Hvigor 6.0.5 and ohpm 5.1.3. These are build checks, not proof of commercial
HarmonyOS compatibility or application execution. The packaged HAP was checked
for its entry ability, bytecode, native bridge/engine/C++ runtime, font/license
and image. No signing configuration is added automatically.

### HarmonyOS SDK build

The independent `harmonyos` product uses the official HarmonyOS 6.0.1 SDK
(API 21 Release). The existing `default` product remains OpenHarmony API 20.
With the matching Command Line Tools 6.0.1.251 environment configured, run:

```sh
hvigorw --mode module \
  -p product=harmonyos -p module=entry@default -p buildMode=release \
  assembleHap --no-daemon
```

The output is
`entry/build/harmonyos/outputs/default/entry-default-unsigned.hap`.
C++ and ArkTS compilation and HAP packaging pass with bundled Hvigor 6.21.1.
The unsigned Release HAP was installed and exercised on the official Phone
ARM64 API 24 emulator, running HarmonyOS 6.1.0.126(SP1), using DevEco Studio
6.1.1.280. Physical-device signing and testing remain separate requirements.
The command-line package does not include an Emulator directory; use a compatible
DevEco Studio installation for these runtime checks.

The workspace also builds the HAR alone using `-p module=markline@default
assembleHar`. Existing `0.2.0` versions are retained: this Hvigor version warns
because its module-version check requires a nonzero major version; ohpm installs
the local modules successfully. Do not bump the project version just to hide
that tool warning.

## Source and runtime verification

`pages/Index.ets` loads a shared engine and routes to `DemoReader.ets` or
`DemoBenchmark.ets`. The reader owns its documents and streams, disposes them on
navigation, and rejects late async results. Source arrival and display-paced
playback are separate; automatic follow stops for user scrolling or selection.
The business card supplies its `<markdown id="description">` region explicitly;
its gallery, Markdown body and favorite/expand buttons belong to one document.

`entry/src/main/ets/components/SearchNavigation.ets` is the search UI component.
The parent owns and disposes the document; MarklineView retains its visible
publication independently. Business-owned scrolling is kept outside the SDK.

From the repository root, check the official SDK declarations against the
adapter and the example `.ets` files:

```sh
node src/adapter/harmonyos/tools/check_ets.cjs --sdk /path/to/openharmony-sdk/20
```

Runtime smoke checks on the official Phone emulator covered all eight entries:
static extended/production Markdown and the joined large message; the search UI;
business-card gallery, Markdown and expansion; one benchmark round; QA send,
stop and clear; and both streaming entries. Screenshots of the earlier Canvas backend confirmed
text, table/code rendering, local gallery images and a network image. The Demo
app declares INTERNET permission for remote images; the HAR does not add it.

The ordinary streaming fixture (2,400 UTF-16 units) reached `播放完成`, with its
last paragraph and last line visible. Pause preserved identical content pixels;
resume, reset/replay, navigation during playback, and re-entry were exercised.
The large streaming entry showed advancing input/publication/frame counters and
was released/restarted while receiving. That earlier Canvas smoke pass did not play the entire fixture to completion.
The native Drawing backend subsequently completed all 1,033 input batches and
displayed the final `123456789` line on the same Phone emulator. Midstream callback
intervals averaged 15.94 ms; late-stream intervals still averaged 30.76 ms. These
are callback cadence measurements, not GPU timings or a full parity claim.

These checks establish basic rendering and lifecycle behavior, not pixel parity
or a performance comparison. Exhaustive selection/copy, horizontal scroll, search
reveal, assistive reading, resize/background transitions and physical devices
still require dedicated verification. SDK Previewer and host Node NAPI tests do
not replace actual target execution.

Native documents, opaque paint resources and TypedArray clip buffers cross component boundaries through
V2 `@Param` reference inputs. Do not wrap them in V1 `@Prop`: deep copying loses
native bindings and TypedArray internal state. Stream messages use
`@ObservedV2`/`@Trace` so document replacement reaches the view. Business Builders
are passed through lexical closures to retain the owning page in callbacks.

### Streaming lifecycle and shared corpus

Width changes preserve existing messages and already received source instead of
clearing history. Active streams restart at the received prefix with the new
width and continue from the same input cursor. Finish requests are coalesced;
late callbacks after clear/navigation are rejected, and an immediate stop during
stream initialization is retained. Automatic QA waits for an in-flight send or
resize instead of losing its next turn.

The generated demo catalog also includes the existing 20 long render-corpus
sources used by Flutter's real-target convergence tests. Sample-only font subsets
cover those sources. Release HAP compilation and package checks pass after these
changes. The Phone emulator smoke checks above additionally exercise actual
ArkUI execution; they do not establish full platform parity.

### Following streamed content

Automatic following belongs to the Demo. It no longer starts an independent
16 ms timer and calls `scrollEdge` on every reveal. The content Column and Scroll
viewport report their measured sizes after layout; a single queued FrameCallback
then eases the current offset toward the actual bottom using elapsed time.
The target can change without restarting a platform animation. Reaching the
bottom stops follow callbacks, manual scrolling cancels following, and the
return-to-bottom button resumes it. No SDK padding or scrolling policy is added.

A previous 4-second HiTrace window contained 136 scrollEdge calls (mean interval
29.66 ms), despite playback callbacks being close to the refresh rate. Two new
active scrolling windows contained 233 and 224 position updates, mean intervals
17.24 and 18.02 ms, with no reverse-position steps in those windows. These are
application scroll commands, not GPU presentation or proof of subjective
smoothness. The full 1,033-batch fixture reached its final `123456789` line;
manual history scrolling and return-to-bottom were exercised on the emulator.

### Image-enabled large streaming source

The interactive large-message streaming entry now uses the complete production
message (`catalog.large`), including real images in table cells. The shared
`markline_large_message_profile.md` fixture is deliberately text-only: its image
markup has already been replaced with labels. It remains available for text-only
benchmarks and is not suitable for validating image rendering. Earlier 1,033-batch
cadence results used that text-only fixture; do not directly compare them with
the current image-enabled stream without matching source and resource state.

## Repeatable device checks

The sample has explicit `marklineValidation=corpus` and `performance` launch
parameters. Ordinary launches keep the eight-entry home. `corpus` exercises the
same 20 fixtures and long sources as Flutter's stability test, including real
Native Drawing and hosted tables/code. The coordinator captures top/middle/bottom
and compares final whole/stream text, height and pixels. This is convergence,
not proof of browser parity or absence of missing glyphs. Font coverage has a
separate native regression (`tests/demo_fonts_test.cjs`).

```sh
python3 ../../src/adapter/harmonyos/tools/verify_device_corpus.py \
  --hdc /path/to/hdc --target DEVICE --output /path/to/results
python3 ../../src/adapter/harmonyos/tools/benchmark_device.py \
  --platform harmony --tool /path/to/hdc --target DEVICE --output /path/to/results
```

The corpus tool requires Pillow. The performance route uses four shared plain-text
batches at width 300 and font size 16, six iterations each. Report the first
iteration separately and the median/range of the next five. `buildMs` includes
parse/layout/publication and the binding round trip; `mountToFollowingFrameMs`
includes host preparation plus a subsequent-frame callback. Neither is GPU
completion. Memory files preserve OS PSS, swap PSS and RSS when available.

For Android, `:app:assembleRelease -PmarklineBenchmark` in `sample/android`
includes the optional benchmark Activity and uses local debug signing only for
that test APK. Normal SDK and normal Release builds contain no benchmark host.
Use the same coordinator with `--platform android --tool /path/to/adb`.

Code samples use the unmodified Android Droid Sans Mono face, the same 0.9 code
scale and 0.35 extra line-height ratio as the Flutter Android baseline. Sample
emoji fonts include a dedicated flag subset; Legacy regional-letter placeholders
are excluded so flag sequences cannot resolve to boxed symbol letters.
