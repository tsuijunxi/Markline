//
//  rendering_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';
import 'package:markline_example/main.dart' as app;

Future<void> waitUntil(WidgetTester tester, bool Function() ready) async {
  final deadline = DateTime.now().add(const Duration(seconds: 40));
  while (!ready() && DateTime.now().isBefore(deadline)) {
    await tester.pump(const Duration(milliseconds: 50));
  }
  expect(
    ready(),
    isTrue,
    reason: 'Native rendering did not reach the expected state',
  );
}

String currentSource(WidgetTester tester) {
  final views = find.byType(MarklineView);
  if (views.evaluate().isEmpty) return '';
  // The sample releases a superseded document when scheduling its next frame.
  // Poll after the next pump if that release happened between observations.
  try {
    return tester.widget<MarklineView>(views).document.source;
  } on StateError {
    return '';
  }
}

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets(
    'whole document and timed streaming share content; code scrolls',
    (tester) async {
      app.main();
      await waitUntil(
        tester,
        () =>
            find.byTooltip('适配检查').evaluate().isNotEmpty ||
            find.byType(MarklineView).evaluate().isNotEmpty,
      );
      if (find.byTooltip('适配检查').evaluate().isNotEmpty) {
        await tester.tap(find.byTooltip('适配检查'));
        await tester.pump();
        await tester.pump(const Duration(milliseconds: 500));
      }
      await waitUntil(
        tester,
        () =>
            find.byType(MarklineView).evaluate().isNotEmpty &&
            find.byType(CustomPaint).evaluate().isNotEmpty,
      );
      final whole = currentSource(tester);
      expect(
        whole,
        contains('The final paragraph appears after the code block.'),
      );

      final horizontal = find.byWidgetPredicate(
        (widget) =>
            widget is SingleChildScrollView &&
            widget.scrollDirection == Axis.horizontal,
      );
      expect(horizontal, findsNWidgets(2));
      final code = horizontal.last;
      final state = tester.state<ScrollableState>(
        find.descendant(of: code, matching: find.byType(Scrollable)).first,
      );
      expect(state.position.maxScrollExtent, greaterThan(0));
      await tester.drag(code, const Offset(-140, 0));
      await tester.pumpAndSettle();
      expect(state.position.pixels, greaterThan(0));

      await tester.tap(find.text('Streaming'));
      await tester.pump();
      await waitUntil(tester, () {
        final source = currentSource(tester);
        return source.isNotEmpty && source != whole;
      });
      await waitUntil(tester, () => currentSource(tester) == whole);
      await tester.pumpAndSettle();
      expect(find.textContaining('MarklineException'), findsNothing);
      expect(tester.takeException(), isNull);
      expect(find.byType(CustomPaint), findsWidgets);
    },
  );
}
