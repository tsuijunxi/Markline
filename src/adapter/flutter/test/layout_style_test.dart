//
//  layout_style_test.dart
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
  testWidgets('request-local styles survive streams and resource rebuilds', (
    tester,
  ) async {
    final engine = (await tester.runAsync(selectionEngine))!;
    const source =
        '# Heading\n\nFirst paragraph.\n\nSecond paragraph.\n\n```txt\nA long code line that continues to the right.\n```\n\n> Quoted text.\n\n| A | B |\n|---|---|\n| Cell | Value |\n';
    final scales = <double>[2, 1.375, 1.25, 1.125, 1, 1];
    final style = MarklineLayoutStyle(
      headingFontScales: scales,
      paragraphSpacing: 3,
      codeLineNumbers: false,
      codeLanguage: true,
      codeCopyButton: true,
      quoteRuleWidth: 8,
      quoteContentInsets: const MarklineInsets(left: 24, top: 12, bottom: 12),
      tableCellInsets: const MarklineInsets(
        top: 12,
        left: 16,
        bottom: 12,
        right: 16,
      ),
      codeContentInsets: const MarklineInsets(
        top: 12,
        left: 20,
        bottom: 13,
        right: 20,
      ),
    );
    scales[0] = 1;
    expect(style.headingFontScales[0], 2);
    expect(() => style.headingFontScales[0] = 1, throwsUnsupportedError);
    final config = MarklineConfig(width: 240, layoutStyle: style);
    final doc = (await tester.runAsync(
      () => engine.build(source, config: config),
    ))!;
    final baseline = (await tester.runAsync(
      () => engine.build(source, config: const MarklineConfig(width: 240)),
    ))!;
    final rebuilt = (await tester.runAsync(doc.rebuildResources))!;
    final stream = (await tester.runAsync(
      () => engine.createStream(config: config),
    ))!;
    MarklineDocument? streamed;
    var ready = false;
    final errors = <Object>[];
    try {
      expect(doc.size.height, greaterThan(baseline.size.height));
      expect(rebuilt.size.height, doc.size.height);
      final customQuote = (await tester.runAsync(
        () => doc.findText('Quoted'),
      ))!.single;
      final defaultQuote = (await tester.runAsync(
        () => baseline.findText('Quoted'),
      ))!.single;
      expect(
        customQuote.fragments.first.rect.left,
        greaterThan(defaultQuote.fragments.first.rect.left),
      );
      final update = (await tester.runAsync(() => stream.append(source)))!;
      update.document!.dispose();
      streamed = (await tester.runAsync(stream.finish))!.document!;
      expect(streamed.size.height, doc.size.height);
      expect(streamed.text, doc.text);
      await tester.pumpWidget(
        selectionHost(
          MarklineView(
            document: rebuilt,
            onSearchResults: (_) => ready = true,
            onError: (e, _) => errors.add(e),
          ),
        ),
      );
      await waitSelection(tester, () => ready);
      expect(find.text('txt'), findsOneWidget);
      expect(find.text('Copy'), findsOneWidget);
      await tester.runAsync(
        () => expectLater(
          engine.build(
            source,
            config: MarklineConfig(
              width: 240,
              layoutStyle: MarklineLayoutStyle(codeFontScale: double.nan),
            ),
          ),
          throwsA(isA<MarklineException>()),
        ),
      );
      expect(
        () => MarklineLayoutStyle(headingFontScales: [1]),
        throwsArgumentError,
      );
      expect(errors, isEmpty);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      streamed?.dispose();
      stream.dispose();
      doc.dispose();
      baseline.dispose();
      rebuilt.dispose();
      engine.dispose();
    }
  });
}
