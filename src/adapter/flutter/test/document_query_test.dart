//
//  document_query_test.dart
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
    'native summaries use visual bands and survive document disposal',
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
        ],
      );
      final document = await engine.build(
        'First **bold**.\n\nSecond paragraph.\n\nLast paragraph.',
        config: const MarklineConfig(width: 240),
      );
      try {
        final short = await document.summarize(lineLimit: 1);
        expect(short.text, 'First bold.');
        expect(short.truncated, isTrue);
        expect(short.lineCount, greaterThan(1));
        expect(short.contentHeight, lessThan(document.size.height));
        await expectLater(
          document.summarize(lineLimit: -1),
          throwsArgumentError,
        );
        final pending = document.summarize();
        document.dispose();
        final full = await pending;
        expect(full.truncated, isFalse);
        expect(full.lineCount, short.lineCount);
        expect(full.text, contains('Last paragraph.'));
      } finally {
        document.dispose();
        engine.dispose();
      }
    },
  );

  test(
    'background queries preserve native Unicode ranges and survive disposal',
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
          '# Alpha\n\n## Alpha\n\nStraße café café **needle** tail.\n\n'
          '| A | B |\n|---|---|\n| needle | other |\n\n```txt\nneedle\n```';
      final document = await engine.build(
        source,
        config: const MarklineConfig(width: 240),
      );
      try {
        final headingsFuture = document.headings();
        final matchesFuture = document.findText('needle');
        final foldedFuture = document.findText('STRASSE', caseSensitive: false);
        final canonicalFuture = document.findText('é');
        final limitedFuture = document.findText('needle', limit: 1);
        final emptyFuture = document.findText('');
        final zeroFuture = document.findText('needle', limit: 0);
        await expectLater(
          document.findText('needle', limit: -1),
          throwsArgumentError,
        );
        document.dispose();
        engine.dispose();
        final headings = await headingsFuture;
        expect(headings.map((heading) => heading.level), [1, 2]);
        expect(headings.map((heading) => heading.title), ['Alpha', 'Alpha']);
        expect(headings[0].identifier, isNot(headings[1].identifier));
        expect(headings[1].rect.top, greaterThan(headings[0].rect.top));
        final matches = await matchesFuture;
        expect(matches, hasLength(3));
        final encoded = utf8.encode(source);
        for (final match in matches) {
          expect(
            utf8.decode(encoded.sublist(match.sourceStart, match.sourceEnd)),
            'needle',
          );
          expect(match.text, 'needle');
          expect(match.fragments, isNotEmpty);
          expect(
            match.fragments.every(
              (fragment) => fragment.rect.width > 0 && fragment.rect.height > 0,
            ),
            isTrue,
          );
        }
        expect(
          matches.any(
            (match) => match.fragments.any((f) => f.blockIdentifier.isNotEmpty),
          ),
          isTrue,
        );
        expect((await foldedFuture).single.text, 'Straße');
        expect(await canonicalFuture, hasLength(2));
        expect(await limitedFuture, hasLength(1));
        expect(await emptyFuture, isEmpty);
        expect(await zeroFuture, isEmpty);
        expect(() => matches.clear(), throwsUnsupportedError);
        expect(() => matches.first.fragments.clear(), throwsUnsupportedError);
        await expectLater(document.headings(), throwsStateError);
        await expectLater(document.findText('needle'), throwsStateError);
      } finally {
        document.dispose();
        engine.dispose();
      }
    },
  );
}
