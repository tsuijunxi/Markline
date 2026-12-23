// Real target rendering, native whole/stream convergence and sample lifecycle.
import 'dart:typed_data';
import 'dart:ui' as ui;
// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';
import '../lib/demo_data.dart';
import '../lib/demo_chat.dart';
import '../lib/demo_reader.dart';

Future<void> until(
  WidgetTester tester,
  bool Function() ready, {
  int seconds = 35,
}) async {
  final deadline = DateTime.now().add(Duration(seconds: seconds));
  while (!ready() && DateTime.now().isBefore(deadline)) {
    await tester.pump(const Duration(milliseconds: 25));
  }
  expect(ready(), isTrue, reason: 'Target state did not settle');
  expect(tester.takeException(), isNull);
}

void main() {
  final binding = IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  final report = <String, dynamic>{};
  testWidgets(
    '20 corpus documents plus six long sources converge and paint identically',
    (tester) async {
      final runtime = await DemoRuntime.load();
      final cases = (runtime.catalog['stability'] as List)
          .cast<Map<String, dynamic>>()
          .toList();
      for (final batch
          in ((runtime.catalog['benchmark'] as Map)['batches'] as List)
              .cast<Map<String, dynamic>>()) {
        cases.add({
          'id': batch['id'],
          'markdown': (batch['paragraphs'] as List).join('\n\n'),
        });
      }
      for (final id in ['large', 'profile']) {
        cases.add({'id': id, 'markdown': runtime.catalog[id]});
      }
      final results = <Map<String, dynamic>>[];
      try {
        for (final entry in cases) {
          final source = entry['markdown'] as String;
          final config = runtime.config(300);
          final whole = await runtime.engine.build(source, config: config);
          final stream = await runtime.engine.createStream(
            config: config,
            schedulingPolicy: MarklineStreamSchedulingPolicy.adaptive,
          );
          MarklineDocument? current;
          MarklineDocument? finished;
          final showing = ValueNotifier<MarklineDocument?>(null);
          final scroll = ScrollController();
          final boundary = GlobalKey();
          final errors = <Object>[];
          var ready = false, publications = 0;
          try {
            await tester.pumpWidget(
              MaterialApp(
                home: Scaffold(
                  body: RepaintBoundary(
                    key: boundary,
                    child: SizedBox(
                      width: 332,
                      height: 520,
                      child: SingleChildScrollView(
                        controller: scroll,
                        padding: const EdgeInsets.all(16),
                        child: ValueListenableBuilder<MarklineDocument?>(
                          valueListenable: showing,
                          builder: (_, document, child) => document == null
                              ? const SizedBox.shrink()
                              : MarklineView(
                                  document: document,
                                  customViewBuilder: runtime.badge,
                                  // Offline fixture makes image decoding deterministic; this test does not validate remote URLs.
                                  imageProvider: (_) => const AssetImage(
                                    'assets/demo/card_forest.jpg',
                                  ),
                                  onSearchResults: (_) => ready = true,
                                  onError: (error, _) => errors.add(error),
                                ),
                        ),
                      ),
                    ),
                  ),
                ),
              ),
            );
            Future<void> show(MarklineDocument document) async {
              ready = false;
              showing.value = document;
              await until(tester, () => ready || errors.isNotEmpty);
              expect(
                errors,
                isEmpty,
                reason: '${entry['id']} paint preparation',
              );
              await tester.pumpAndSettle();
            }

            Future<Uint8List> pixels({required bool bottom}) async {
              if (scroll.hasClients)
                scroll.jumpTo(bottom ? scroll.position.maxScrollExtent : 0);
              await tester.pumpAndSettle();
              final box =
                  boundary.currentContext!.findRenderObject()!
                      as RenderRepaintBoundary;
              final image = await box.toImage(pixelRatio: 1);
              try {
                return (await image.toByteData(
                  format: ui.ImageByteFormat.rawRgba,
                ))!.buffer.asUint8List();
              } finally {
                image.dispose();
              }
            }

            await show(whole);
            final top = await pixels(bottom: false),
                bottom = await pixels(bottom: true);
            const sizes = [1, 2, 5, 11, 97, 257, 1024, 4096];
            final runes = source.runes.toList();
            var offset = 0, step = 0;
            while (offset < runes.length) {
              final end = (offset + sizes[step++ % sizes.length]).clamp(
                0,
                runes.length,
              );
              stream.setBuildDemand(true);
              final update = await stream.append(
                String.fromCharCodes(runes.sublist(offset, end)),
              );
              offset = end;
              if (update.document != null) {
                final old = current;
                current = update.document!;
                publications++;
                // Exercise intermediate incomplete-markup publications on the real Canvas.
                if (step % 4 == 0) {
                  await show(current);
                }
                old?.dispose();
              }
            }
            final finalUpdate = await stream.finish();
            finished = finalUpdate.document;
            expect(
              finished,
              isNotNull,
              reason: '${entry['id']} final publication',
            );
            final finalDocument = finished!;
            expect(
              finalDocument.source,
              source,
              reason: '${entry['id']} source',
            );
            expect(
              finalDocument.text,
              whole.text,
              reason: '${entry['id']} text',
            );
            expect(
              finalDocument.size.height,
              closeTo(whole.size.height, .001),
              reason: '${entry['id']} height',
            );
            await show(finalDocument);
            expect(
              await pixels(bottom: false),
              orderedEquals(top),
              reason: '${entry['id']} first-screen pixels',
            );
            expect(
              await pixels(bottom: true),
              orderedEquals(bottom),
              reason: '${entry['id']} last-screen pixels',
            );
            expect(publications, greaterThan(1));
            results.add({
              'id': entry['id'],
              'inputChunks': step,
              'publications': publications,
              'firstAndLastScreenMatch': true,
            });
            debugPrint('STABILITY ${entry['id']} passed ($step chunks)');
          } finally {
            await tester.pumpWidget(const SizedBox.shrink());
            showing.dispose();
            scroll.dispose();
            current?.dispose();
            finished?.dispose();
            stream.dispose();
            whole.dispose();
          }
        }
        report['longDocuments'] = results;
        binding.reportData = report;
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        runtime.engine.dispose();
      }
    },
    skip: const bool.fromEnvironment('MARKLINE_STABILITY_CHAT_ONLY'),
    timeout: const Timeout(Duration(minutes: 6)),
  );

  testWidgets(
    'QA preserves history and received source across resize, stop, clear and navigation',
    (tester) async {
      final base = await DemoRuntime.load();
      final nativeChat = base.catalog['chat'] as Map;
      final originalTurns = base.turns;
      // Use distinct native answers in one long reply, so resize occurs while receiving.
      final catalog = Map<String, dynamic>.of(base.catalog);
      catalog['chat'] = <String, dynamic>{
        ...nativeChat,
        'turns': [
          {
            'question': originalTurns.first['question'],
            'answer': originalTurns.map((t) => t['answer']).join('\n\n'),
          },
          originalTurns[1],
        ],
      };
      final runtime = DemoRuntime(catalog, base.engine, base.fonts);
      final ratio = tester.view.devicePixelRatio;
      void resize(double width) {
        tester.view.physicalSize = Size(width * ratio, 850 * ratio);
      }

      List<MarklineView> views() =>
          tester.widgetList<MarklineView>(find.byType(MarklineView)).toList();
      try {
        resize(360);
        await tester.pumpWidget(
          MaterialApp(home: DemoChatPage(runtime: runtime)),
        );
        await tester.tap(find.text('发送'));
        await until(
          tester,
          () => views().isNotEmpty && views().first.document.source.length > 35,
        );
        final prefix = views().first.document.source;
        final oldWidth = views().first.document.size.width;
        resize(540);
        await tester.pump();
        await until(
          tester,
          () =>
              views().isNotEmpty &&
              views().first.document.size.width > oldWidth + 100,
        );
        expect(views().first.document.source, startsWith(prefix));
        expect(
          find.text(originalTurns.first['question'] as String),
          findsOneWidget,
        );
        resize(360);
        await tester.pump();
        await until(
          tester,
          () =>
              views().isNotEmpty &&
              (views().first.document.size.width - oldWidth).abs() < .01 &&
              find.text('发送').hitTestable().evaluate().isNotEmpty,
        );
        await tester.tap(find.text('停止'));
        await until(
          tester,
          () => views().isNotEmpty && views().first.playbackFinal,
        );
        final stoppedSource = views().first.document.source;
        final full = await runtime.engine.build(
          stoppedSource,
          config: runtime.config(oldWidth),
        );
        try {
          expect(views().first.document.text, full.text);
        } finally {
          full.dispose();
        }
        await tester.tap(find.text('发送'));
        await tester.pump();
        await tester.tap(find.byTooltip('清空'));
        await tester.pump();
        await tester.pump(const Duration(milliseconds: 500));
        expect(
          find.text(originalTurns.first['question'] as String),
          findsNothing,
        );
        expect(find.byType(MarklineView), findsNothing);
        await tester.tap(find.text('发送'));
        await tester.pump();
        if (find.text('停止').evaluate().isNotEmpty)
          await tester.tap(find.text('停止'));
        await until(
          tester,
          () =>
              find.textContaining('已停止接收').evaluate().isNotEmpty ||
              (views().isNotEmpty && views().first.playbackFinal),
        );
        await tester.tap(find.byTooltip('清空'));
        await tester.pump();
        await tester.tap(find.text('发送'));
        await until(tester, () => views().isNotEmpty);
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump(const Duration(milliseconds: 500));
        expect(tester.takeException(), isNull);
        report['chatLifecycle'] = {
          'resizeRetainsSource': true,
          'stopConverges': true,
          'clearRejectsOldCallbacks': true,
          'disposeDuringStream': true,
          'stopDuringInitialization': true,
        };
        binding.reportData = report;
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        tester.view.resetPhysicalSize();
        base.engine.dispose();
      }
    },
    timeout: const Timeout(Duration(minutes: 2)),
  );
  testWidgets('standalone stream keeps its cursor through resize and pause', (
    tester,
  ) async {
    final runtime = await DemoRuntime.load();
    final ratio = tester.view.devicePixelRatio;
    void resize(double width) {
      tester.view.physicalSize = Size(width * ratio, 850 * ratio);
    }

    MarklineView? view() => find.byType(MarklineView).evaluate().isEmpty
        ? null
        : tester.widget<MarklineView>(find.byType(MarklineView).first);
    try {
      resize(360);
      await tester.pumpWidget(
        MaterialApp(
          home: DemoReaderPage(
            runtime: runtime,
            entry: const DemoEntry('stream', '流式渲染'),
          ),
        ),
      );
      await tester.pump();
      await tester.tap(find.byTooltip('播放'));
      await until(
        tester,
        () => view() != null && view()!.document.source.length > 35,
      );
      final prefix = view()!.document.source;
      final width = view()!.document.size.width;
      resize(540);
      await tester.pump();
      await until(
        tester,
        () => view() != null && view()!.document.size.width > width + 100,
      );
      expect(view()!.document.source, startsWith(prefix));
      resize(360);
      await tester.pump();
      await until(
        tester,
        () =>
            view() != null && (view()!.document.size.width - width).abs() < .01,
      );
      await tester.tap(find.byTooltip('暂停'));
      await tester.pump(const Duration(milliseconds: 200));
      final paused = view()!.document.source;
      await tester.pump(const Duration(milliseconds: 400));
      expect(view()!.document.source, paused);
      await tester.tap(find.byTooltip('继续'));
      await until(
        tester,
        () => view() != null && view()!.document.source.length > paused.length,
      );
      await tester.tap(find.byTooltip('重置'));
      await tester.pump();
      expect(find.byType(MarklineView), findsNothing);
      expect(tester.takeException(), isNull);
      report['standaloneStreamLifecycle'] = {
        'resizeRetainsSource': true,
        'pauseHoldsInput': true,
        'resumeAdvances': true,
        'resetClears': true,
      };
      binding.reportData = report;
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      tester.view.resetPhysicalSize();
      runtime.engine.dispose();
    }
  }, timeout: const Timeout(Duration(minutes: 2)));
}
