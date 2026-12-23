//
//  selection_controller_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;

void main() {
  testWidgets(
    'host selection commands share native text, handles and cancellation',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final first = (await tester.runAsync(
        () => engine.build(
          'Alpha **bold**.\n\n```txt\nhosted line\n```',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final next = (await tester.runAsync(
        () => engine.build(
          'Replacement final.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final controller = MarklineSelectionController(),
          other = MarklineSelectionController();
      var bound = controller, document = first, ready = false, enabled = true;
      final errors = <Object>[];
      final selections = <MarklineSelection?>[];
      late StateSetter updateHost;
      Widget host() => selectionHost(
        StatefulBuilder(
          builder: (_, update) {
            updateHost = update;
            return MarklineView(
              document: document,
              selectionController: bound,
              selectionEnabled: enabled,
              onSummaryChanged: (_) => ready = true,
              onSelectionChanged: selections.add,
              onError: (e, s) => errors.add(e),
            );
          },
        ),
      );
      Future<void> rebuild() async {
        updateHost(() {});
        await tester.pump();
      }

      Future<bool> select() async {
        bool? accepted;
        bound.selectAllText().then((value) => accepted = value);
        await waitSelection(tester, () => accepted != null);
        return accepted!;
      }

      try {
        expect(controller.isAttached, isFalse);
        expect(await controller.selectAllText(), isFalse);
        await tester.pumpWidget(host());
        await waitSelection(tester, () => ready);
        expect(controller.isAttached, isTrue);
        expect(await select(), isTrue);
        expect(controller.selectedText, contains('Alpha bold.'));
        expect(controller.selectedText, contains('hosted line'));
        expect(controller.selectedText, isNot(contains('```')));
        expect(selections.last!.fragments, isNotEmpty);
        expect(find.text('Copy'), findsOneWidget);
        controller.clearSelection();
        await tester.pump();
        expect(controller.selectedText, isEmpty);
        expect(selections.last, isNull);
        bool? cancelled;
        controller.selectAllText().then((value) => cancelled = value);
        controller.clearSelection();
        await waitSelection(tester, () => cancelled != null);
        expect(cancelled, isFalse);
        expect(controller.selectedText, isEmpty);
        bool? obsolete;
        controller.selectAllText().then((value) => obsolete = value);
        document = next;
        ready = false;
        await rebuild();
        await waitSelection(tester, () => ready && obsolete != null);
        expect(obsolete, isFalse);
        expect(controller.selectedText, isEmpty);
        expect(await select(), isTrue);
        expect(controller.selectedText, 'Replacement final.');
        bound = other;
        await rebuild();
        await tester.pump();
        expect(controller.isAttached, isFalse);
        expect(controller.selectedText, isEmpty);
        expect(other.isAttached, isTrue);
        expect(await select(), isTrue);
        enabled = false;
        await rebuild();
        await tester.pump();
        expect(await select(), isFalse);
        expect(other.selectedText, isEmpty);
        enabled = true;
        await rebuild();
        bool? removed;
        other.selectAllText().then((value) => removed = value);
        await tester.pumpWidget(const SizedBox());
        await waitSelection(tester, () => removed != null);
        expect(removed, isFalse);
        expect(other.isAttached, isFalse);
        expect(await other.selectAllText(), isFalse);
        expect(errors, isEmpty);
        other.dispose();
        expect(() => other.selectAllText(), throwsStateError);
      } finally {
        await tester.pumpWidget(const SizedBox());
        controller.dispose();
        other.dispose();
        first.dispose();
        next.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets(
    'summary controller rejects collapsed content and binds expanded content',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final document = (await tester.runAsync(
        () => engine.build(
          'First paragraph.\n\nSecond paragraph.\n\nThird paragraph.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final controller = MarklineSelectionController();
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineSummaryView(
              document: document,
              selectionController: controller,
              lineLimit: 1,
            ),
          ),
        );
        await waitSelection(
          tester,
          () => find.text('Show more').evaluate().isNotEmpty,
        );
        bool? collapsed;
        controller.selectAllText().then((value) => collapsed = value);
        await tester.pump();
        expect(collapsed, isFalse);
        await tester.tap(find.text('Show more'));
        await tester.pump();
        await waitSelection(
          tester,
          () =>
              find.byType(MarklineView).evaluate().isNotEmpty &&
              tester.getSize(find.byType(MarklineView)).height > 0,
        );
        bool? expanded;
        controller.selectAllText().then((value) => expanded = value);
        await waitSelection(tester, () => expanded != null);
        expect(expanded, isTrue);
        expect(controller.selectedText, contains('Third paragraph.'));
        controller.clearSelection();
        await tester.pump();
        await tester.tap(find.text('Show less'));
        await tester.pump();
        await waitSelection(
          tester,
          () => find.text('Show more').evaluate().isNotEmpty,
        );
        expect(controller.selectedText, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox());
        controller.dispose();
        document.dispose();
        engine.dispose();
      }
    },
  );
}
