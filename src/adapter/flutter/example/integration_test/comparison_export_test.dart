//
//  comparison_export_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/23/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:convert';
import 'dart:io';
import 'dart:ui' as ui;
// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';
import '../lib/demo_data.dart';

void main() {
  final binding = IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets('export common corpus geometry and real Canvas viewports', (
    tester,
  ) async {
    final runtime = await DemoRuntime.load();
    final rows = <Map<String, Object?>>[];
    final bytes = await rootBundle.load(
      'assets/demo/render_corpus_fixture.png',
    );
    final codec = await ui.instantiateImageCodec(
      bytes.buffer.asUint8List(bytes.offsetInBytes, bytes.lengthInBytes),
    );
    final frame = await codec.getNextFrame();
    final size = MarklineSize(
      frame.image.width.toDouble(),
      frame.image.height.toDouble(),
    );
    frame.image.dispose();
    codec.dispose();
    try {
      for (final entry
          in (runtime.catalog['stability'] as List)
              .cast<Map<String, dynamic>>()) {
        final source = entry['markdown'] as String;
        var document = await runtime.engine.build(
          source,
          config: MarklineConfig(width: 360, fontFamily: runtime.fontFamily),
        );
        final errors = <Object>[];
        try {
          var changed = false;
          for (final image in document.images) {
            changed = document.publishImageSize(image.index, size) || changed;
          }
          if (changed) {
            final next = await document.rebuildResources();
            document.dispose();
            document = next;
          }
          final headings = await document.headings();
          final summary = await document.summarize();
          final scroll = ScrollController();
          final boundary = GlobalKey();
          var ready = false;
          await tester.pumpWidget(
            MaterialApp(
              home: Scaffold(
                body: Align(
                  alignment: Alignment.topLeft,
                  child: RepaintBoundary(
                    key: boundary,
                    child: SizedBox(
                      width: 360,
                      height: 600,
                      child: ColoredBox(
                        color: Colors.white,
                        child: SingleChildScrollView(
                          controller: scroll,
                          child: MarklineView(
                            document: document,
                            foreground: Colors.black,
                            imageProvider: (_) => const AssetImage(
                              'assets/demo/render_corpus_fixture.png',
                            ),
                            onSearchResults: (_) => ready = true,
                            onError: (error, _) => errors.add(error),
                          ),
                        ),
                      ),
                    ),
                  ),
                ),
              ),
            ),
          );
          final deadline = DateTime.now().add(const Duration(seconds: 25));
          while (!ready &&
              errors.isEmpty &&
              DateTime.now().isBefore(deadline)) {
            await tester.pump(const Duration(milliseconds: 25));
          }
          expect(ready, isTrue, reason: entry['id']);
          expect(errors, isEmpty);
          await tester.pumpAndSettle();
          Future<String> screenshot(bool bottom) async {
            scroll.jumpTo(bottom ? scroll.position.maxScrollExtent : 0);
            await tester.pumpAndSettle();
            final box =
                boundary.currentContext!.findRenderObject()!
                    as RenderRepaintBoundary;
            final image = await box.toImage(pixelRatio: 1);
            try {
              final data = (await image.toByteData(
                format: ui.ImageByteFormat.png,
              ))!;
              return base64Encode(
                data.buffer.asUint8List(data.offsetInBytes, data.lengthInBytes),
              );
            } finally {
              image.dispose();
            }
          }

          rows.add({
            'id': entry['id'],
            'source': source,
            'text': document.text,
            'width': document.size.width,
            'height': document.size.height,
            'lineCount': summary.lineCount,
            'headings': [
              for (final h in headings)
                {
                  'title': h.title,
                  'level': h.level,
                  'rect': [
                    h.rect.left,
                    h.rect.top,
                    h.rect.width,
                    h.rect.height,
                  ],
                },
            ],
            'images': [
              for (final image in document.images)
                {
                  'alt': image.label,
                  'url': image.url,
                  'width': image.rect.width,
                  'height': image.rect.height,
                },
            ],
            'topPng': await screenshot(false),
            'bottomPng': await screenshot(true),
          });
          await tester.pumpWidget(const SizedBox.shrink());
          await tester.pump();
          scroll.dispose();
          binding.reportData = {
            'platform': Platform.operatingSystem,
            'fontFamily': runtime.fontFamily,
            'fontSize': 16,
            'lineHeightMultiple': 0.35,
            'viewport': [360, 600],
            'cases': rows,
          };
          print(
            'COMPARISON ${entry['id']} height=${document.size.height} lines=${summary.lineCount}',
          );
        } finally {
          document.dispose();
        }
      }
    } finally {
      runtime.engine.dispose();
    }
  });
}
