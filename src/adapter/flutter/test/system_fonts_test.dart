import 'dart:io';
import 'dart:ui' as ui;
import 'package:flutter/rendering.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  testWidgets('system faces and color emoji paint after the engine is disposed', (
    tester,
  ) async {
    final engine = (await tester.runAsync(
      () => MarklineEngine.createSystemFonts(
        libraryPath: Platform.environment['MARKLINE_TEST_LIBRARY'],
      ),
    ))!;
    MarklineDocument? document;
    final errors = <Object>[];
    final boundary = GlobalKey();
    try {
      document = await tester.runAsync(
        () => engine.build(
          '# System fonts\n\nEnglish 中文 **粗体 Bold** *Italic*\n\n👩🏽‍💻 🇨🇳 👍🏻',
          config: const MarklineConfig(width: 300),
        ),
      );
      engine.dispose();
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: Center(
            child: RepaintBoundary(
              key: boundary,
              child: ColoredBox(
                color: const ui.Color(0xffffffff),
                child: MarklineView(
                  document: document!,
                  onError: (error, stack) => errors.add(error),
                ),
              ),
            ),
          ),
        ),
      );
      document.dispose();
      final deadline = DateTime.now().add(const Duration(seconds: 20));
      while (find.byType(CustomPaint).evaluate().isEmpty &&
          errors.isEmpty &&
          DateTime.now().isBefore(deadline)) {
        await tester.runAsync(
          () => Future<void>.delayed(const Duration(milliseconds: 10)),
        );
        await tester.pump();
      }
      expect(errors, isEmpty);
      expect(find.byType(CustomPaint), findsWidgets);
      await tester.pump();
      final render =
          boundary.currentContext!.findRenderObject()! as RenderRepaintBoundary;
      final image = (await tester.runAsync(() => render.toImage()))!;
      try {
        final pixels = (await tester.runAsync(
          () => image.toByteData(format: ui.ImageByteFormat.rawRgba),
        ))!;
        final data = pixels.buffer.asUint8List();
        var colored = 0;
        for (var i = 0; i < data.length; i += 4) {
          final r = data[i], g = data[i + 1], b = data[i + 2];
          final max = r > g ? (r > b ? r : b) : (g > b ? g : b);
          final min = r < g ? (r < b ? r : b) : (g < b ? g : b);
          if (data[i + 3] > 128 && max - min > 40) colored++;
        }
        expect(colored, greaterThan(100));
      } finally {
        image.dispose();
      }
    } finally {
      await tester.pumpWidget(const SizedBox());
      document?.dispose();
      engine.dispose();
    }
  }, skip: !Platform.isMacOS && !Platform.isIOS && !Platform.isAndroid);
}
