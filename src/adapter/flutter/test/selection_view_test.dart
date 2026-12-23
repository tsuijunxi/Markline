//
//  selection_view_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'package:flutter/widgets.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

Future<MarklineEngine> selectionEngine() async => MarklineEngine.create(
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
Future<void> waitSelection(WidgetTester tester, bool Function() ready) async {
  final deadline = DateTime.now().add(const Duration(seconds: 15));
  while (!ready() && DateTime.now().isBefore(deadline)) {
    await tester.runAsync(
      () => Future<void>.delayed(const Duration(milliseconds: 10)),
    );
    await tester.pump();
  }
  expect(ready(), isTrue);
  await tester.pump();
}

Widget selectionHost(Widget child) => WidgetsApp(
  color: const Color(0xffffffff),
  onGenerateRoute: (settings) => PageRouteBuilder<void>(
    settings: settings,
    pageBuilder: (_, animation, secondaryAnimation) => DefaultTextStyle(
      style: const TextStyle(color: Color(0xff000000), fontSize: 14),
      child: Align(
        alignment: Alignment.topLeft,
        child: Padding(padding: const EdgeInsets.all(40), child: child),
      ),
    ),
  ),
);

void main() {
  testWidgets(
    'long press selects native word, select-all and copy use detached text',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final document = (await tester.runAsync(
        () => engine.build(
          'Alpha **bold** and last.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final matches = (await tester.runAsync(
        () => document.findText('Alpha'),
      ))!;
      MarklineSelection? selected;
      String? copied;
      var ready = false;
      final errors = <Object>[];
      tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
        SystemChannels.platform,
        (call) async {
          if (call.method == 'Clipboard.setData')
            copied = (call.arguments as Map)['text'] as String;
          return null;
        },
      );
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: document,
              onSearchResults: (_) => ready = true,
              onSelectionChanged: (s) => selected = s,
              onError: (e, _) => errors.add(e),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final origin = tester.getTopLeft(find.byType(MarklineView));
        await tester.longPressAt(
          origin + matches.single.fragments.first.rect.center,
        );
        await waitSelection(tester, () => selected != null);
        expect(selected!.text, 'Alpha');
        await tester.pumpAndSettle();
        expect(find.text('Select all'), findsOneWidget);
        await tester.tap(find.text('Select all'));
        await waitSelection(
          tester,
          () => selected?.text == 'Alpha bold and last.',
        );
        await tester.pumpAndSettle();
        await tester.tap(find.text('Copy'));
        await tester.pumpAndSettle();
        expect(copied, 'Alpha bold and last.');
        expect(selected, isNull);
        expect(find.text('Select all'), findsNothing);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
          SystemChannels.platform,
          null,
        );
        document.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets('keyboard select-all, copy and escape use native selection', (
    tester,
  ) async {
    final engine = (await tester.runAsync(selectionEngine))!;
    final document = (await tester.runAsync(
      () => engine.build(
        'Alpha **bold** and last.',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    final matches = (await tester.runAsync(() => document.findText('Alpha')))!;
    MarklineSelection? selected;
    String? copied;
    var ready = false;
    final errors = <Object>[];
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
      SystemChannels.platform,
      (call) async {
        if (call.method == 'Clipboard.setData')
          copied = (call.arguments as Map)['text'] as String;
        return null;
      },
    );
    try {
      await tester.pumpWidget(
        selectionHost(
          MarklineView(
            document: document,
            onSearchResults: (_) => ready = true,
            onSelectionChanged: (s) => selected = s,
            onError: (e, _) => errors.add(e),
          ),
        ),
      );
      await waitSelection(tester, () => ready);
      final origin = tester.getTopLeft(find.byType(MarklineView));
      await tester.longPressAt(
        origin + matches.single.fragments.first.rect.center,
      );
      await waitSelection(tester, () => selected != null);
      expect(selected!.text, 'Alpha');
      await tester.pumpAndSettle();
      expect(find.text('Select all'), findsOneWidget);
      await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
      await tester.sendKeyEvent(LogicalKeyboardKey.keyA);
      await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
      await waitSelection(
        tester,
        () => selected?.text == 'Alpha bold and last.',
      );
      await tester.pumpAndSettle();
      await tester.sendKeyEvent(LogicalKeyboardKey.escape);
      await tester.pump();
      expect(selected, isNull);
      await tester.sendKeyDownEvent(LogicalKeyboardKey.metaLeft);
      await tester.sendKeyEvent(LogicalKeyboardKey.keyA);
      await tester.sendKeyUpEvent(LogicalKeyboardKey.metaLeft);
      await waitSelection(
        tester,
        () => selected?.text == 'Alpha bold and last.',
      );
      await tester.sendKeyDownEvent(LogicalKeyboardKey.metaLeft);
      await tester.sendKeyEvent(LogicalKeyboardKey.keyC);
      await tester.sendKeyUpEvent(LogicalKeyboardKey.metaLeft);
      await tester.pumpAndSettle();
      expect(copied, 'Alpha bold and last.');
      expect(selected, isNull);
      expect(find.text('Select all'), findsNothing);
      expect(errors, isEmpty);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      await tester.pump();
      tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
        SystemChannels.platform,
        null,
      );
      document.dispose();
      engine.dispose();
    }
  });
  testWidgets(
    'hosted selection uses horizontal content offset and tracks its handles',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final document = (await tester.runAsync(
        () => engine.build(
          'Intro start.\n\n```txt\n${'prefix ' * 30} targetword\n```\n\nTail finish.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final matches = (await tester.runAsync(
        () => document.findText('targetword'),
      ))!;
      MarklineSelection? selected;
      var ready = false;
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: document,
              onSearchResults: (_) => ready = true,
              onSelectionChanged: (s) => selected = s,
              onError: (e, _) => errors.add(e),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final scroll = find.byType(SingleChildScrollView);
        await tester.drag(scroll, const Offset(-3000, 0));
        await tester.pumpAndSettle();
        final scrollable = tester.state<ScrollableState>(
          find.byType(Scrollable),
        );
        final origin = tester.getTopLeft(find.byType(MarklineView));
        final point =
            origin +
            matches.single.fragments.first.rect.center -
            Offset(scrollable.position.pixels, 0);
        expect(point.dx, inInclusiveRange(origin.dx, origin.dx + 240));
        await tester.longPressAt(point);
        await waitSelection(tester, () => selected != null);
        await tester.pumpAndSettle();
        expect(selected!.text, 'targetword');
        expect(selected!.start.blockIdentifier, isNotEmpty);
        final handle = find.byKey(
          const ValueKey((
            'markline-selection-handle',
            TextSelectionHandleType.left,
          )),
        );
        expect(handle, findsOneWidget);
        expect(
          tester.getTopLeft(handle).dx + 10,
          closeTo(
            origin.dx + selected!.start.rect.left - scrollable.position.pixels,
            0.6,
          ),
        );
        await tester.drag(scroll, const Offset(35, 0));
        await tester.pumpAndSettle();
        expect(selected, isNotNull);
        if (selected!.start.rect.left - scrollable.position.pixels < 240) {
          expect(
            tester.getTopLeft(handle).dx + 10,
            closeTo(
              origin.dx +
                  selected!.start.rect.left -
                  scrollable.position.pixels,
              0.6,
            ),
          );
        }
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        document.dispose();
        engine.dispose();
      }
    },
  );

  testWidgets(
    'selection handle scrolls the parent at its edge and stops after release',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final source = List.generate(
        40,
        (i) =>
            'Line$i contains distinct paragraph number $i with enough words to wrap.',
      ).join('\n\n');
      final document = (await tester.runAsync(
        () => engine.build(source, config: const MarklineConfig(width: 240)),
      ))!;
      final first = (await tester.runAsync(() => document.findText('Line0')))!;
      final controller = ScrollController();
      MarklineSelection? selected;
      var ready = false;
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          selectionHost(
            SizedBox(
              width: 240,
              height: 180,
              child: SingleChildScrollView(
                controller: controller,
                child: MarklineView(
                  document: document,
                  onSearchResults: (_) => ready = true,
                  onSelectionChanged: (s) => selected = s,
                  onError: (e, _) => errors.add(e),
                ),
              ),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final origin = tester.getTopLeft(find.byType(MarklineView));
        await tester.longPressAt(
          origin + first.single.fragments.first.rect.center,
        );
        await waitSelection(tester, () => selected != null);
        await tester.pumpAndSettle();
        final initial = selected!.sourceEnd;
        final endHandle = find.byKey(
          const ValueKey((
            'markline-selection-handle',
            TextSelectionHandleType.right,
          )),
        );
        expect(endHandle, findsOneWidget);
        final gesture = await tester.startGesture(tester.getCenter(endHandle));
        await gesture.moveBy(const Offset(2, 10));
        await tester.pump();
        await gesture.moveTo(origin + const Offset(225, 178));
        for (var i = 0; i < 8; i++) {
          await tester.pump(const Duration(milliseconds: 100));
          await tester.runAsync(
            () => Future<void>.delayed(const Duration(milliseconds: 10)),
          );
        }
        expect(controller.offset, greaterThan(0));
        await waitSelection(
          tester,
          () => selected != null && selected!.sourceEnd > initial,
        );
        await gesture.up();
        await tester.pump(const Duration(milliseconds: 150));
        final stopped = controller.offset;
        await tester.pump(const Duration(milliseconds: 600));
        expect(controller.offset, stopped);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        controller.dispose();
        document.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets(
    'drag selection crosses prose/table/code and its start handle can cross the end',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final document = (await tester.runAsync(
        () => engine.build(
          'Alpha **bold** start.\n\n| A | B |\n|---|---|\n| tablecell | row |\n\n```txt\ncodeTarget end\n```\n\nTail finish.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final alpha = (await tester.runAsync(() => document.findText('Alpha')))!;
      final code = (await tester.runAsync(
        () => document.findText('codeTarget'),
      ))!;
      final tail = (await tester.runAsync(() => document.findText('Tail')))!;
      MarklineSelection? selected;
      var ready = false;
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: document,
              onSearchResults: (_) => ready = true,
              onSelectionChanged: (s) => selected = s,
              onError: (e, _) => errors.add(e),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final origin = tester.getTopLeft(find.byType(MarklineView));
        final drag = await tester.startGesture(
          origin + alpha.single.fragments.first.rect.center,
        );
        await tester.pump(const Duration(milliseconds: 600));
        await waitSelection(tester, () => selected?.text == 'Alpha');
        await drag.moveTo(origin + code.single.fragments.first.rect.center);
        await waitSelection(
          tester,
          () => selected?.text.contains('codeTarget') == true,
        );
        expect(selected!.text, contains('tablecell'));
        expect(selected!.text, contains('bold'));
        expect(selected!.text, isNot(contains('**')));
        expect(
          selected!.fragments.any((f) => f.blockIdentifier.isEmpty),
          isTrue,
        );
        expect(
          selected!.fragments.any((f) => f.blockIdentifier.isNotEmpty),
          isTrue,
        );
        await drag.up();
        await tester.pumpAndSettle();
        final start = find.byKey(
          const ValueKey((
            'markline-selection-handle',
            TextSelectionHandleType.left,
          )),
        );
        final handleDrag = await tester.startGesture(tester.getCenter(start));
        await handleDrag.moveTo(
          origin + tail.single.fragments.first.rect.center,
        );
        await waitSelection(
          tester,
          () =>
              selected != null && selected!.sourceEnd > tail.single.sourceStart,
        );
        expect(
          selected!.sourceStart,
          greaterThanOrEqualTo(code.single.sourceEnd),
        );
        expect(selected!.backward, isFalse);
        expect(selected!.text, isNot(contains('Alpha')));
        await handleDrag.up();
        await tester.pumpAndSettle();
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        document.dispose();
        engine.dispose();
      }
    },
  );

  testWidgets('disabling selection rejects an in-flight gesture result', (
    tester,
  ) async {
    final engine = (await tester.runAsync(selectionEngine))!;
    final document = (await tester.runAsync(
      () =>
          engine.build('Alpha last.', config: const MarklineConfig(width: 240)),
    ))!;
    final matches = (await tester.runAsync(() => document.findText('Alpha')))!;
    final enabled = ValueNotifier<bool>(true);
    MarklineSelection? selected;
    var ready = false;
    try {
      await tester.pumpWidget(
        selectionHost(
          ValueListenableBuilder<bool>(
            valueListenable: enabled,
            builder: (_, active, child) => MarklineView(
              document: document,
              selectionEnabled: active,
              onSearchResults: (_) => ready = true,
              onSelectionChanged: (s) => selected = s,
            ),
          ),
        ),
      );
      await waitSelection(tester, () => ready);
      final point =
          tester.getTopLeft(find.byType(MarklineView)) +
          matches.single.fragments.first.rect.center;
      await tester.longPressAt(point);
      enabled.value = false;
      await tester.pump();
      await tester.runAsync(
        () => Future<void>.delayed(const Duration(milliseconds: 100)),
      );
      await tester.pumpAndSettle();
      expect(selected, isNull);
      expect(find.text('Select all'), findsNothing);
      await tester.longPressAt(point);
      await tester.runAsync(
        () => Future<void>.delayed(const Duration(milliseconds: 50)),
      );
      await tester.pumpAndSettle();
      expect(selected, isNull);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      await tester.pump();
      enabled.dispose();
      document.dispose();
      engine.dispose();
    }
  });
  testWidgets(
    'active drag leaving a scrolled code viewport keeps its content offset',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final document = (await tester.runAsync(
        () => engine.build(
          'Intro.\n\n```txt\n${'prefix ' * 30} targetword\n```\n\nTail.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final target = (await tester.runAsync(
        () => document.findText('targetword'),
      ))!;
      MarklineSelection? selected;
      var ready = false;
      var changes = 0;
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: document,
              onSearchResults: (_) => ready = true,
              onSelectionChanged: (s) {
                selected = s;
                changes++;
              },
              onError: (e, _) => errors.add(e),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final scroll = find.byType(SingleChildScrollView);
        await tester.drag(scroll, const Offset(-3000, 0));
        await tester.pumpAndSettle();
        final scrolling = tester.state<ScrollableState>(
          find.byType(Scrollable),
        );
        final origin = tester.getTopLeft(find.byType(MarklineView));
        final point =
            origin +
            target.single.fragments.first.rect.center -
            Offset(scrolling.position.pixels, 0);
        final drag = await tester.startGesture(point);
        await tester.pump(const Duration(milliseconds: 600));
        await waitSelection(tester, () => selected?.text == 'targetword');
        final before = changes;
        await drag.moveTo(Offset(origin.dx + 320, point.dy));
        await waitSelection(tester, () => changes > before);
        expect(
          selected!.backward,
          isFalse,
          reason:
              'Leaving the right viewport edge must not jump to a hidden prefix',
        );
        expect(selected!.sourceStart, target.single.sourceStart);
        expect(selected!.text, 'targetword');
        await drag.up();
        await tester.pumpAndSettle();
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        document.dispose();
        engine.dispose();
      }
    },
  );
}
