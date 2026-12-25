import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;
import 'element_fixtures.dart';

const source =
    'Before.\n\n<business-card id="trip">opaque</business-card>\n\nAfter.';
void main() {
  test(
    'provider updates preserve source, style and old publications',
    () async {
      final engine = await selectionEngine();
      final initial = cardElement(
        markdown: 'Original **body**.',
        chromeInsets: const MarklineInsets(top: 40, left: 12, right: 12),
      );
      final changed = cardElement(
        markdown: '# Updated body\n\nNew [link](https://example.test/new).',
        chromeInsets: const MarklineInsets(top: 80, left: 12, right: 12),
      );
      final stream = await engine.createStream(
        config: MarklineConfig(width: 240, customElements: [initial]),
      );
      final docs = <MarklineDocument>[];
      try {
        final first = await stream.append(source);
        docs.add(first.document!);
        final updates = [changed];
        final pending = stream.updateCustomElements(updates);
        updates.clear();
        final next = await pending;
        docs.add(next.document!);
        expect(first.document!.text, contains('Original body'));
        expect(next.document!.text, contains('Updated body'));
        expect(next.document!.source, source);
        expect(first.document!.customElements.single.markdownRect.top, 40);
        expect(next.document!.customElements.single.markdownRect.top, 80);
        final finish = await stream.finish();
        docs.add(finish.document!);
        expect(finish.finalUpdate, isTrue);
        await expectLater(
          stream.updateCustomElements([changed]),
          throwsStateError,
        );
      } finally {
        stream.dispose();
        for (final doc in docs) doc.dispose();
        engine.dispose();
      }
    },
  );
  test('image updates preserve retained container snapshots', () async {
    final engine = await selectionEngine();
    final card = cardElement(
      markdown:
          'Before image\n\n![Photo](https://example.test/card-new.png)\n\nAfter image',
      chromeInsets: const MarklineInsets(top: 40, bottom: 20),
    );
    final doc = await engine.build(
      source,
      config: MarklineConfig(width: 240, customElements: [card]),
    );
    try {
      final original = doc.customElements.single.rect;
      doc.publishImageSize(0, const MarklineSize(300, 100));
      final rebuilt = await doc.rebuildResources();
      expect(doc.customElements.single.rect, original);
      expect(rebuilt.customElements.single.rect.height, isNot(original.height));
      rebuilt.dispose();
    } finally {
      doc.dispose();
      engine.dispose();
    }
  });
  testWidgets(
    'business chrome excludes the engine owned Markdown body from hit testing',
    (tester) async {
      late MarklineEngine engine;
      late MarklineDocument doc;
      var taps = 0;
      final links = <String>[];
      await tester.runAsync(() async {
        engine = await selectionEngine();
        doc = await engine.build(
          source,
          config: MarklineConfig(
            width: 240,
            customElements: [
              cardElement(
                markdown: 'Body [link](https://example.test/card)',
                chromeInsets: const MarklineInsets(top: 60, bottom: 40),
                factory: (context, host) => GestureDetector(
                  onTap: () => taps++,
                  behavior: HitTestBehavior.opaque,
                  child: const ColoredBox(
                    color: Color(0xffdddddd),
                    key: ValueKey('card-chrome'),
                  ),
                ),
              ),
            ],
          ),
        );
      });
      await tester.pumpWidget(
        selectionHost(
          MarklineView(document: doc, onLink: (link) => links.add(link.url)),
        ),
      );
      await waitSelection(
        tester,
        () => find.byKey(const ValueKey('card-chrome')).evaluate().isNotEmpty,
      );
      final top = tester.getTopLeft(find.byKey(const ValueKey('card-chrome')));
      await tester.tapAt(top + const Offset(20, 20));
      expect(taps, 1);
      final result = await tester.runAsync(() => doc.findText('link'));
      final hit = result!.single.fragments.single.rect;
      await tester.tapAt(
        top + hit.center - doc.customElements.single.rect.topLeft,
      );
      expect(links, contains('https://example.test/card'));
      expect(taps, 1);
      await tester.pumpWidget(const SizedBox());
      doc.dispose();
      engine.dispose();
    },
  );
}
