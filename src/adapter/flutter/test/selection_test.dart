//
//  selection_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:convert';
import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  test(
    'selection shares native text/hosted geometry and owns detached results',
    () async {
      final engine = await MarklineEngine.create(
        libraryPath: Platform.environment['MARKLINE_TEST_LIBRARY']!,
        fonts: [
          MarklineFontAsset(
            'Body',
            await File(
              '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
            ).readAsBytes(),
          ),
          MarklineFontAsset(
            'Symbols',
            await File(
              Platform.environment['MARKLINE_TEST_FALLBACK_FONT']!,
            ).readAsBytes(),
          ),
        ],
      );
      const source =
          'Alpha **bold** café café.\n\n| A | B |\n|---|---|\n| cell | value |\n\n```txt\ncode last\n```\n';
      final document = await engine.build(
        source,
        config: const MarklineConfig(width: 240),
      );
      try {
        final all = await document.selectAll();
        expect(all.valid, isTrue);
        expect(all.text, contains('Alpha bold'));
        expect(all.text, contains('cell'));
        expect(all.text, contains('code last'));
        expect(all.text, isNot(contains('**')));
        expect(all.fragments.any((f) => f.blockIdentifier.isEmpty), isTrue);
        expect(all.fragments.any((f) => f.blockIdentifier.isNotEmpty), isTrue);
        expect(all.start.sourceOffset, greaterThanOrEqualTo(0));
        expect(all.end.sourceOffset, greaterThan(all.start.sourceOffset));
        final forward = await document.resolveSelection(
          all.start.rect.center,
          all.end.rect.center,
          clampToContent: true,
        );
        final backward = await document.resolveSelection(
          all.end.rect.center,
          all.start.rect.center,
          clampToContent: true,
        );
        expect(forward.text, all.text);
        expect(backward.text, all.text);
        expect(backward.backward, isTrue);
        final miss = await document.resolveSelection(
          const Offset(-1000, -1000),
          const Offset(-1000, -1000),
        );
        expect(miss.valid, isFalse);
        final accentMatches = await document.findText('café');
        final accent = accentMatches.last.fragments.first.rect;
        final word = await document.resolveSelection(
          accent.center,
          accent.center,
        );
        expect(word.text, 'café');
        final clusterMatches = await document.findText('é');
        final lastGlyph = clusterMatches.last.fragments.first.rect.center;
        final cluster = await document.resolveSelection(
          lastGlyph,
          lastGlyph,
          mode: MarklineSelectionMode.grapheme,
        );
        expect(cluster.text, 'é');
        expect(
          utf8.decode(
            utf8.encode(source).sublist(cluster.sourceStart, cluster.sourceEnd),
          ),
          'é',
        );
        await expectLater(
          document.resolveSelection(const Offset(double.nan, 0), Offset.zero),
          throwsA(isA<MarklineException>()),
        );
        final pending = document.selectAll();
        document.dispose();
        engine.dispose();
        expect((await pending).text, all.text);
        expect(() => all.fragments.clear(), throwsUnsupportedError);
        expect(all.start.rect.height, greaterThan(0));
        await expectLater(document.selectAll(), throwsStateError);
      } finally {
        document.dispose();
        engine.dispose();
      }
    },
  );
}
