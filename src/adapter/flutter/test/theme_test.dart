//
//  theme_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:ui' as ui;
import 'package:flutter/widgets.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;

void main() {
  testWidgets('theme reaches background and code glyph pixels', (tester) async {
    final engine = (await tester.runAsync(selectionEngine))!;
    final doc = (await tester.runAsync(
      () => engine.build(
        'Body foreground\n\n```txt\nColor sample\n```',
        config: MarklineConfig(
          width: 240,
          layoutStyle: MarklineLayoutStyle(
            codeLineNumbers: false,
            codeBackgroundColor: const ui.Color(0xff123456),
            codePlainColor: const ui.Color(0xffe21357),
          ),
        ),
      ),
    ))!;
    final key = GlobalKey();
    var ready = false;
    final errors = <Object>[];
    try {
      await tester.pumpWidget(
        selectionHost(
          RepaintBoundary(
            key: key,
            child: MarklineView(
              document: doc,
              foreground: const ui.Color(0xff00aa00),
              onSearchResults: (_) => ready = true,
              onError: (e, _) => errors.add(e),
            ),
          ),
        ),
      );
      await waitSelection(tester, () => ready);
      await tester.pump();
      final image = await tester.runAsync(
        () => (key.currentContext!.findRenderObject() as RenderRepaintBoundary)
            .toImage(),
      );
      final data = (await tester.runAsync(
        () => image!.toByteData(format: ui.ImageByteFormat.rawRgba),
      ))!;
      final bytes = data.buffer.asUint8List();
      var background = 0, glyph = 0, bodyGlyph = 0;
      for (var i = 0; i < bytes.length; i += 4) {
        if (bytes[i] == 0 && bytes[i + 1] == 0xaa && bytes[i + 2] == 0 && bytes[i + 3] == 255) bodyGlyph++;
        if (bytes[i] == 0x12 &&
            bytes[i + 1] == 0x34 &&
            bytes[i + 2] == 0x56 &&
            bytes[i + 3] == 255)
          background++;
        if (bytes[i] == 0xe2 &&
            bytes[i + 1] == 0x13 &&
            bytes[i + 2] == 0x57 &&
            bytes[i + 3] == 255)
          glyph++;
      }
      image!.dispose();
      expect(background, greaterThan(100));
      expect(glyph, greaterThan(0));
      expect(bodyGlyph, greaterThan(0));
      expect(errors, isEmpty);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      doc.dispose();
      engine.dispose();
    }
  });
}
