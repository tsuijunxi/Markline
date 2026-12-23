//
//  custom_view_test.dart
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

const badge = MarklineCustomViewDefinition(
  tag: 'badge',
  key: 'sku',
  width: 64,
  height: 18,
  depth: 6,
);
const source =
    'Before <badge id="sku" title="Offer" data-role="stripped" alt="Badge"/> after.\n\n| A | B |\n|---|---|\n| Cell | <badge id="sku" alt="Table badge"/> |\n';
void main() {
  test(
    'measured attachments survive workers, failure, relayout and stream disposal',
    () async {
      final engine = await selectionEngine();
      final documents = <MarklineDocument>[];
      final requests = <MarklineCustomViewMeasureContext>[];
      var fail = false, invalid = false;
      MarklineCustomViewSize measure(
        Map<String, String> attributes,
        MarklineCustomViewMeasureContext context,
      ) {
        expect(attributes['id'], 'sku');
        expect(context.fontSize, greaterThan(0));
        requests.add(context); // This must execute in this owning isolate.
        if (fail) throw StateError('Business sizing failed');
        final width = context.maxWidth > 0 ? context.maxWidth : 80.0;
        return MarklineCustomViewSize(
          invalid ? double.nan : width / 2,
          context.fontSize,
          3,
        );
      }

      final config = MarklineConfig(
        width: 240,
        customViews: [
          MarklineCustomViewDefinition(
            tag: 'badge',
            key: 'sku',
            measure: measure,
          ),
        ],
      );
      MarklineStream? stream;
      try {
        final doc = await engine.build(source, config: config);
        documents.add(doc);
        expect(requests, isNotEmpty);
        expect(doc.customViews, hasLength(2));
        final original = doc.customViews.first.rect;
        expect(original.height, closeTo(19, .001));
        expect(
          requests.any((c) => c.maxWidth > 0 && c.maxWidth < config.width),
          isTrue,
        );
        final narrow = await doc.relayoutToWidth(120);
        documents.add(narrow);
        expect(narrow.customViews.first.rect.width, lessThan(original.width));
        expect(doc.customViews.first.rect, original);
        final rebuilt = await doc.rebuildResources();
        documents.add(rebuilt);
        expect(
          rebuilt.customViews.map((v) => v.rect),
          doc.customViews.map((v) => v.rect),
        );
        fail = true;
        await expectLater(
          doc.relayoutToWidth(90),
          throwsA(isA<MarklineException>()),
        );
        fail = false;
        invalid = true;
        await expectLater(
          doc.relayoutToWidth(90),
          throwsA(isA<MarklineException>()),
        );
        invalid = false;
        stream = await engine.createStream(config: config);
        final update = await stream.append(source);
        documents.add(update.document!);
        final declarations = await stream.updateContainers([]);
        documents.add(declarations.document!);
        final finished = await stream.finish();
        documents.add(finished.document!);
        stream.dispose();
        stream = null;
        final retained = finished.document!;
        final afterDispose = await retained.relayoutToWidth(100);
        documents.add(afterDispose);
        expect(
          afterDispose.customViews.first.rect.width,
          lessThan(original.width),
        );
        expect(retained.customViews.first.rect, original);
        final fresh = await engine.build(source, config: config);
        documents.add(fresh);
        expect(fresh.customViews.first.rect, original);
        MarklineStream? cancelled;
        cancelled = await engine.createStream(
          config: MarklineConfig(
            width: 240,
            customViews: [
              MarklineCustomViewDefinition(
                tag: 'badge',
                key: 'sku',
                measure: (attributes, context) {
                  cancelled!.dispose();
                  return const MarklineCustomViewSize(40, 20);
                },
              ),
            ],
          ),
        );
        final stopped = await cancelled.append(source);
        expect(stopped.document, isNull);
        expect(stopped.published, isFalse);
        cancelled.dispose();
      } finally {
        stream?.dispose();
        for (final document in documents) document.dispose();
        engine.dispose();
      }
    },
  );
  test(
    'fixed custom views preserve native baseline, attributes and rebuild inputs',
    () async {
      final engine = await selectionEngine();
      final documents = <MarklineDocument>[];
      try {
        final document = await engine.build(
          source,
          config: const MarklineConfig(width: 240, customViews: [badge]),
        );
        documents.add(document);
        final views = document.customViews;
        expect(views, hasLength(2));
        expect(views.first.rect.width, 64);
        expect(views.first.rect.height, 24);
        expect(views.first.baseline - views.first.rect.top, closeTo(18, 0.001));
        expect(views.first.blockIdentifier, isEmpty);
        expect(views.last.blockIdentifier, isNotEmpty);
        expect(views.first.identifier, isNot(views.last.identifier));
        expect(views.first.attributes['title'], 'Offer');
        expect(views.first.attributes, isNot(contains('data-role')));
        expect(
          () => views.first.attributes['title'] = 'mutated',
          throwsUnsupportedError,
        );
        final rebuilt = await document.rebuildResources();
        documents.add(rebuilt);
        expect(rebuilt.customViews.first.rect, views.first.rect);
        final narrow = await document.relayoutToWidth(180);
        documents.add(narrow);
        final full = await engine.build(
          source,
          config: const MarklineConfig(width: 180, customViews: [badge]),
        );
        documents.add(full);
        expect(
          narrow.customViews.map((v) => v.rect),
          full.customViews.map((v) => v.rect),
        );
        await document.preparePlayback();
        final total = document.playbackFrame(double.infinity).total;
        var appeared = false;
        for (var progress = 0.0; progress <= total; progress += 0.25) {
          final frame = document.playbackFrame(progress);
          final pieces = frame.clips
              .map((clip) => clip.intersect(views.first.rect))
              .where((r) => !r.isEmpty)
              .toList();
          if (pieces.isEmpty) continue;
          final visible = pieces.reduce((a, b) => a.expandToInclude(b));
          expect(visible.width, closeTo(views.first.rect.width, 0.001));
          appeared = true;
        }
        expect(appeared, isTrue);
        final stream = await engine.createStream(
          config: const MarklineConfig(width: 240, customViews: [badge]),
        );
        try {
          const prefix = 'Before <badge id="sku"';
          final partial = await stream.append(prefix);
          documents.add(partial.document!);
          expect(partial.document!.text, isNot(contains('<badge')));
          expect(partial.document!.customViews, isEmpty);
          final first = await stream.append(source.substring(prefix.length));
          documents.add(first.document!);
          final changed = await stream.updateContainers(const []);
          documents.add(changed.document!);
          final finalUpdate = await stream.finish();
          documents.add(finalUpdate.document!);
          expect(
            finalUpdate.document!.customViews.map((v) => v.rect),
            views.map((v) => v.rect),
          );
          expect(
            changed.document!.customViews.first.attributes['title'],
            'Offer',
          );
        } finally {
          stream.dispose();
        }
        final boundary = await engine.createStream(
          config: const MarklineConfig(width: 240, customViews: [badge]),
        );
        try {
          final quoted = await boundary.append(
            'Before <badge id="sku" title="A > B"',
          );
          documents.add(quoted.document!);
          expect(quoted.document!.text, isNot(contains('<badge')));
          final comparison = await boundary.replace('A < b.');
          documents.add(comparison.document!);
          expect(comparison.document!.text, 'A < b.');
          final unknown = await boundary.replace('Literal <unknown title="x"');
          documents.add(unknown.document!);
          expect(unknown.document!.text, contains('<unknown'));
          final escaped = await boundary.replace(
            'Escaped ${String.fromCharCode(92)}<badge',
          );
          documents.add(escaped.document!);
          expect(escaped.document!.text, 'Escaped <badge');
        } finally {
          boundary.dispose();
        }
        for (final invalid in [-1.0, double.nan, 32769.0]) {
          await expectLater(
            engine.build(
              'x',
              config: MarklineConfig(
                width: 240,
                customViews: [
                  MarklineCustomViewDefinition(
                    tag: 'badge',
                    key: 'sku',
                    width: invalid,
                    height: 18,
                  ),
                ],
              ),
            ),
            throwsA(isA<MarklineException>()),
          );
        }
      } finally {
        for (final document in documents) document.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets(
    'custom UI mounts at native rectangles and scrolls with its hosted table',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      final widgetSource = source.replaceFirst(
        '| Cell |',
        '| ${'long_column_' * 18} |',
      );
      final document = (await tester.runAsync(
        () => engine.build(
          widgetSource,
          config: const MarklineConfig(width: 240, customViews: [badge]),
        ),
      ))!;
      final views = document.customViews;
      final errors = <Object>[];
      final taps = <String>[];
      var ready = false;
      try {
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: document,
              onSummaryChanged: (_) => ready = true,
              onError: (e, s) => errors.add(e),
              customViewBuilder: (context, view) => GestureDetector(
                key: ValueKey('custom-${view.identifier}'),
                onTap: () => taps.add(view.identifier),
                child: ColoredBox(
                  color: const Color(0xffec4899),
                  child: Center(
                    child: Text(view.attributes['alt'] ?? view.key),
                  ),
                ),
              ),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final root = tester.getTopLeft(find.byType(MarklineView));
        final first = find.byKey(ValueKey('custom-${views.first.identifier}'));
        expect(tester.getRect(first), views.first.rect.shift(root));
        await tester.tap(first);
        await tester.pump();
        expect(taps, [views.first.identifier]);
        expect(errors, isEmpty);
        final hosted = find.byKey(ValueKey('custom-${views.last.identifier}'));
        expect(hosted, findsOneWidget);
        final scroll = find.byType(SingleChildScrollView).last;
        final scrollState = tester.state<ScrollableState>(
          find.descendant(of: scroll, matching: find.byType(Scrollable)).last,
        );
        expect(scrollState.position.maxScrollExtent, greaterThan(0));
        final before = tester.getRect(hosted);
        final offset = scrollState.position.maxScrollExtent;
        scrollState.position.jumpTo(offset);
        await tester.pump();
        expect(
          tester.getRect(hosted).left,
          closeTo(before.left - offset, 0.001),
        );
        await tester.tap(hosted);
        await tester.pump();
        expect(taps.last, views.last.identifier);
        document
            .dispose(); // The mounted view owns its native publication reference.
        await tester.tap(first);
        await tester.pump();
        expect(taps, hasLength(3));
      } finally {
        await tester.pumpWidget(const SizedBox());
        document.dispose();
        engine.dispose();
      }
    },
  );
}
