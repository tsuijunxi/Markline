# HarmonyOS example

This workspace has the `markline` HAR module and the `entry` stage-model app.
The entry consumes the adapter through its public `markline` package exports.
It builds an unsigned HAP; no certificates, profiles, private keys or personal
SDK paths belong in this directory.

The example includes:

- Whole Markdown document, inline/table images and a horizontally scrolling code block.
- Whole-document glyph playback and streamed source arrival with display-paced
  reveal. Pause stops reveal while input continues. Parent-owned follow scrolling
  stops when the user touches the scroll area. ArkUI runtime checks remain pending.
- Native-backed long-press selection, drag handles and copy/select-all menu;
  parent edge scrolling uses the existing Scroller through selectionScrollHost.
  Actual ArkUI touch, scroll and clipboard delivery remain open gates.
- Long document search, previous/next, hosted horizontal reveal and parent-owned
  vertical scrolling; links report their URL in the status area.
- Resource-size relayout through the adapter. The two known example image URLs
  resolve to the same local PNG, so this example does not test network loading.

Font/image fixtures match the Flutter example. The bundled Roboto fixture is
for this English test corpus, not a complete multilingual fallback collection.
Its license is included in `resources/rawfile/fonts/LICENSE`.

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

The workspace also builds the HAR alone using `-p module=markline@default
assembleHar`. Existing `0.2.0` versions are retained: this Hvigor version warns
because its module-version check requires a nonzero major version; ohpm installs
the local modules successfully. Do not bump the project version just to hide
that tool warning.

## Source and runtime verification

`entry/src/main/ets/pages/Index.ets` owns engine/document/stream lifetime and
rebuilds for the available width. Late async results are discarded after mode
changes or disappearance. Scheduled source updates are serialized, including
pause/resume while a native update is in flight.

`entry/src/main/ets/components/SearchNavigation.ets` is the search UI component.
The parent owns and disposes the document; MarklineView retains its visible
publication independently. Business-owned scrolling is kept outside the SDK.

From the repository root, check the official SDK declarations against the
adapter and all four example `.ets` files:

```sh
node src/adapter/harmonyos/tools/check_ets.cjs --sdk /path/to/openharmony-sdk/20
```

The app must next run on an OpenHarmony/HarmonyOS simulator or device with a
compatible SDK/runtime and appropriate local signing setup. `hdc list targets`
was empty in the verification environment. SDK Previewer and host Node NAPI
checks do not replace that gate. Check real Canvas output, image sizing, code
scroll/copy, links, search reveal, repeated stream/pause/resume, resize and
page disappearance before declaring runtime parity.
