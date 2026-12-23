//
//  image_integration_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'dart:typed_data';
import 'dart:ui' as ui;
import 'package:flutter/rendering.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

Future<void> until(WidgetTester tester, bool Function() ready) async {
  final deadline = DateTime.now().add(const Duration(seconds: 20));
  while (!ready() && DateTime.now().isBefore(deadline)) {
    await tester.runAsync(
      () => Future<void>.delayed(const Duration(milliseconds: 10)),
    );
    await tester.pump();
  }
  expect(ready(), isTrue);
}

Future<MarklineEngine> engine() async {
  final library = Platform.environment['MARKLINE_TEST_LIBRARY'];
  if (library == null) throw StateError('Real native library is required');
  return MarklineEngine.create(
    libraryPath: library,
    fonts: [
      MarklineFontAsset(
        'Body',
        await File(
          '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
        ).readAsBytes(),
      ),
    ],
  );
}

void main() {
  testWidgets(
    'inline and table images decode, relayout and survive caller disposal',
    (tester) async {
      final e = await tester.runAsync(engine);
      const source =
          '[![Main photo](https://example.test/flutter-inline-photo.png)](https://example.test/details)\n\n'
          '| Photo | Note |\n|---|---|\n| ![Cell photo](https://example.test/flutter-cell-photo.png) | beside |\n\nAfter.';
      final first = await tester.runAsync(
        () => e!.build(source, config: const MarklineConfig(width: 240)),
      );
      final second = await tester.runAsync(
        () => e!.build(
          '$source\n\nAppended text.',
          config: const MarklineConfig(width: 240),
        ),
      );
      final originalHeight = first!.size.height;
      expect(first.images, hasLength(2));
      expect(
        first.images.first.url,
        'https://example.test/flutter-inline-photo.png',
      );
      expect(first.images.last.blockIdentifier, isNotEmpty);
      final bytes = await tester.runAsync(
        () => File('example/assets/markline-image.png').readAsBytes(),
      );
      final provider = MemoryImage(bytes!);
      final boundary = GlobalKey();
      final errors = <Object>[];
      final links = <MarklineLink>[];
      Widget view(MarklineDocument document) => Directionality(
        textDirection: TextDirection.ltr,
        child: Center(
          child: RepaintBoundary(
            key: boundary,
            child: ColoredBox(
              color: const ui.Color(0xffffffff),
              child: MarklineView(
                document: document,
                onLink: links.add,
                imageProvider: (_) => provider,
                onError: (error, stack) => errors.add(error),
              ),
            ),
          ),
        ),
      );
      final semantics = tester.ensureSemantics();
      try {
        await tester.pumpWidget(view(first));
        first.dispose();
        e!.dispose();
        await until(
          tester,
          () =>
              errors.isNotEmpty ||
              (find.byType(RawImage).evaluate().length == 2 &&
                  tester.getSize(find.byType(MarklineView)).height <
                      originalHeight - 20),
        );
        expect(errors, isEmpty);
        expect(find.semantics.byLabel('Main photo'), findsOne);
        expect(find.semantics.byLabel('Cell photo'), findsOne);
        await tester.tap(find.byType(RawImage).first);
        await tester.pump();
        expect(links.map((link) => link.url), ['https://example.test/details']);
        final originalImage = tester
            .widget<RawImage>(find.byType(RawImage).first)
            .image;
        expect(originalImage!.width, 192);
        final paint =
            boundary.currentContext!.findRenderObject()!
                as RenderRepaintBoundary;
        final screenshot = await tester.runAsync(() => paint.toImage());
        try {
          final pixels = await tester.runAsync(
            () => screenshot!.toByteData(format: ui.ImageByteFormat.rawRgba),
          );
          final data = pixels!.buffer.asUint8List();
          var blue = 0, orange = 0;
          for (var i = 0; i < data.length; i += 4) {
            if (data[i] < 80 && data[i + 1] < 120 && data[i + 2] > 180) blue++;
            if (data[i] > 220 &&
                data[i + 1] > 70 &&
                data[i + 1] < 160 &&
                data[i + 2] < 80)
              orange++;
          }
          expect(blue, greaterThan(500));
          expect(orange, greaterThan(500));
        } finally {
          screenshot?.dispose();
        }
        await tester.pumpWidget(view(second!));
        second.dispose();
        await until(
          tester,
          () =>
              errors.isNotEmpty ||
              (find.byType(RawImage).evaluate().length == 2 &&
                  find.semantics
                      .byLabel('Appended text.')
                      .evaluate()
                      .isNotEmpty &&
                  tester.getSize(find.byType(MarklineView)).height <
                      originalHeight),
        );
        expect(errors, isEmpty);
        expect(
          identical(
            tester.widget<RawImage>(find.byType(RawImage).first).image,
            originalImage,
          ),
          isTrue,
          reason: 'Appending text must retain the already decoded image',
        );
        await tester.pumpWidget(const SizedBox());
        expect(tester.takeException(), isNull);
      } finally {
        semantics.dispose();
        first.dispose();
        second?.dispose();
        e?.dispose();
      }
    },
  );

  testWidgets(
    'failed image exposes retry and can recover without a new document',
    (tester) async {
      final e = await tester.runAsync(engine);
      final document = await tester.runAsync(
        () => e!.build(
          '![Retry photo](https://example.test/flutter-retry-photo.png)',
          config: const MarklineConfig(width: 240),
        ),
      );
      final bytes = await tester.runAsync(
        () => File('example/assets/markline-image.png').readAsBytes(),
      );
      final good = MemoryImage(bytes!);
      final bad = MemoryImage(Uint8List.fromList([0, 1, 2]));
      var fail = true;
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          Directionality(
            textDirection: TextDirection.ltr,
            child: Center(
              child: MarklineView(
                document: document!,
                imageProvider: (_) => fail ? bad : good,
                onError: (error, stack) => errors.add(error),
              ),
            ),
          ),
        );
        document.dispose();
        await until(
          tester,
          () => find.text('Retry image').evaluate().isNotEmpty,
        );
        expect(errors, hasLength(1));
        fail = false;
        await tester.tap(find.text('Retry image'));
        await until(tester, () => find.byType(RawImage).evaluate().isNotEmpty);
        expect(find.text('Retry image'), findsNothing);
        expect(
          tester.widget<RawImage>(find.byType(RawImage)).image!.width,
          192,
        );
        await tester.pumpWidget(const SizedBox());
        expect(tester.takeException(), isNull);
      } finally {
        document?.dispose();
        e?.dispose();
      }
    },
  );
}
