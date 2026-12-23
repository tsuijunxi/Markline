//
//  container_stream_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';

Future<void> waitForUiState(WidgetTester tester, bool Function() ready) async {
  final deadline = DateTime.now().add(const Duration(seconds: 30));
  while (!ready() && DateTime.now().isBefore(deadline)) {
    await tester.pump(const Duration(milliseconds: 50));
  }
  expect(ready(), isTrue, reason: 'Target UI did not reach the expected state');
}

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets('live container updates cross the target ABI and replace the view', (
    tester,
  ) async {
    final bytes = await rootBundle.load('assets/fonts/Roboto-Regular.ttf');
    final engine = await MarklineEngine.create(
      fonts: [MarklineFontAsset('Body', Uint8List.sublistView(bytes))],
    );
    const source =
        'Before.\n\n<business-card id="trip">\nopaque business HTML\n</business-card>\n\nAfter.';
    const original = MarklineContainerDefinition(
      tag: 'business-card',
      key: 'trip',
      markdown: 'Original **body**.',
      chromeInsets: MarklineInsets(top: 60, left: 12, bottom: 44, right: 12),
    );
    const changed = MarklineContainerDefinition(
      tag: 'business-card',
      key: 'trip',
      markdown:
          '# Updated body\n\nOpen the [new link](https://example.test/updated).',
      chromeInsets: MarklineInsets(top: 100, left: 12, bottom: 44, right: 12),
    );
    final style = MarklineLayoutStyle(
      headingFontScales: const [2, 1.375, 1.25, 1.125, 1, 1],
    );
    final stream = await engine.createStream(
      config: MarklineConfig(
        width: 280,
        customContainers: const [original],
        layoutStyle: style,
      ),
    );
    final documents = <MarklineDocument>[];
    final errors = <Object>[], links = <String>[];
    var businessTaps = 0;
    var ready = false;
    MarklineSelection? selection;
    final showing = ValueNotifier<MarklineDocument?>(null);
    Future<void> show(MarklineDocument document) async {
      ready = false;
      showing.value = document;
      await tester.pumpWidget(
        WidgetsApp(
          color: const Color(0xffffffff),
          onGenerateRoute: (settings) => PageRouteBuilder<void>(
            settings: settings,
            pageBuilder: (_, animation, secondaryAnimation) =>
                ValueListenableBuilder<MarklineDocument?>(
                  valueListenable: showing,
                  builder: (_, active, child) => DefaultTextStyle(
                    style: const TextStyle(
                      color: Color(0xff111111),
                      fontSize: 14,
                    ),
                    child: Align(
                      alignment: Alignment.topLeft,
                      child: Padding(
                        padding: const EdgeInsets.all(40),
                        child: MarklineView(
                          key: const ValueKey('live-card'),
                          document: active!,
                          containerBuilder: (_, info) =>
                              MarklineContainerChrome(
                                top: GestureDetector(
                                  behavior: HitTestBehavior.opaque,
                                  onTap: () => businessTaps++,
                                  child: const Center(
                                    child: Text('Business control'),
                                  ),
                                ),
                                bottom: const Center(
                                  child: Text('Business footer'),
                                ),
                              ),
                          onLink: (link) => links.add(link.url),
                          onSelectionChanged: (value) => selection = value,
                          onSearchResults: (_) => ready = true,
                          onError: (error, _) => errors.add(error),
                        ),
                      ),
                    ),
                  ),
                ),
          ),
        ),
      );
      await waitForUiState(tester, () => ready);
    }

    try {
      final initial = await stream.append(source);
      documents.add(initial.document!);
      await show(initial.document!);
      final originalState = tester.state(find.byType(MarklineView));
      await tester.tap(find.text('Business control'));
      await tester.pump();
      expect(businessTaps, 1);
      final definitions = <MarklineContainerDefinition>[changed];
      final pending = stream.updateContainers(definitions);
      definitions.clear();
      final updated = await pending;
      documents.add(updated.document!);
      expect(updated.revision, greaterThan(initial.revision));
      expect(updated.document!.source, source);
      expect(initial.document!.containers.single.bodyRect.top, 60);
      expect(updated.document!.containers.single.bodyRect.top, 100);
      // Update the mounted view in place, preserving its stable key.
      await show(updated.document!);
      await tester.tap(find.text('Business control'));
      await tester.pump();
      expect(businessTaps, 2);
      final match = (await updated.document!.findText(
        'new link',
      )).single.fragments.first.rect;
      final origin = tester.getTopLeft(find.byType(MarklineView));
      await tester.tapAt(origin + match.center);
      await tester.pump();
      expect(links, ['https://example.test/updated']);
      final reflowed = await updated.document!.relayoutToWidth(220);
      documents.add(reflowed);
      await show(reflowed);
      expect(tester.state(find.byType(MarklineView)), same(originalState));
      expect(tester.getSize(find.byType(MarklineView)).width, 220);
      expect(reflowed.containers.single.bodyRect.width, 196);
      expect(updated.document!.size.width, 280);
      final reflowedMatch = (await reflowed.findText(
        'new link',
      )).single.fragments.first.rect;
      await tester.tapAt(
        tester.getTopLeft(find.byType(MarklineView)) + reflowedMatch.center,
      );
      await tester.pump();
      expect(links.length, 2);
      final expectedClipboard = (await reflowed.selectAll()).text;
      final word = (await reflowed.findText(
        'Updated',
      )).first.fragments.first.rect;
      await tester.longPressAt(
        tester.getTopLeft(find.byType(MarklineView)) + word.center,
      );
      await waitForUiState(
        tester,
        () => find.text('Select all').evaluate().isNotEmpty,
      );
      await tester.tap(find.text('Select all'));
      await waitForUiState(tester, () => selection?.text == expectedClipboard);
      await tester.tap(find.text('Copy'));
      await waitForUiState(
        tester,
        () => find.text('Select all').evaluate().isEmpty,
      );
      final clipboard = await Clipboard.getData(Clipboard.kTextPlain);
      expect(clipboard?.text, expectedClipboard);

      expect(
        (await initial.document!.selectAll()).text,
        contains('Original body'),
      );
      final copied = (await updated.document!.selectAll()).text;
      expect(copied, contains('Before.'));
      expect(copied, contains('Updated body'));
      expect(copied, contains('After.'));
      expect(copied, isNot(contains('opaque business HTML')));
      await expectLater(
        stream.updateContainers(const [
          MarklineContainerDefinition(
            tag: 'business-card',
            key: 'missing',
            markdown: 'Invalid declaration',
          ),
        ]),
        throwsA(isA<MarklineException>()),
      );
      final appended = await stream.append('\n\nTail.');
      documents.add(appended.document!);
      expect(
        (await appended.document!.selectAll()).text,
        contains('Updated body'),
      );
      final finished = await stream.finish();
      documents.add(finished.document!);
      final whole = await engine.build(
        source + '\n\nTail.',
        config: MarklineConfig(
          width: 280,
          customContainers: const [changed],
          layoutStyle: style,
        ),
      );
      documents.add(whole);
      expect(finished.document!.size.height, whole.size.height);
      expect(
        (await finished.document!.selectAll()).text,
        (await whole.selectAll()).text,
      );
      expect(errors, isEmpty);
      expect(tester.takeException(), isNull);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      showing.dispose();
      for (final document in documents) {
        document.dispose();
      }
      stream.dispose();
      engine.dispose();
    }
  });
}
