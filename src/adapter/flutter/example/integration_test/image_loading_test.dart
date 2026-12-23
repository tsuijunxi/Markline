//
//  image_loading_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';
import '../lib/demo_data.dart';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets(
    'demo provider renders bundled and network images inline and in tables',
    (tester) async {
      final runtime = await DemoRuntime.load();
      try {
        for (final url in [
          'assets/markline-image.png',
          'https://raw.githubusercontent.com/github/explore/main/topics/markdown/markdown.png',
          'https://picsum.photos/id/237/800/450',
          'https://www.markdownguide.org/assets/images/markdown-guide-og.jpg',
          'https://www.markdownguide.org/assets/images/tux.png',
        ]) {
          final errors = <Object>[];
          final document = await runtime.engine.build(
            '![Inline]($url)\n\n| Photo | Text |\n|---|---|\n| ![Cell]($url) | End |',
            config: runtime.config(320),
          );
          try {
            expect(document.images, hasLength(2));
            await tester.pumpWidget(
              WidgetsApp(
                color: const Color(0xffffffff),
                builder: (context, child) => MarklineView(
                  document: document,
                  imageProvider: runtime.image,
                  onError: (error, stack) => errors.add(error),
                ),
              ),
            );
            final end = DateTime.now().add(const Duration(seconds: 30));
            while (find.byType(RawImage).evaluate().length != 2 &&
                errors.isEmpty &&
                DateTime.now().isBefore(end)) {
              await tester.pump(const Duration(milliseconds: 100));
            }
            expect(errors, isEmpty, reason: 'Image loading failed for $url');
            expect(find.byType(RawImage), findsNWidgets(2));
            for (final image in tester.widgetList<RawImage>(
              find.byType(RawImage),
            )) {
              expect(image.image, isNotNull);
              expect(image.image!.width, greaterThan(0));
            }
            await tester.pumpWidget(const SizedBox.shrink());
            await tester.pump();
          } finally {
            document.dispose();
          }
        }
      } finally {
        runtime.engine.dispose();
      }
    },
  );
}
