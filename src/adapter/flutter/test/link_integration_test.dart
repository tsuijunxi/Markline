//
//  link_integration_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'dart:ui' as ui;
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  testWidgets('links use native hits, hosted content coordinates and semantics', (
    tester,
  ) async {
    final engine = await tester.runAsync(
      () async => MarklineEngine.create(
        libraryPath: Platform.environment['MARKLINE_TEST_LIBRARY']!,
        fonts: [
          MarklineFontAsset(
            'Body',
            await File(
              '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
            ).readAsBytes(),
          ),
        ],
      ),
    );
    const source =
        '[Open](https://example.test/main) plain\n\n'
        '| First | Second |\n|---|---|\n'
        '| a_very_long_unbreakable_column_heading_for_horizontal_scrolling | [Cell](https://example.test/cell) |';
    final document = (await tester.runAsync(
      () => engine!.build(source, config: const MarklineConfig(width: 240)),
    ))!;
    final calls = <MarklineLink>[];
    final errors = <Object>[];
    final points = <String, ui.Offset>{};
    // Sample actual native regions independently of Flutter's semantic bounds.
    for (double y = 2; y < document.size.height; y += 5) {
      for (double x = 2; x < 1000; x += 5) {
        final point = ui.Offset(x, y);
        final link = document.linkAt(point);
        if (link != null) points.putIfAbsent(link.url, () => point);
      }
    }
    expect(
      points.keys,
      containsAll(['https://example.test/main', 'https://example.test/cell']),
    );
    expect(document.linkAt(const ui.Offset(-1, -1)), isNull);
    final semantics = tester.ensureSemantics();
    try {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Center(
            child: MarklineView(
              document: document,
              onLink: calls.add,
              onError: (error, stack) => errors.add(error),
            ),
          ),
        ),
      );
      final deadline = DateTime.now().add(const Duration(seconds: 20));
      while (find.semantics.byLabel('Open').evaluate().isEmpty &&
          errors.isEmpty &&
          DateTime.now().isBefore(deadline)) {
        await tester.runAsync(
          () => Future<void>.delayed(const Duration(milliseconds: 10)),
        );
        await tester.pump();
      }
      expect(errors, isEmpty);
      final node = find.semantics.byLabel('Open').evaluate().single;
      expect(node.getSemanticsData().flagsCollection.isLink, isTrue);
      final origin = tester.getTopLeft(find.byType(MarklineView));
      document.dispose();
      engine!.dispose(); // The visible view owns its publication.
      await tester.tapAt(origin + points['https://example.test/main']!);
      await tester.pump();
      expect(calls.map((link) => link.url), ['https://example.test/main']);
      tester.semantics.tap(find.semantics.byLabel('Open'));
      expect(calls.map((link) => link.label), ['Open', 'Open']);
      await tester.tapAt(origin + const ui.Offset(235, 2));
      await tester.pump();
      expect(calls, hasLength(2));
      // Scroll the real hosted table, then activate its link in content space.
      final tableScroll = find.byType(SingleChildScrollView);
      expect(tableScroll, findsOneWidget);
      await tester.drag(tableScroll, const ui.Offset(-800, 0));
      await tester.pumpAndSettle();
      final scrollable = tester.state<ScrollableState>(find.byType(Scrollable));
      final cell = points['https://example.test/cell']!;
      final visible = origin + cell - ui.Offset(scrollable.position.pixels, 0);
      expect(visible.dx, inInclusiveRange(origin.dx, origin.dx + 240));
      await tester.tapAt(visible);
      await tester.pump();
      expect(calls.last.url, 'https://example.test/cell');
      expect(
        calls,
        hasLength(3),
      ); // No bubbling duplicate from the outer document.
      tester.semantics.tap(find.semantics.byLabel('Cell'));
      await tester.pump();
      expect(calls, hasLength(4));
      expect(calls.last.url, 'https://example.test/cell');
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      await tester.pump();
      semantics.dispose();
      document.dispose();
      engine!.dispose();
    }
  });
}
