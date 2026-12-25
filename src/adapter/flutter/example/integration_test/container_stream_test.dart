import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';
import '../../test/element_fixtures.dart';

Future<void> waitForUiState(WidgetTester tester, bool Function() ready) async {
  final deadline = DateTime.now().add(const Duration(seconds: 30));
  while (!ready() && DateTime.now().isBefore(deadline))
    await tester.pump(const Duration(milliseconds: 50));
  expect(ready(), isTrue);
}

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets(
    'CustomElement updates cross the mobile ABI and retain old publications',
    (tester) async {
      final bytes = await rootBundle.load('assets/fonts/Roboto-Regular.ttf');
      final engine = await MarklineEngine.create(
        fonts: [MarklineFontAsset('Body', Uint8List.sublistView(bytes))],
      );
      const source =
          'Before.\n\n<business-card id="trip">opaque</business-card>\n\nAfter.';
      var taps = 0, ready = false;
      final links = <String>[], errors = <Object>[];
      Widget factory(BuildContext context, MarklineCustomElementHost host) =>
          Stack(
            children: [
              Positioned(
                left: 0,
                top: 0,
                width: host.rect.width,
                height: host.markdownRect.top,
                child: GestureDetector(
                  onTap: () => taps++,
                  behavior: HitTestBehavior.opaque,
                  child: const Center(child: Text('Business control')),
                ),
              ),
            ],
          );
      final initial = cardElement(
        markdown: 'Original **body**.',
        chromeInsets: const MarklineInsets(top: 60, left: 12, right: 12),
        factory: factory,
      );
      final changed = cardElement(
        markdown: '# Updated body\n\n[new link](https://example.test/updated)',
        chromeInsets: const MarklineInsets(top: 100, left: 12, right: 12),
        factory: factory,
      );
      final stream = await engine.createStream(
        config: MarklineConfig(width: 280, customElements: [initial]),
      );
      final documents = <MarklineDocument>[];
      final showing = ValueNotifier<MarklineDocument?>(null);
      try {
        final first = await stream.append(source);
        documents.add(first.document!);
        showing.value = first.document;
        final content = ValueListenableBuilder<MarklineDocument?>(
          valueListenable: showing,
          builder: (context, document, _) => document == null
              ? const SizedBox()
              : MarklineView(
                  document: document,
                  onLink: (link) => links.add(link.url),
                  onSearchResults: (_) => ready = true,
                  onError: (error, _) => errors.add(error),
                ),
        );
        await tester.pumpWidget(
          WidgetsApp(
            color: const Color(0xffffffff),
            onGenerateRoute: (_) => PageRouteBuilder(
              pageBuilder: (_, __, ___) =>
                  Align(alignment: Alignment.topLeft, child: content),
            ),
          ),
        );
        await waitForUiState(tester, () => ready);
        await tester.tap(find.text('Business control'));
        expect(taps, 1);
        final registrations = [changed];
        final pending = stream.updateCustomElements(registrations);
        registrations.clear();
        final next = await pending;
        documents.add(next.document!);
        expect(first.document!.customElements.single.markdownRect.top, 60);
        expect(next.document!.customElements.single.markdownRect.top, 100);
        ready = false;
        showing.value = next.document;
        await waitForUiState(tester, () => ready);
        expect(next.document!.text, contains('Updated body'));
        expect(next.document!.source, source);
        expect(errors, isEmpty);
        final finish = await stream.finish();
        documents.add(finish.document!);
        final narrow = await finish.document!.relayoutToWidth(220);
        documents.add(narrow);
        expect(narrow.customElements.single.markdownRect.width, 196);
      } finally {
        await tester.pumpWidget(const SizedBox());
        showing.dispose();
        stream.dispose();
        for (final document in documents) document.dispose();
        engine.dispose();
      }
    },
  );
}
