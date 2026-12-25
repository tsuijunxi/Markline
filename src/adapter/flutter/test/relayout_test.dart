import 'element_fixtures.dart';
//
//  relayout_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart' show selectionEngine;

void main() {
  test(
    'relayout preserves captured inputs and survives caller disposal',
    () async {
      final engine = await selectionEngine();
      const source =
          '# Heading\n\nA long paragraph with several words that wraps at a smaller width.\n\n<business-card id="trip">\nopaque\n</business-card>\n\n![photo](https://example.test/flutter-relayout.png)\n\nAfter.';
      final card = cardElement(
        tag: 'business-card',
        key: 'trip',
        markdown: '# Body\n\nBody with a [link](https://example.test/page).',
        chromeInsets: MarklineInsets(top: 40, left: 12, bottom: 24, right: 12),
      );
      final style = MarklineLayoutStyle(
        headingFontScales: const [2, 1.375, 1.25, 1.125, 1, 1],
        paragraphSpacing: 2,
      );
      final original = await engine.build(
        source,
        config: MarklineConfig(
          width: 240,
          layoutStyle: style,
          customElements: [card],
        ),
      );
      final documents = <MarklineDocument>[];
      MarklineStream? stream;
      try {
        original.publishImageSize(0, const MarklineSize(300, 100));
        final pending = original.relayoutToWidth(120);
        expect(original.size.width, 240);
        original.dispose();
        final narrow = await pending;
        documents.add(narrow);
        final whole = await engine.build(
          source,
          config: MarklineConfig(
            width: 120,
            layoutStyle: style,
            customElements: [card],
          ),
        );
        documents.add(whole);
        expect(narrow.size.width, 120);
        expect(narrow.size.height, whole.size.height);
        expect(narrow.source, source);
        expect(narrow.customElements.single.markdownRect.width, 96);
        expect(narrow.customElements.single.markdownRect.top, 40);
        expect((await narrow.selectAll()).text, (await whole.selectAll()).text);
        final rebuilt = await narrow.rebuildResources();
        documents.add(rebuilt);
        expect(rebuilt.size.width, 120);
        expect(rebuilt.size.height, narrow.size.height);
        for (final width in [0.0, 0.5, 32769.0, double.infinity, double.nan]) {
          await expectLater(narrow.relayoutToWidth(width), throwsArgumentError);
        }
        stream = await engine.createStream(
          config: MarklineConfig(
            width: 240,
            layoutStyle: style,
            customElements: [card],
          ),
        );
        final input = source + '\n\nPending [waiting](https://';
        final update = await stream.append(input);
        documents.add(update.document!);
        final visible = (await update.document!.selectAll()).text;
        final pendingNarrow = await update.document!.relayoutToWidth(120);
        documents.add(pendingNarrow);
        expect(pendingNarrow.source, input);
        expect((await pendingNarrow.selectAll()).text, visible);
        expect(visible, isNot(contains('https://')));
      } finally {
        stream?.dispose();
        original.dispose();
        for (final document in documents) {
          document.dispose();
        }
        engine.dispose();
      }
    },
  );
}
