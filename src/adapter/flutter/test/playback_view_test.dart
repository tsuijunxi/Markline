//
//  playback_view_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'dart:typed_data';
import 'dart:ui' as ui;
import 'package:flutter/foundation.dart' show listEquals;
import 'package:flutter/rendering.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'element_fixtures.dart';

Future<MarklineEngine> engine() async => MarklineEngine.create(
  libraryPath: Platform.environment['MARKLINE_TEST_LIBRARY']!,
  fonts: [
    MarklineFontAsset(
      'Body',
      await File(
        '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
      ).readAsBytes(),
    ),
  ],
);
Future<void> waitNative(WidgetTester tester, bool Function() ready) async {
  final deadline = DateTime.now().add(const Duration(seconds: 20));
  while (!ready() && DateTime.now().isBefore(deadline)) {
    await tester.runAsync(
      () => Future<void>.delayed(const Duration(milliseconds: 10)),
    );
    await tester.pump();
  }
  expect(ready(), isTrue);
  await tester
      .pump(); // Readiness callbacks can precede the scheduled paint frame.
}

Future<Uint8List> pixels(WidgetTester tester, GlobalKey key) async {
  final boundary =
      key.currentContext!.findRenderObject()! as RenderRepaintBoundary;
  final image = (await tester.runAsync(() => boundary.toImage()))!;
  try {
    final data = (await tester.runAsync(
      () => image.toByteData(format: ui.ImageByteFormat.rawRgba),
    ))!;
    return Uint8List.fromList(data.buffer.asUint8List());
  } finally {
    image.dispose();
  }
}

void main() {
  testWidgets('prepared stream reuses only unchanged block and glyph paint', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    const config = MarklineConfig(width: 240);
    final stream = (await tester.runAsync(
      () => native.createStream(config: config, preparesPlayback: true),
    ))!;
    final key = GlobalKey();
    final errors = <Object>[];
    MarklinePlaybackFrame? current;
    bool ready = false;
    Widget host(MarklineDocument doc, Color color, {bool play = true}) =>
        Directionality(
          textDirection: TextDirection.ltr,
          child: RepaintBoundary(
            key: key,
            child: Align(
              alignment: Alignment.topLeft,
              child: MarklineView(
                key: ValueKey(play),
                document: doc,
                foreground: color,
                playbackEnabled: play,
                playbackRate: 1000,
                playbackFinal: false,
                onPlaybackChanged: (frame, _) => current = frame,
                onSearchResults: (_) => ready = true,
                onError: (error, _) => errors.add(error),
              ),
            ),
          ),
        );
    Future<Uint8List> reveal(MarklineDocument doc, Color color) async {
      current = null;
      await tester.pumpWidget(host(doc, color));
      await waitNative(tester, () => current != null || errors.isNotEmpty);
      expect(errors, isEmpty);
      for (var i = 0; i < 20 && !current!.complete; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      expect(current!.complete, isTrue);
      await tester.pump();
      return pixels(tester, key);
    }

    const source =
        'Alpha.\n\n| A | B |\n|---|---|\n| One | Two |\n\n'
        '```txt\nabc\n```\n\nAlpha.';
    const ink = Color(0xff102345), red = Color(0xffbb0000);
    final documents = <MarklineDocument>[];
    try {
      final first = (await tester.runAsync(
        () => stream.append(source),
      ))!.document!;
      documents.add(first);
      await reveal(first, ink);
      first.dispose();
      final next = (await tester.runAsync(
        () => stream.append(' Alpha.'),
      ))!.document!;
      documents.add(next);
      final appended = await reveal(next, ink);
      final changed = await reveal(next, red);
      expect(listEquals(appended, changed), isFalse);
      final edited = source.replaceFirst('abc', 'cba');
      final last = (await tester.runAsync(
        () => stream.replace(edited),
      ))!.document!;
      documents.add(last);
      await reveal(last, red);
      final finished = (await tester.runAsync(stream.finish))!.document!;
      documents.add(finished);
      final end = await reveal(finished, red);
      final direct = (await tester.runAsync(
        () => native.build(edited, config: config),
      ))!;
      documents.add(direct);
      ready = false;
      await tester.pumpWidget(host(direct, red, play: false));
      await waitNative(tester, () => ready || errors.isNotEmpty);
      expect(errors, isEmpty);
      expect(listEquals(end, await pixels(tester, key)), isTrue);
    } finally {
      await tester.pumpWidget(const SizedBox());
      for (final doc in documents) {
        doc.dispose();
      }
      stream.dispose();
      native.dispose();
    }
  });

  testWidgets('playback retains prose, table and code layers until completion', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    final document = (await tester.runAsync(
      () => native.build(
        'A paragraph before the table.\n\n'
        '| Title | Detail |\n|---|---|\n| A | First cell |\n| B | Second cell |\n\n'
        '```txt\n${'abcdef' * 24}\nsecond row\n```\n\nEnd.',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    MarklinePlaybackFrame? frame;
    final layers = find.descendant(
      of: find.byType(MarklineView),
      matching: find.byWidgetPredicate(
        (widget) =>
            widget is RepaintBoundary &&
            widget.child is CustomPaint &&
            (widget.child as CustomPaint).child == null,
      ),
    );
    try {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Align(
            alignment: Alignment.topLeft,
            child: MarklineView(
              document: document,
              playbackEnabled: true,
              playbackRate: 50,
              onPlaybackChanged: (value, _) => frame = value,
            ),
          ),
        ),
      );
      await waitNative(tester, () => frame != null);
      await tester.pump(const Duration(milliseconds: 100));
      final retained = {
        for (final layer in tester.renderObjectList<RenderRepaintBoundary>(
          layers,
        ))
          layer: layer.debugLayer?.firstChild,
      };
      // Prose plus foreground/background pairs for table, code and gutter.
      expect(retained, hasLength(7));
      expect(retained.values, everyElement(isA<PictureLayer>()));
      final activeBlocks = <String>{};
      for (var i = 0; i < 250 && !frame!.complete; i++) {
        await tester.pump(const Duration(milliseconds: 33));
        if (frame!.complete) break;
        if (frame!.activeBlockIdentifier.isNotEmpty) {
          activeBlocks.add(frame!.activeBlockIdentifier);
        }
        for (final entry in retained.entries) {
          expect(entry.key.debugLayer?.firstChild, same(entry.value));
        }
      }
      expect(activeBlocks, hasLength(2));
      expect(frame!.complete, isTrue);
      expect(layers, findsNothing);
      final code = find.byType(SingleChildScrollView).last;
      final scroll = tester.state<ScrollableState>(
        find.descendant(of: code, matching: find.byType(Scrollable)),
      );
      await tester.drag(code, const Offset(-100, 0));
      await tester.pumpAndSettle();
      expect(scroll.position.pixels, greaterThan(0));
      expect(tester.takeException(), isNull);
    } finally {
      await tester.pumpWidget(const SizedBox());
      document.dispose();
      native.dispose();
    }
  });

  testWidgets('reveal ticks resize without rebuilding inline or table hosts', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    var inlineBuilds = 0, tableBuilds = 0;
    final badge = badgeElement(
      key: 'sku',
      factory: (context, host) {
        if (host.blockIdentifier.isEmpty) {
          inlineBuilds++;
        } else {
          tableBuilds++;
        }
        return const ColoredBox(color: Color(0xffec4899));
      },
    );
    final document = (await tester.runAsync(
      () => native.build(
        'First <badge id="sku" alt="inline"/> row.\n\n'
        'A second paragraph with enough words to wrap.\n\n'
        '| A | B |\n|---|---|\n| Cell | <badge id="sku" alt="table"/> |\n\n'
        '${'More words. ' * 40}',
        config: MarklineConfig(width: 240, customElements: [badge]),
      ),
    ))!;
    final handle = tester.ensureSemantics();
    final frames = <MarklinePlaybackFrame>[];
    final heights = <double>[];
    try {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Align(
            alignment: Alignment.topLeft,
            child: MarklineView(
              document: document,
              playbackEnabled: true,
              playbackRate: 40,
              onPlaybackChanged: (frame, height) {
                frames.add(frame);
                heights.add(height);
              },
            ),
          ),
        ),
      );
      await waitNative(tester, () => frames.isNotEmpty);
      expect(inlineBuilds, greaterThan(0));
      expect(tableBuilds, greaterThan(0));
      final before = (inlineBuilds, tableBuilds);
      final view = find.byType(MarklineView);
      expect(tester.getSize(view).height, 0);
      for (var i = 0; i < 45; i++) {
        await tester.pump(const Duration(milliseconds: 33));
        expect(tester.getSize(view).height, heights.last);
      }
      expect(frames.length, greaterThan(20));
      expect(frames.last.complete, isFalse);
      expect(heights.toSet().length, greaterThan(2));
      expect((inlineBuilds, tableBuilds), before);
      expect(tester.takeException(), isNull);
    } finally {
      await tester.pumpWidget(const SizedBox());
      handle.dispose();
      document.dispose();
      native.dispose();
    }
  });

  testWidgets(
    'glyph playback pauses, grows height and finishes at whole-document pixels',
    (tester) async {
      final native = (await tester.runAsync(engine))!;
      final document = (await tester.runAsync(
        () => native.build(
          'First visible paragraph.\n\n| A | B |\n|---|---|\n| one | two |\n\n```txt\n${'W' * 90}\nsecond row\n```\n\n[Tail link](https://example.test/tail)',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final boundary = GlobalKey();
      final frames = <MarklinePlaybackFrame>[];
      final heights = <double>[];
      final errors = <Object>[];
      var completions = 0;
      var normalReady = false;
      final semanticHandle = tester.ensureSemantics();
      Widget host({bool enabled = true, bool paused = false}) => Directionality(
        textDirection: TextDirection.ltr,
        child: Align(
          alignment: Alignment.topLeft,
          child: RepaintBoundary(
            key: boundary,
            child: ColoredBox(
              color: const ui.Color(0xffffffff),
              child: SizedBox(
                width: 240,
                height: 450,
                child: Align(
                  alignment: Alignment.topLeft,
                  child: MarklineView(
                    key: ValueKey(enabled),
                    document: document,
                    playbackEnabled: enabled,
                    playbackPaused: paused,
                    playbackRate: 30,
                    onPlaybackChanged: (f, h) {
                      frames.add(f);
                      heights.add(h);
                    },
                    onPlaybackComplete: () {
                      completions++;
                    },
                    onSearchResults: (_) {
                      if (!enabled) normalReady = true;
                    },
                    onError: (e, s) {
                      errors.add(e);
                    },
                  ),
                ),
              ),
            ),
          ),
        ),
      );
      try {
        await tester.pumpWidget(host());
        await waitNative(tester, () => frames.isNotEmpty || errors.isNotEmpty);
        expect(errors, isEmpty);
        expect(frames.last.progress, 0);
        expect(heights.last, 0);
        await tester.pump(const Duration(milliseconds: 150));
        expect(frames.last.sourceEnd, greaterThan(0));
        expect(frames.last.complete, isFalse);
        expect(heights.last, greaterThan(0));
        expect(heights.last, lessThan(document.size.height));
        expect(find.semantics.byLabel('Tail link'), findsNothing);
        final partial = await pixels(tester, boundary);
        final firstLineHeight = heights.last;
        final firstPrefix = frames.last.text;
        await tester.pump(const Duration(milliseconds: 100));
        expect(heights.last, firstLineHeight);
        expect(frames.last.text, isNot(firstPrefix));
        final semantics = find.semantics.byLabel('Markdown document');
        expect(semantics.evaluate().single.value, frames.last.text);
        final next = await pixels(tester, boundary);
        expect(listEquals(next, partial), isFalse);
        await tester.pumpWidget(host(paused: true));
        final pausedProgress = frames.last.progress;
        await tester.pump(const Duration(seconds: 2));
        expect(frames.last.progress, pausedProgress);
        await tester.pumpWidget(host());
        await tester.pump(const Duration(milliseconds: 100));
        expect(frames.last.progress, greaterThan(pausedProgress));
        tester.binding.handleAppLifecycleStateChanged(AppLifecycleState.paused);
        final backgroundProgress = frames.last.progress;
        await tester.pump(const Duration(seconds: 3));
        expect(frames.last.progress, backgroundProgress);
        tester.binding.handleAppLifecycleStateChanged(
          AppLifecycleState.resumed,
        );
        await tester.pump();
        await tester.pump(const Duration(milliseconds: 100));
        expect(frames.last.progress, greaterThan(backgroundProgress));
        for (var i = 0; i < 400 && !frames.last.complete; i++)
          await tester.pump(const Duration(milliseconds: 33));
        expect(frames.last.complete, isTrue);
        expect(completions, 1);
        expect(heights.last, document.size.height);
        expect(find.semantics.byLabel('Tail link'), findsOneWidget);
        final finalPixels = await pixels(tester, boundary);
        expect(finalPixels, isNot(orderedEquals(partial)));
        await tester.pump(const Duration(seconds: 2));
        expect(completions, 1);
        await tester.pumpWidget(host(enabled: false));
        await waitNative(tester, () => normalReady);
        final normalPixels = await pixels(tester, boundary);
        expect(finalPixels, orderedEquals(normalPixels));
        expect(errors, isEmpty);
        expect(tester.takeException(), isNull);
        await tester.pumpWidget(const SizedBox());
      } finally {
        semanticHandle.dispose();
        document.dispose();
        native.dispose();
      }
    },
  );

  testWidgets('code row keeps background ahead of revealed glyphs', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    final document = (await tester.runAsync(
      () => native.build(
        '```txt\n${'W' * 60}\n```',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    final boundary = GlobalKey();
    MarklinePlaybackFrame? frame;
    final errors = <Object>[];
    try {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Align(
            alignment: Alignment.topLeft,
            child: RepaintBoundary(
              key: boundary,
              child: ColoredBox(
                color: const ui.Color(0xffffffff),
                child: SizedBox(
                  width: 240,
                  height: 180,
                  child: Align(
                    alignment: Alignment.topLeft,
                    child: MarklineView(
                      document: document,
                      playbackEnabled: true,
                      playbackRate: 10,
                      onPlaybackChanged: (f, h) {
                        frame = f;
                      },
                      onError: (e, s) {
                        errors.add(e);
                      },
                    ),
                  ),
                ),
              ),
            ),
          ),
        ),
      );
      await waitNative(tester, () => frame != null || errors.isNotEmpty);
      expect(errors, isEmpty);
      await tester.pump(const Duration(milliseconds: 150));
      expect(frame!.activeBlockIdentifier, isNotEmpty);
      expect(frame!.complete, isFalse);
      final image = await pixels(tester, boundary);
      var background = 0, dark = 0;
      final y = frame!.rowTop.ceil() + 4;
      for (var row = y; row < y + 10; row++)
        for (var x = 190; x < 225; x++) {
          final i = (row * 240 + x) * 4;
          if (image[i] > 200 &&
              image[i] < 250 &&
              image[i + 1] > 200 &&
              image[i + 1] < 250 &&
              image[i + 2] > 200 &&
              image[i + 2] < 250)
            background++;
          if (image[i] < 180 && image[i + 1] < 180 && image[i + 2] < 180)
            dark++;
        }
      expect(background, greaterThan(250));
      expect(dark, 0);
      await tester.pumpWidget(const SizedBox());
      expect(tester.takeException(), isNull);
    } finally {
      document.dispose();
      native.dispose();
    }
  });

  testWidgets('newest appended publication resumes after the visible prefix', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    final first = (await tester.runAsync(
      () => native.build('Hello ', config: const MarklineConfig(width: 240)),
    ))!;
    final next = (await tester.runAsync(
      () => native.build(
        'Hello **world** and a final sentence.',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    final frames = <MarklinePlaybackFrame>[];
    final errors = <Object>[];
    var completions = 0;
    final semanticHandle = tester.ensureSemantics();
    Widget host(MarklineDocument doc, bool finalInput) => Directionality(
      textDirection: TextDirection.ltr,
      child: Align(
        alignment: Alignment.topLeft,
        child: MarklineView(
          document: doc,
          playbackEnabled: true,
          playbackRate: 20,
          playbackFinal: finalInput,
          onPlaybackChanged: (f, h) {
            frames.add(f);
          },
          onPlaybackComplete: () {
            completions++;
          },
          onError: (e, s) {
            errors.add(e);
          },
        ),
      ),
    );
    try {
      await tester.pumpWidget(host(first, false));
      await waitNative(tester, () => frames.isNotEmpty || errors.isNotEmpty);
      await tester.pump(const Duration(milliseconds: 150));
      final boundary = frames.last.sourceEnd;
      final switchIndex = frames.length;
      expect(boundary, greaterThan(0));
      await tester.pumpWidget(host(next, true));
      // The new revision is prepared while the old snapshot remains visible.
      await tester.runAsync(
        () => Future<void>.delayed(const Duration(milliseconds: 100)),
      );
      await tester.pump();
      first.dispose();
      next.dispose();
      native.dispose();
      for (var i = 0; i < 300 && completions == 0; i++)
        await tester.pump(const Duration(milliseconds: 33));
      expect(completions, 1);
      expect(frames.last.complete, isTrue);
      expect(frames.last.text, contains('final sentence.'));
      var previous = boundary;
      for (final frame in frames.skip(switchIndex)) {
        expect(frame.sourceEnd, greaterThanOrEqualTo(previous));
        previous = frame.sourceEnd;
      }
      expect(errors, isEmpty);
      await tester.pumpWidget(const SizedBox());
      expect(tester.takeException(), isNull);
    } finally {
      semanticHandle.dispose();
      first.dispose();
      next.dispose();
      native.dispose();
    }
  });
  testWidgets('TickerMode and nested viewport suspend the reveal budget', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    final document = (await tester.runAsync(
      () => native.build(
        'A long paragraph of words for clock suspension and resume in a nested viewport.',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    final controller = ScrollController(initialScrollOffset: 100);
    final frames = <MarklinePlaybackFrame>[];
    final errors = <Object>[];
    Widget host(bool ticking) => Directionality(
      textDirection: TextDirection.ltr,
      child: Align(
        alignment: Alignment.topLeft,
        child: SizedBox(
          width: 240,
          height: 80,
          child: SingleChildScrollView(
            controller: controller,
            child: Column(
              children: [
                const SizedBox(height: 100),
                TickerMode(
                  enabled: ticking,
                  child: MarklineView(
                    document: document,
                    playbackEnabled: true,
                    playbackRate: 20,
                    onPlaybackChanged: (f, h) {
                      frames.add(f);
                    },
                    onError: (e, s) {
                      errors.add(e);
                    },
                  ),
                ),
                const SizedBox(height: 1000),
              ],
            ),
          ),
        ),
      ),
    );
    try {
      await tester.pumpWidget(host(true));
      await waitNative(tester, () => frames.isNotEmpty || errors.isNotEmpty);
      await tester.pump(const Duration(milliseconds: 150));
      expect(frames.last.progress, greaterThan(0));
      await tester.pumpWidget(host(false));
      final muted = frames.last.progress;
      await tester.pump(const Duration(seconds: 2));
      expect(frames.last.progress, muted);
      await tester.pumpWidget(host(true));
      await tester.pump(const Duration(milliseconds: 100));
      expect(frames.last.progress, greaterThan(muted));
      controller.jumpTo(0);
      await tester.pump();
      final hidden = frames.last.progress;
      await tester.pump(const Duration(seconds: 2));
      expect(frames.last.progress, hidden);
      controller.jumpTo(100);
      await tester.pump();
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 100));
      expect(frames.last.progress, greaterThan(hidden));
      expect(errors, isEmpty);
      await tester.pumpWidget(const SizedBox());
      expect(tester.takeException(), isNull);
    } finally {
      controller.dispose();
      document.dispose();
      native.dispose();
    }
  });
}
