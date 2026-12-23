//
//  selection_actions_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/widgets.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;

void main() {
  testWidgets(
    'host actions clear first, deduplicate, wrap and reject old menus',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final first = (await tester.runAsync(
        () => engine.build(
          'Alpha **bold** and last.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final next = (await tester.runAsync(
        () => engine.build(
          'Delta final.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final review = MarklineSelectionAction(
        identifier: 'review',
        title: 'Review',
      );
      var actions = <MarklineSelectionAction>[
        review,
        MarklineSelectionAction(identifier: 'review', title: 'Duplicate'),
        for (var i = 0; i < 5; i++)
          MarklineSelectionAction(
            identifier: 'extra$i',
            title: 'Additional action $i',
          ),
      ];
      var document = first, ready = false, shouldThrow = false;
      late StateSetter updateHost;
      MarklineSelection? selected;
      final errors = <Object>[], calls = <(String, String)>[];
      var clipboardWrites = 0;
      tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
        SystemChannels.platform,
        (call) async {
          if (call.method == 'Clipboard.setData') clipboardWrites++;
          return null;
        },
      );
      try {
        await tester.pumpWidget(
          selectionHost(
            StatefulBuilder(
              builder: (_, update) {
                updateHost = update;
                return MarklineView(
                  document: document,
                  selectionActions: actions,
                  onSearchResults: (_) => ready = true,
                  onSelectionChanged: (value) => selected = value,
                  onSelectionAction: (id, text) {
                    expect(
                      selected,
                      isNull,
                      reason:
                          'Clear notification must precede business dispatch',
                    );
                    if (shouldThrow) throw StateError('business action failed');
                    calls.add((id, text));
                  },
                  onError: (error, _) => errors.add(error),
                );
              },
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        Future<void> selectWord(String word) async {
          final matches = (await tester.runAsync(
            () => document.findText(word),
          ))!;
          final origin = tester.getTopLeft(find.byType(MarklineView));
          await tester.longPressAt(
            origin + matches.single.fragments.first.rect.center,
          );
          await waitSelection(tester, () => selected?.text == word);
          await tester.pumpAndSettle();
        }

        VoidCallback oldAction() => tester
            .widget<GestureDetector>(
              find
                  .ancestor(
                    of: find.text('Review'),
                    matching: find.byType(GestureDetector),
                  )
                  .first,
            )
            .onTap!;

        await selectWord('Alpha');
        expect(find.text('Duplicate'), findsNothing);
        expect(find.text('Review'), findsOneWidget);
        final screen = tester.view.physicalSize / tester.view.devicePixelRatio;
        for (var i = 0; i < 5; i++) {
          final rect = tester.getRect(find.text('Additional action $i'));
          expect(rect.left, greaterThanOrEqualTo(0));
          expect(rect.right, lessThanOrEqualTo(screen.width));
        }
        await tester.tap(find.text('Select all'));
        await waitSelection(
          tester,
          () => selected?.text == 'Alpha bold and last.',
        );
        await tester.pumpAndSettle();
        await tester.tap(find.text('Review'));
        await tester.pumpAndSettle();
        expect(calls, [('review', 'Alpha bold and last.')]);
        expect(find.text('Review'), findsNothing);
        expect(clipboardWrites, 0);

        await selectWord('Alpha');
        final removed = oldAction();
        updateHost(() => actions = []);
        await tester.pumpAndSettle();
        expect(selected?.text, 'Alpha');
        removed();
        expect(calls.length, 1);
        expect(selected?.text, 'Alpha');
        updateHost(() => actions = [review]);
        await tester.pumpAndSettle();
        final obsolete = oldAction();
        updateHost(() {
          document = next;
          ready = false;
        });
        await waitSelection(tester, () => ready);
        await selectWord('Delta');
        obsolete();
        expect(calls.length, 1);
        expect(selected?.text, 'Delta');
        shouldThrow = true;
        await tester.tap(find.text('Review'));
        await tester.pumpAndSettle();
        expect(selected, isNull);
        expect(errors.single, isA<StateError>());
        expect(tester.takeException(), isNull);
        await selectWord('Delta');
        await tester.tap(find.text('Cancel'));
        await tester.pumpAndSettle();
        expect(selected, isNull);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
          SystemChannels.platform,
          null,
        );
        first.dispose();
        next.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets('expanded summary forwards host selection actions', (
    tester,
  ) async {
    final engine = (await tester.runAsync(selectionEngine))!;
    final doc = (await tester.runAsync(
      () => engine.build(
        '# Header\n\nAlpha body.\n\nLast paragraph.',
        config: const MarklineConfig(width: 240),
      ),
    ))!;
    final semantics = tester.ensureSemantics();
    final calls = <String>[];
    try {
      await tester.pumpWidget(
        selectionHost(
          MarklineSummaryView(
            document: doc,
            lineLimit: 1,
            initiallyExpanded: true,
            selectionActions: [
              MarklineSelectionAction(identifier: 'review', title: 'Review'),
            ],
            onSelectionAction: (id, text) => calls.add('$id:$text'),
          ),
        ),
      );
      await waitSelection(
        tester,
        () =>
            find.byType(MarklineView).evaluate().isNotEmpty &&
            tester.getSize(find.byType(MarklineView)).height > 0,
      );
      final word = (await tester.runAsync(
        () => doc.findText('Alpha'),
      ))!.single.fragments.first.rect;
      final origin = tester.getTopLeft(find.byType(MarklineView));
      await tester.longPressAt(origin + word.center);
      await waitSelection(
        tester,
        () => find.text('Review').evaluate().isNotEmpty,
      );
      await tester.tap(find.text('Review'));
      await tester.pumpAndSettle();
      expect(calls, ['review:Alpha']);
      await tester.tap(find.text('Show less'));
      await tester.pumpAndSettle();
      expect(
        tester.widget<MarklineView>(find.byType(MarklineView)).selectionEnabled,
        isFalse,
      );
      expect(find.text('Review'), findsNothing);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      semantics.dispose();
      doc.dispose();
      engine.dispose();
    }
  });
}
