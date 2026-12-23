//
//  search_highlight_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'dart:ui' as ui;
import 'package:flutter/rendering.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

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
Future<void> until(WidgetTester tester, bool Function() ready) async {
  final end = DateTime.now().add(const Duration(seconds: 20));
  while (!ready() && DateTime.now().isBefore(end)) {
    await tester.runAsync(
      () => Future<void>.delayed(const Duration(milliseconds: 10)),
    );
    await tester.pump();
  }
  expect(ready(), isTrue);
}

Future<List<int>> pixel(
  WidgetTester tester,
  GlobalKey key,
  ui.Offset point,
) async {
  final boundary =
      key.currentContext!.findRenderObject()! as RenderRepaintBoundary;
  final image = (await tester.runAsync(() => boundary.toImage(pixelRatio: 1)))!;
  try {
    final bytes = (await tester.runAsync(
      () => image.toByteData(format: ui.ImageByteFormat.rawRgba),
    ))!;
    final index = (point.dy.floor() * image.width + point.dx.floor()) * 4;
    return [for (var i = 0; i < 4; i++) bytes.getUint8(index + i)];
  } finally {
    image.dispose();
  }
}

void main() {
  testWidgets(
    'highlights follow native table geometry without intercepting links',
    (tester) async {
      final e = await tester.runAsync(engine);
      final document = (await tester.runAsync(
        () => e!.build(
          '[needle](https://example.test/highlight-main) plain\n\n'
          '| Left | Right |\n|---|---|\n'
          '| a_very_long_unbreakable_column_heading_for_horizontal_scrolling | [needle](https://example.test/highlight-cell) |',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final key = GlobalKey();
      final results = <List<MarklineSearchMatch>>[];
      final links = <MarklineLink>[];
      final errors = <Object>[];
      Widget view(String query, int active) => Directionality(
        textDirection: TextDirection.ltr,
        child: Center(
          child: RepaintBoundary(
            key: key,
            child: ColoredBox(
              color: const ui.Color(0xffffffff),
              child: MarklineView(
                document: document,
                searchQuery: query,
                activeSearchMatch: active,
                searchHighlight: const ui.Color(0xffff00ff),
                activeSearchHighlight: const ui.Color(0xff00ffff),
                onSearchResults: results.add,
                onLink: links.add,
                onError: (error, stack) => errors.add(error),
              ),
            ),
          ),
        ),
      );
      try {
        await tester.pumpWidget(view('needle', 0));
        await until(
          tester,
          () => results.isNotEmpty && results.last.length == 2,
        );
        expect(errors, isEmpty);
        final root = results.last.first.fragments.single.rect.center;
        final table = results.last.last.fragments.single.rect.center;
        expect(results.last.last.fragments.single.blockIdentifier, isNotEmpty);
        expect(await pixel(tester, key, root), [0, 255, 255, 255]);
        final origin = tester.getTopLeft(find.byType(MarklineView));
        await tester.tapAt(origin + root);
        expect(links.single.url, 'https://example.test/highlight-main');
        await tester.drag(
          find.byType(SingleChildScrollView),
          const ui.Offset(-800, 0),
        );
        await tester.pumpAndSettle();
        final scrollable = tester.state<ScrollableState>(
          find.byType(Scrollable),
        );
        final offset = scrollable.position.pixels;
        final visible = table - ui.Offset(offset, 0);
        expect(visible.dx, inInclusiveRange(0, 240));
        expect(await pixel(tester, key, visible), [255, 0, 255, 255]);
        await tester.tapAt(origin + visible);
        expect(links.last.url, 'https://example.test/highlight-cell');
        await tester.pumpWidget(view('needle', 1));
        expect(scrollable.position.pixels, offset);
        expect(await pixel(tester, key, visible), [0, 255, 255, 255]);
        expect(await pixel(tester, key, root), [255, 0, 255, 255]);
        // Replace an in-flight query before allowing its worker result back in.
        await tester.pumpWidget(view('plain', 0));
        await tester.pumpWidget(view('does not exist', 0));
        await until(tester, () => results.last.isEmpty);
        expect(await pixel(tester, key, root), isNot([255, 0, 255, 255]));
        expect(await pixel(tester, key, visible), isNot([0, 255, 255, 255]));
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        document.dispose();
        e!.dispose();
      }
    },
  );

  testWidgets(
    'decoded image relayout re-queries highlight positions after caller disposal',
    (tester) async {
      final e = await tester.runAsync(engine);
      final document = (await tester.runAsync(
        () => e!.build(
          '![photo](https://example.test/highlight-reflow.png)\n\nneedle',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final originalHeight = document.size.height;
      final originalMatches = (await tester.runAsync(
        () => document.findText('needle'),
      ))!;
      final bytes = (await tester.runAsync(
        () => File('example/assets/markline-image.png').readAsBytes(),
      ))!;
      final key = GlobalKey();
      final results = <List<MarklineSearchMatch>>[];
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          Directionality(
            textDirection: TextDirection.ltr,
            child: Center(
              child: RepaintBoundary(
                key: key,
                child: MarklineView(
                  document: document,
                  searchQuery: 'needle',
                  activeSearchMatch: 0,
                  activeSearchHighlight: const ui.Color(0xff00ffff),
                  imageProvider: (_) => MemoryImage(bytes),
                  onSearchResults: results.add,
                  onError: (error, stack) => errors.add(error),
                ),
              ),
            ),
          ),
        );
        document.dispose();
        e!.dispose();
        await until(
          tester,
          () =>
              results.isNotEmpty &&
              results.last.length == 1 &&
              tester.getSize(find.byType(MarklineView)).height <
                  originalHeight - 20 &&
              results.last.single.fragments.single.rect.top <
                  originalMatches.single.fragments.single.rect.top - 20,
        );
        final rect = results.last.single.fragments.single.rect;
        final newHeight = tester.getSize(find.byType(MarklineView)).height;
        expect(
          originalMatches.single.fragments.single.rect.top - rect.top,
          closeTo(originalHeight - newHeight, 1),
        );
        expect(await pixel(tester, key, rect.center), [0, 255, 255, 255]);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        document.dispose();
        e!.dispose();
      }
    },
  );
}
