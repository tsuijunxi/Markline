//
//  paint_integration_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'dart:ui' as ui;
import 'package:flutter/rendering.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  testWidgets('native paths paint pixels and hosted code/table layers scroll', (
    tester,
  ) async {
    final library = Platform.environment['MARKLINE_TEST_LIBRARY'];
    final fallback = Platform.environment['MARKLINE_TEST_FALLBACK_FONT'];
    if (library == null || fallback == null) {
      throw StateError('Real native library and fallback font are required.');
    }
    final engine = await tester.runAsync(
      () async => MarklineEngine.create(
        libraryPath: library,
        fonts: [
          MarklineFontAsset(
            'Body',
            await File(
              '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
            ).readAsBytes(),
          ),
          MarklineFontAsset('Symbols', await File(fallback).readAsBytes()),
        ],
      ),
    );
    const source =
        '# Native canvas\n\nA **bold** paragraph.\n\n'
        '| A | B |\n|---|---|\n| one | two |\n\n'
        '```json\n{"a_very_long_key_that_requires_horizontal_scrolling":123456789}\n```\n';
    final document = await tester.runAsync(
      () => engine!.build(source, config: const MarklineConfig(width: 240)),
    );
    final errors = <Object>[];
    final boundary = GlobalKey();
    final semantics = tester.ensureSemantics();
    try {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Center(
            child: RepaintBoundary(
              key: boundary,
              child: ColoredBox(
                color: const ui.Color(0xffffffff),
                child: MarklineView(
                  document: document!,
                  onError: (e, s) {
                    errors.add(e);
                  },
                ),
              ),
            ),
          ),
        ),
      );
      // Retention belongs to the view's preparation, not to the caller.
      document.dispose();
      final deadline = DateTime.now().add(const Duration(seconds: 15));
      while (find.byType(CustomPaint).evaluate().isEmpty &&
          errors.isEmpty &&
          DateTime.now().isBefore(deadline)) {
        await tester.runAsync(
          () => Future<void>.delayed(const Duration(milliseconds: 10)),
        );
        await tester.pump();
      }
      expect(errors, isEmpty);
      expect(find.byType(CustomPaint), findsWidgets);
      expect(find.byType(SingleChildScrollView), findsNWidgets(2));
      expect(find.semantics.byLabel('Native canvas'), findsOneWidget);
      expect(find.semantics.byLabel('A bold paragraph.'), findsOneWidget);
      expect(
        find.semantics.byLabel(
          RegExp('a_very_long_key_that_requires_horizontal_scrolling'),
        ),
        findsOneWidget,
      );
      final repaint =
          boundary.currentContext!.findRenderObject()! as RenderRepaintBoundary;
      final image = await tester.runAsync(() => repaint.toImage());
      try {
        final pixels = await tester.runAsync(
          () => image!.toByteData(format: ui.ImageByteFormat.rawRgba),
        );
        final bytes = pixels!.buffer.asUint8List();
        var ink = 0;
        for (var i = 0; i < bytes.length; i += 4) {
          if (bytes[i] < 180 && bytes[i + 1] < 180 && bytes[i + 2] < 180) ink++;
        }
        expect(ink, greaterThan(100));
      } finally {
        image?.dispose();
      }
      final scrolls = find.byType(SingleChildScrollView);
      final scroller = tester.state<ScrollableState>(
        find
            .descendant(of: scrolls.last, matching: find.byType(Scrollable))
            .first,
      );
      expect(scroller.position.maxScrollExtent, greaterThan(0));
      await tester.drag(scrolls.last, const Offset(-100, 0));
      await tester.pumpAndSettle();
      expect(scroller.position.pixels, greaterThan(0));
      expect(tester.takeException(), isNull);
      await tester.pumpWidget(const SizedBox());
    } finally {
      semantics.dispose();
      document?.dispose();
      engine?.dispose();
    }
  });
  final colorFont = Platform.environment['MARKLINE_TEST_COLOR_FONT'];
  testWidgets('bitmap color glyphs retain color on Flutter Canvas', (
    tester,
  ) async {
    final library = Platform.environment['MARKLINE_TEST_LIBRARY'];
    if (library == null) throw StateError('Real native library is required.');
    final engine = await tester.runAsync(
      () async => MarklineEngine.create(
        libraryPath: library,
        fonts: [
          MarklineFontAsset(
            'Body',
            await File(
              '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
            ).readAsBytes(),
          ),
          MarklineFontAsset('Emoji', await File(colorFont!).readAsBytes()),
        ],
      ),
    );
    final document = await tester.runAsync(
      () => engine!.build(
        'A 😀😀 👨‍👩‍👧‍👦 🇨🇳 B',
        config: const MarklineConfig(width: 320, fontSize: 24),
      ),
    );
    final errors = <Object>[];
    final boundary = GlobalKey();
    try {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Center(
            child: RepaintBoundary(
              key: boundary,
              child: ColoredBox(
                color: const ui.Color(0xffffffff),
                child: MarklineView(
                  document: document!,
                  onError: (error, stack) {
                    errors.add(error);
                  },
                ),
              ),
            ),
          ),
        ),
      );
      final deadline = DateTime.now().add(const Duration(seconds: 20));
      while (find.byType(CustomPaint).evaluate().isEmpty &&
          errors.isEmpty &&
          DateTime.now().isBefore(deadline)) {
        await tester.runAsync(
          () => Future<void>.delayed(const Duration(milliseconds: 10)),
        );
        await tester.pump();
      }
      expect(errors, isEmpty);
      expect(find.byType(CustomPaint), findsOneWidget);
      final repaint =
          boundary.currentContext!.findRenderObject()! as RenderRepaintBoundary;
      final image = await tester.runAsync(() => repaint.toImage());
      try {
        final pixels = await tester.runAsync(
          () => image!.toByteData(format: ui.ImageByteFormat.rawRgba),
        );
        final bytes = pixels!.buffer.asUint8List();
        var colored = 0;
        for (var i = 0; i < bytes.length; i += 4) {
          if ((bytes[i] - bytes[i + 1]).abs() > 45 ||
              (bytes[i + 1] - bytes[i + 2]).abs() > 45)
            colored++;
        }
        expect(colored, greaterThan(150));
        final artifacts = Platform.environment['MARKLINE_TEST_ARTIFACTS'];
        if (artifacts != null) {
          final png = await tester.runAsync(
            () => image!.toByteData(format: ui.ImageByteFormat.png),
          );
          await tester.runAsync(() async {
            await Directory(artifacts).create(recursive: true);
            await File(
              '$artifacts/color-emoji.png',
            ).writeAsBytes(png!.buffer.asUint8List());
          });
        }
      } finally {
        image?.dispose();
      }
      await tester.pumpWidget(const SizedBox());
    } finally {
      document?.dispose();
      engine?.dispose();
    }
  }, skip: colorFont == null);
}
