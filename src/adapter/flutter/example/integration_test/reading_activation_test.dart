//
//  reading_activation_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';

void main() {
  final binding = IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets(
    'wrapped and hosted reading nodes activate their actual native targets',
    (tester) async {
      final bytes = await rootBundle.load('assets/fonts/Roboto-Regular.ttf');
      final engine = await MarklineEngine.create(
        fonts: [MarklineFontAsset('Body', Uint8List.sublistView(bytes))],
      );
      final document = await engine.build(
        'WWWW [WWW x](https://example.test/wrapped) suffix\n\n'
        '| First | Second |\n|---|---|\n'
        '| a_very_long_unbreakable_heading_for_horizontal_scrolling | [Cell](https://example.test/cell) |',
        config: const MarklineConfig(width: 110),
      );
      final semantics = tester.ensureSemantics();
      final links = <String>[],
          origins = <MarklineEventOrigin>[],
          errors = <Object>[];
      var ready = false;
      try {
        await tester.pumpWidget(
          WidgetsApp(
            color: const Color(0xffffffff),
            onGenerateRoute: (settings) => PageRouteBuilder<void>(
              settings: settings,
              pageBuilder: (_, animation, secondaryAnimation) => Align(
                alignment: Alignment.topLeft,
                child: Padding(
                  padding: const EdgeInsets.all(40),
                  child: MarklineView(
                    document: document,
                    onSearchResults: (_) => ready = true,
                    onActivate: (event) {
                      origins.add(event.origin);
                      return MarklineEventDisposition.proceed;
                    },
                    onLink: (link) => links.add(link.url),
                    onError: (error, _) => errors.add(error),
                  ),
                ),
              ),
            ),
          ),
        );
        final deadline = DateTime.now().add(const Duration(seconds: 30));
        while (!ready && errors.isEmpty && DateTime.now().isBefore(deadline)) {
          await tester.pump(const Duration(milliseconds: 50));
        }
        expect(ready, isTrue);
        expect(errors, isEmpty);
        document
            .dispose(); // The view owns the publication during target input.
        tester.semantics.tap(find.semantics.byLabel('WWW x'));
        await tester.pump();
        expect(links, ['https://example.test/wrapped']);
        await tester.drag(
          find.byType(SingleChildScrollView),
          const Offset(-2000, 0),
        );
        await tester.pumpAndSettle();
        tester.semantics.tap(find.semantics.byLabel('Cell'));
        await tester.pump();
        expect(links, [
          'https://example.test/wrapped',
          'https://example.test/cell',
        ]);
        expect(origins, [
          MarklineEventOrigin.accessibility,
          MarklineEventOrigin.accessibility,
        ]);
        expect(errors, isEmpty);
        binding.reportData = <String, dynamic>{
          'wrapped_link_semantic_activation': true,
          'hosted_link_semantic_activation_after_scroll': true,
          'caller_disposal_retains_visible_publication': true,
        };
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        semantics.dispose();
        document.dispose();
        engine.dispose();
      }
    },
  );
}
