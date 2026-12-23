//
//  alignment_test.dart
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
    'paragraph alignment survives publication, resource rebuild and relayout',
    () async {
      final engine = await selectionEngine();
      final documents = <MarklineDocument>[];
      const source = 'Short.';
      try {
        for (final alignment in MarklineAlignment.values) {
          final config = MarklineConfig(width: 240, alignment: alignment);
          final document = await engine.build(source, config: config);
          documents.add(document);
          final rect = (await document.findText(
            source,
          )).single.fragments.single.rect;
          final expectedX = alignment == MarklineAlignment.right
              ? 240 - rect.width
              : alignment == MarklineAlignment.center
              ? (240 - rect.width) / 2
              : 0.0;
          expect(rect.left, closeTo(expectedX, 0.001), reason: alignment.name);
          expect((await document.selectAll()).text, source);
          final rebuilt = await document.rebuildResources();
          documents.add(rebuilt);
          expect(
            (await rebuilt.findText(source)).single.fragments.single.rect,
            rect,
          );
          final narrow = await document.relayoutToWidth(180);
          documents.add(narrow);
          final full = await engine.build(
            source,
            config: MarklineConfig(width: 180, alignment: alignment),
          );
          documents.add(full);
          expect(
            (await narrow.findText(source)).single.fragments.single.rect,
            (await full.findText(source)).single.fragments.single.rect,
          );
          final stream = await engine.createStream(config: config);
          try {
            final first = await stream.append(source);
            if (first.document != null) documents.add(first.document!);
            final finalUpdate = await stream.finish();
            documents.add(finalUpdate.document!);
            expect(
              (await finalUpdate.document!.findText(
                source,
              )).single.fragments.single.rect,
              rect,
            );
          } finally {
            stream.dispose();
          }
        }
        const card = MarklineContainerDefinition(
          tag: 'business-card',
          key: 'trip',
          markdown: 'Body.',
          chromeInsets: MarklineInsets(left: 12, right: 12),
        );
        final cards = await engine.createStream(
          config: const MarklineConfig(
            width: 240,
            alignment: MarklineAlignment.center,
            customContainers: [card],
          ),
        );
        try {
          final first = await cards.append(
            '<business-card id="trip">\nopaque\n</business-card>',
          );
          documents.add(first.document!);
          final update = await cards.updateContainers(const [
            MarklineContainerDefinition(
              tag: 'business-card',
              key: 'trip',
              markdown: 'Updated body.',
              chromeInsets: MarklineInsets(left: 12, right: 12),
            ),
          ]);
          documents.add(update.document!);
          final body = update.document!.containers.single;
          final line = (await update.document!.findText(
            'Updated body.',
          )).single.fragments.single.rect;
          expect(
            line.left,
            closeTo(
              body.rect.left +
                  body.bodyRect.left +
                  (body.bodyRect.width - line.width) / 2,
              0.001,
            ),
          );
        } finally {
          cards.dispose();
        }
        final rtl = await engine.build(
          source,
          config: const MarklineConfig(width: 240, rightToLeft: true),
        );
        documents.add(rtl);
        final bounds = (await rtl.findText(
          source,
        )).single.fragments.single.rect;
        // Natural follows the first strong paragraph direction, independently
        // of the RTL container-default flag. This paragraph is Latin.
        expect(bounds.left, closeTo(0, 0.001));
        final right = await engine.build(
          source,
          config: const MarklineConfig(
            width: 240,
            rightToLeft: true,
            alignment: MarklineAlignment.right,
          ),
        );
        documents.add(right);
        expect(
          (await right.findText(source)).single.fragments.single.rect.right,
          closeTo(240, 0.001),
        );
      } finally {
        for (final document in documents) {
          document.dispose();
        }
        engine.dispose();
      }
    },
  );
}
