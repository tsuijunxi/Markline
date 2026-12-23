//
//  summary_view_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;

void main() {
  testWidgets('summary height follows decoded image resource layout', (
    tester,
  ) async {
    final engine = (await tester.runAsync(selectionEngine))!;
    final doc = (await tester.runAsync(
      () => engine.build(
        '![Preview](https://example.test/summary-layout-photo.png)\n\nSecond paragraph.\n\nTail.',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    final initial = (await tester.runAsync(() => doc.summarize(lineLimit: 1)))!;
    final bytes = (await tester.runAsync(
      () => File('example/assets/markline-image.png').readAsBytes(),
    ))!;
    final errors = <Object>[];
    MarklineDocument? rebuilt;
    try {
      await tester.pumpWidget(
        selectionHost(
          MarklineSummaryView(
            document: doc,
            lineLimit: 1,
            imageProvider: (_) => MemoryImage(bytes),
            onError: (e, _) => errors.add(e),
          ),
        ),
      );
      await waitSelection(
        tester,
        () =>
            find.text('Show more').evaluate().isNotEmpty &&
            (tester.getSize(find.byType(MarklineSummaryView)).height -
                        initial.contentHeight -
                        44)
                    .abs() >
                1,
      );
      rebuilt = (await tester.runAsync(doc.rebuildResources))!;
      final expected = (await tester.runAsync(
        () => rebuilt!.summarize(lineLimit: 1),
      ))!;
      expect(
        tester.getSize(find.byType(MarklineSummaryView)).height,
        closeTo(expected.contentHeight + 44, .01),
      );
      expect(errors, isEmpty);
      expect(tester.takeException(), isNull);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      rebuilt?.dispose();
      doc.dispose();
      engine.dispose();
    }
  });

  testWidgets(
    'summary clips to native height and restores document on expansion',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final doc = (await tester.runAsync(
        () => engine.build(
          'First **bold**.\n\nSecond paragraph.\n\nHidden tail.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final summary = (await tester.runAsync(
        () => doc.summarize(lineLimit: 1),
      ))!;
      final errors = <Object>[];
      final changes = <bool>[];
      final semantics = tester.ensureSemantics();
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineSummaryView(
              document: doc,
              lineLimit: 1,
              onExpandedChanged: changes.add,
              onError: (e, _) => errors.add(e),
            ),
          ),
        );
        await waitSelection(
          tester,
          () => find.text('Show more').evaluate().isNotEmpty,
        );
        expect(
          tester.getSize(find.byType(MarklineSummaryView)).height,
          closeTo(summary.contentHeight + 44, .01),
        );
        expect(
          tester
              .widget<MarklineView>(find.byType(MarklineView))
              .selectionEnabled,
          isFalse,
        );
        expect(find.bySemanticsLabel('First bold.'), findsOneWidget);
        await tester.tap(find.text('Show more'));
        await waitSelection(
          tester,
          () =>
              tester.getSize(find.byType(MarklineSummaryView)).height >
              summary.contentHeight + 44,
        );
        expect(find.text('Show less'), findsOneWidget);
        expect(
          tester
              .widget<MarklineView>(find.byType(MarklineView))
              .selectionEnabled,
          isTrue,
        );
        await tester.tap(find.text('Show less'));
        await tester.pump();
        expect(
          tester.getSize(find.byType(MarklineSummaryView)).height,
          closeTo(summary.contentHeight + 44, .01),
        );
        expect(changes, [true, false]);
        expect(errors, isEmpty);
        expect(tester.takeException(), isNull);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        semantics.dispose();
        doc.dispose();
        engine.dispose();
      }
    },
  );
}
