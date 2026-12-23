//
//  custom_container_test.dart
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
  test(
    'queued declaration updates preserve source, style and old publications',
    () async {
      final engine = await selectionEngine();
      const source =
          'Before.\n\n<business-card id="trip">\nopaque\n</business-card>\n\nAfter.';
      const initial = MarklineContainerDefinition(
        tag: 'business-card',
        key: 'trip',
        markdown: 'Original body.',
        chromeInsets: MarklineInsets(top: 80, bottom: 40),
      );
      const changed = MarklineContainerDefinition(
        tag: 'business-card',
        key: 'trip',
        markdown: '# Updated body\n\nSecond paragraph.',
        chromeInsets: MarklineInsets(top: 160, bottom: 40),
      );
      final config = MarklineConfig(
        width: 240,
        customContainers: const [initial],
        layoutStyle: MarklineLayoutStyle(
          headingFontScales: const [2, 1.375, 1.25, 1.125, 1, 1],
        ),
      );
      final stream = await engine.createStream(config: config);
      final documents = <MarklineDocument>[];
      try {
        final first = await stream.append(source);
        documents.add(first.document!);
        final definitions = <MarklineContainerDefinition>[changed];
        final pending = stream.updateContainers(definitions);
        definitions.clear();
        final appended = stream.append('\n\nTail.');
        final updated = await pending;
        documents.add(updated.document!);
        final next = await appended;
        documents.add(next.document!);
        expect(updated.revision, greaterThan(first.revision));
        expect(updated.finalUpdate, isFalse);
        expect(updated.document!.containers.single.bodyRect.top, 160);
        expect(first.document!.containers.single.bodyRect.top, 80);
        expect(
          (await first.document!.selectAll()).text,
          contains('Original body'),
        );
        expect(
          (await updated.document!.selectAll()).text,
          contains('Updated body'),
        );
        expect((await next.document!.selectAll()).text, contains('Tail.'));
        await expectLater(
          stream.updateContainers(const [
            MarklineContainerDefinition(
              tag: 'business-card',
              key: 'trip',
              markdown: 'Invalid',
              chromeInsets: MarklineInsets(top: -1),
            ),
          ]),
          throwsA(isA<MarklineException>()),
        );
        await expectLater(
          stream.updateContainers(const [
            MarklineContainerDefinition(
              tag: 'business-card',
              key: 'missing',
              markdown: 'Missing',
            ),
          ]),
          throwsA(isA<MarklineException>()),
        );
        final finalUpdate = await stream.finish();
        documents.add(finalUpdate.document!);
        final full = await engine.build(
          source + '\n\nTail.',
          config: MarklineConfig(
            width: 240,
            customContainers: const [changed],
            layoutStyle: config.layoutStyle,
          ),
        );
        documents.add(full);
        expect(finalUpdate.document!.size.width, full.size.width);
        expect(finalUpdate.document!.size.height, full.size.height);
        expect(
          (await finalUpdate.document!.selectAll()).text,
          (await full.selectAll()).text,
        );
        final rebuilt = await updated.document!.rebuildResources();
        documents.add(rebuilt);
        expect(
          rebuilt.containers.single.rect,
          updated.document!.containers.single.rect,
        );
        await expectLater(
          stream.updateContainers(const [changed]),
          throwsStateError,
        );
      } finally {
        for (final doc in documents) {
          doc.dispose();
        }
        stream.dispose();
        engine.dispose();
      }
    },
  );
  test('image updates cannot change old container snapshots', () async {
    final engine = await selectionEngine();
    const source =
        'Before.\n\n<business-card id="snapshot">\nopaque\n</business-card>\n\nAfter.';
    final config = MarklineConfig(
      width: 240,
      customContainers: const [
        MarklineContainerDefinition(
          tag: 'business-card',
          key: 'snapshot',
          markdown:
              'Before image.\n\n![photo](https://example.test/card-snapshot-dart.png)\n\nAfter image.',
          chromeInsets: MarklineInsets(
            top: 40,
            left: 12,
            bottom: 24,
            right: 12,
          ),
        ),
      ],
    );
    final documents = <MarklineDocument>[];
    MarklineStream? stream;
    try {
      final whole = await engine.build(source, config: config);
      documents.add(whole);
      final expected = whole.containers.single;
      stream = await engine.createStream(config: config);
      final first = (await stream.append(source)).document!;
      documents.add(first);
      // Deliberately do not query first.containers before the later layout.
      first.publishImageSize(0, const MarklineSize(300, 100));
      final next = (await stream.append('\n\nTail.')).document!;
      documents.add(next);
      expect(next.containers.single.bodyRect, isNot(expected.bodyRect));
      expect(first.containers.single.bodyRect, expected.bodyRect);
      expect(first.containers.single.rect, expected.rect);
      next.dispose();
      stream.dispose();
      expect(first.containers.single.key, 'snapshot');
      expect(first.containers.single.bodyRect, expected.bodyRect);
    } finally {
      for (final document in documents) {
        document.dispose();
      }
      stream?.dispose();
      engine.dispose();
    }
  });
  testWidgets(
    'business chrome and Markdown share a document without capturing body gestures',
    (tester) async {
      final engine = (await tester.runAsync(selectionEngine))!;
      const source =
          'Before.\n\n<business-card id="trip">\nopaque business content\n</business-card>\n\nAfter.';
      const definition = MarklineContainerDefinition(
        tag: 'business-card',
        key: 'trip',
        markdown: 'Inside **body** and [link](https://example.test/card).',
        region: 'description',
        chromeInsets: MarklineInsets(top: 100, left: 12, bottom: 44, right: 12),
      );
      final config = MarklineConfig(
        width: 240,
        customContainers: const [definition],
      );
      final doc = (await tester.runAsync(
        () => engine.build(source, config: config),
      ))!;
      final rebuilt = (await tester.runAsync(doc.rebuildResources))!;
      final stream = (await tester.runAsync(
        () => engine.createStream(config: config),
      ))!;
      MarklineDocument? streamed;
      final container = doc.containers.single;
      final body = (await tester.runAsync(
        () => doc.findText('Inside'),
      ))!.single.fragments.first.rect;
      final link = (await tester.runAsync(
        () => doc.findText('link'),
      ))!.single.fragments.first.rect;
      var topTaps = 0, bottomTaps = 0, ready = false;
      MarklineSelection? selected;
      final links = <String>[], errors = <Object>[];
      try {
        expect(container.bodyRect.top, 100);
        expect(container.key, 'trip');
        expect(container.region, contains('/description'));
        expect(rebuilt.containers.single.rect, container.rect);
        final update = (await tester.runAsync(() => stream.append(source)))!;
        update.document!.dispose();
        streamed = (await tester.runAsync(stream.finish))!.document!;
        expect(streamed.containers.single.rect, container.rect);
        final all = (await tester.runAsync(doc.selectAll))!;
        expect(all.text, contains('Before.'));
        expect(all.text, contains('Inside body'));
        expect(all.text, contains('After.'));
        expect(all.text, isNot(contains('opaque business')));
        await tester.pumpWidget(
          selectionHost(
            MarklineView(
              document: doc,
              containerBuilder: (_, info) => MarklineContainerChrome(
                top: GestureDetector(
                  onTap: () => topTaps++,
                  child: const ColoredBox(
                    color: Color(0xff123456),
                    child: Center(child: Text('Gallery')),
                  ),
                ),
                bottom: GestureDetector(
                  onTap: () => bottomTaps++,
                  child: const Center(child: Text('Business action')),
                ),
              ),
              onLink: (value) => links.add(value.url),
              onSelectionChanged: (value) => selected = value,
              onSearchResults: (_) => ready = true,
              onError: (error, _) => errors.add(error),
            ),
          ),
        );
        await waitSelection(tester, () => ready);
        final origin = tester.getTopLeft(find.byType(MarklineView));
        await tester.tapAt(
          origin + container.rect.topLeft + const Offset(100, 40),
        );
        await tester.pump();
        expect(topTaps, 1);
        await tester.tap(find.text('Business action'));
        await tester.pump();
        expect(bottomTaps, 1);
        await tester.tapAt(origin + link.center);
        await tester.pump();
        expect(links, ['https://example.test/card']);
        await tester.longPressAt(origin + body.center);
        await waitSelection(tester, () => selected != null);
        expect(selected!.text, 'Inside');
        expect(topTaps, 1);
        expect(bottomTaps, 1);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        streamed?.dispose();
        stream.dispose();
        rebuilt.dispose();
        doc.dispose();
        engine.dispose();
      }
    },
  );
}
