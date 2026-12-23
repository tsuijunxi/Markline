//
//  activation_view_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;

void main() {
  testWidgets(
    'wrapped link semantics activate the native target instead of bounds center',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final document = (await tester.runAsync(
        () => engine.build(
          'WWWW [WWW x](https://example.test/wrapped) suffix',
          config: const MarklineConfig(width: 110),
        ),
      ))!;
      final semantics = tester.ensureSemantics();
      final calls = <MarklineLink>[];
      final origins = <MarklineEventOrigin>[];
      final errors = <Object>[];
      var ready = false;
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: document,
              onSearchResults: (_) => ready = true,
              onActivate: (event) {
                origins.add(event.origin);
                return MarklineEventDisposition.proceed;
              },
              onLink: calls.add,
              onError: (error, _) => errors.add(error),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        expect(find.semantics.byLabel('WWW x'), findsOneWidget);
        document
            .dispose(); // The mounted publication retains its reading identities.
        tester.semantics.tap(find.semantics.byLabel('WWW x'));
        await tester.pump();
        expect(calls.map((link) => link.url), ['https://example.test/wrapped']);
        expect(origins, [MarklineEventOrigin.accessibility]);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        semantics.dispose();
        document.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets(
    'view dispatches activation, honors prevention and releases events',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final doc = (await tester.runAsync(
        () => engine.build(
          '[Open](https://example.test/event)',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final rect = (await tester.runAsync(
        () => doc.findText('Open'),
      ))!.single.fragments.first.rect;
      MarklineActivation? observed;
      var prevent = true, ready = false, defaults = 0;
      final errors = <Object>[];
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: doc,
              onSearchResults: (_) => ready = true,
              onActivate: (event) {
                observed = event;
                return prevent
                    ? MarklineEventDisposition.preventDefault
                    : MarklineEventDisposition.proceed;
              },
              onDefaultAction: (event, decision) {
                expect(event.url, 'https://example.test/event');
                expect(decision.shouldExecute, isTrue);
                defaults++;
              },
              onError: (error, _) => errors.add(error),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final point =
            tester.getTopLeft(find.byType(MarklineView)) + rect.center;
        await tester.tapAt(point);
        await tester.pump();
        expect(observed?.origin, MarklineEventOrigin.touch);
        expect(defaults, 0);
        expect(() => doc.completeActivation(observed!), throwsStateError);
        prevent = false;
        await tester.tapAt(point);
        await tester.pump();
        expect(defaults, 1);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        doc.dispose();
        engine.dispose();
      }
    },
  );
}
