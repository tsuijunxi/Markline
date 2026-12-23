//
//  search_navigation_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:ui' as ui;
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'search_highlight_test.dart' as fixture;

void main() {
  testWidgets(
    'active match reveals both table content and the ancestor viewport',
    (tester) async {
      final e = await tester.runAsync(fixture.engine);
      final paragraphs = List.generate(
        18,
        (i) => 'Paragraph $i describes a different part of a long document.',
      ).join('\n\n');
      final document = (await tester.runAsync(
        () => e!.build(
          'needle top.\n\n$paragraphs\n\n'
          '| Left | Right |\n|---|---|\n| a_very_long_unbreakable_column_heading_for_horizontal_scrolling | [needle](https://example.test/navigation) |\n\nneedle tail.',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final vertical = ScrollController();
      final viewportKey = GlobalKey();
      final results = <List<MarklineSearchMatch>>[];
      final links = <MarklineLink>[];
      final errors = <Object>[];
      Widget view(int active, {bool reveal = true}) => Directionality(
        textDirection: TextDirection.ltr,
        child: Center(
          child: SizedBox(
            key: viewportKey,
            width: 240,
            height: 180,
            child: SingleChildScrollView(
              controller: vertical,
              child: MarklineView(
                document: document,
                searchQuery: 'needle',
                activeSearchMatch: active,
                revealActiveSearchMatch: reveal,
                onSearchResults: results.add,
                onLink: links.add,
                onError: (error, stack) => errors.add(error),
              ),
            ),
          ),
        ),
      );
      try {
        await tester.pumpWidget(view(1));
        await fixture.until(
          tester,
          () => results.isNotEmpty && results.last.length == 3,
        );
        await tester.pumpAndSettle();
        final states = tester
            .stateList<ScrollableState>(find.byType(Scrollable))
            .toList();
        final horizontal = states
            .singleWhere((state) => state.widget.axis == Axis.horizontal)
            .position;
        expect(horizontal.pixels, greaterThan(0));
        expect(vertical.offset, greaterThan(0));
        final target = results.last[1].fragments.first;
        expect(target.blockIdentifier, isNotEmpty);
        final origin = tester.getTopLeft(find.byType(MarklineView));
        final visible =
            origin + target.rect.center - ui.Offset(horizontal.pixels, 0);
        expect(
          tester.getRect(find.byKey(viewportKey)).contains(visible),
          isTrue,
        );
        await tester.tapAt(visible);
        expect(links.single.url, 'https://example.test/navigation');
        final queryCount = results.length;
        await tester.pumpWidget(view(0));
        await tester.pumpAndSettle();
        expect(vertical.offset, lessThan(2));
        expect(
          results.length,
          queryCount,
        ); // Repainting/revealing does not search again.
        vertical.jumpTo(100);
        await tester.pumpWidget(view(99));
        await tester.pumpAndSettle();
        expect(vertical.offset, 100); // Out-of-range indices do not scroll.
        await tester.pumpWidget(view(0, reveal: false));
        await tester.pumpAndSettle();
        expect(vertical.offset, 100);
        expect(errors, isEmpty);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        vertical.dispose();
        document.dispose();
        e!.dispose();
      }
    },
  );

  testWidgets(
    'backward code reveal keeps the active glyph outside the fixed gutter',
    (tester) async {
      final e = await tester.runAsync(fixture.engine);
      final document = (await tester.runAsync(
        () => e!.build(
          '```txt\nneedle ${'long_gap_' * 30} needle\n```',
          config: const MarklineConfig(width: 240),
        ),
      ))!;
      final key = GlobalKey();
      final results = <List<MarklineSearchMatch>>[];
      Widget view(int active) => Directionality(
        textDirection: TextDirection.ltr,
        child: Center(
          child: RepaintBoundary(
            key: key,
            child: MarklineView(
              document: document,
              searchQuery: 'needle',
              activeSearchMatch: active,
              revealActiveSearchMatch: true,
              activeSearchHighlight: const ui.Color(0xff00ffff),
              onSearchResults: results.add,
            ),
          ),
        ),
      );
      try {
        await tester.pumpWidget(view(1));
        await fixture.until(
          tester,
          () => results.isNotEmpty && results.last.length == 2,
        );
        await tester.pumpAndSettle();
        final horizontal = tester
            .state<ScrollableState>(find.byType(Scrollable))
            .position;
        expect(horizontal.pixels, greaterThan(100));
        await tester.pumpWidget(view(0));
        await tester.pumpAndSettle();
        final point =
            results.last.first.fragments.first.rect.center -
            ui.Offset(horizontal.pixels, 0);
        expect(point.dx, greaterThanOrEqualTo(16));
        expect(await fixture.pixel(tester, key, point), [0, 255, 255, 255]);
      } finally {
        await tester.pumpWidget(const SizedBox.shrink());
        await tester.pump();
        document.dispose();
        e!.dispose();
      }
    },
  );
}
