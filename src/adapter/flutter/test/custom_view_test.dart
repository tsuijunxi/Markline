import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;
import 'element_fixtures.dart';

const source =
    'Before <badge id="sku" title="Offer" alt="Badge"/> after.\n\n| A | B |\n|---|---|\n| Cell | <badge id="sku" alt="Table badge"/> |';
void main() {
  test(
    'measured elements preserve old geometry and degrade invalid products to readable text',
    () async {
      final engine = await selectionEngine();
      final documents = <MarklineDocument>[];
      var fail = false, invalid = false, calls = 0;
      final badge = badgeElement(
        key: 'sku',
        measure: (request, context) {
          calls++;
          expect(request.attributes['id'], 'sku');
          if (fail) throw StateError('Business measurement failed');
          return MarklineCustomElementSize(
            invalid
                ? double.nan
                : (context.maxWidth > 0 ? context.maxWidth / 2 : 80),
            context.fontSize,
            3,
          );
        },
      );
      try {
        final doc = await engine.build(
          source,
          config: MarklineConfig(width: 240, customElements: [badge]),
        );
        documents.add(doc);
        expect(doc.customElements, hasLength(2));
        expect(calls, greaterThan(0));
        final rect = doc.customElements.first.rect;
        final narrow = await doc.relayoutToWidth(120);
        documents.add(narrow);
        expect(narrow.customElements.first.rect.width, lessThan(rect.width));
        expect(doc.customElements.first.rect, rect);
        for (final mode in [0, 1]) {
          fail = mode == 0;
          invalid = mode == 1;
          final fallback = await doc.relayoutToWidth(90);
          documents.add(fallback);
          expect(fallback.customElements, isEmpty);
          expect(await fallback.findText('Badge'), isNotEmpty);
        }
        fail = false;
        invalid = false;
        final stream = await engine.createStream(
          config: MarklineConfig(width: 240, customElements: [badge]),
        );
        try {
          final update = await stream.append(source);
          documents.add(update.document!);
          final finish = await stream.finish();
          documents.add(finish.document!);
          expect(finish.document!.customElements, hasLength(2));
        } finally {
          stream.dispose();
        }
      } finally {
        for (final doc in documents) doc.dispose();
        engine.dispose();
      }
    },
  );
  test(
    'fixed elements retain source, baseline, distinct identities and captured providers',
    () async {
      final engine = await selectionEngine();
      final provider = badgeElement(key: 'sku');
      final doc = await engine.build(
        source,
        config: MarklineConfig(width: 240, customElements: [provider]),
      );
      try {
        final views = doc.customElements;
        expect(views, hasLength(2));
        expect(
          views.first.request.identifier,
          isNot(views.last.request.identifier),
        );
        expect(views.first.rect.width, 64);
        expect(views.first.rect.height, 24);
        expect(views.first.baseline - views.first.rect.top, closeTo(18, .01));
        expect(views.first.request.attributes['title'], 'Offer');
        expect(views.last.blockIdentifier, isNotEmpty);
        final pending = doc.relayoutToWidth(180);
        doc.dispose();
        final rebuilt = await pending;
        expect(rebuilt.customElements, hasLength(2));
        rebuilt.dispose();
      } finally {
        doc.dispose();
        engine.dispose();
      }
    },
  );
  testWidgets('custom UI mounts lazily and moves with its table viewport', (
    tester,
  ) async {
    late MarklineEngine engine;
    late MarklineDocument doc;
    var taps = 0;
    await tester.runAsync(() async {
      engine = await selectionEngine();
      doc = await engine.build(
        source,
        config: MarklineConfig(
          width: 240,
          customElements: [
            badgeElement(
              key: 'sku',
              factory: (context, host) => GestureDetector(
                key: ValueKey(
                  host.blockIdentifier.isEmpty
                      ? 'inline-element'
                      : 'table-element',
                ),
                onTap: () => taps++,
                child: const ColoredBox(color: Color(0xffec4899)),
              ),
            ),
          ],
        ),
      );
    });
    await tester.pumpWidget(selectionHost(MarklineView(document: doc)));
    await waitSelection(
      tester,
      () => find.byKey(const ValueKey('table-element')).evaluate().isNotEmpty,
    );
    await tester.tap(find.byKey(const ValueKey('inline-element')));
    expect(taps, 1);
    expect(tester.takeException(), isNull);
    await tester.pumpWidget(const SizedBox());
    doc.dispose();
    engine.dispose();
  });
}
