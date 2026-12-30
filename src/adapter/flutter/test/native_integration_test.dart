//
//  native_integration_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  late String library;
  late List<MarklineFontAsset> fonts;
  const config = MarklineConfig(width: 240);
  late MarklineEngine engine;

  setUpAll(() async {
    final path = Platform.environment['MARKLINE_TEST_LIBRARY'];
    final fallback = Platform.environment['MARKLINE_TEST_FALLBACK_FONT'];
    if (path == null || fallback == null) {
      throw StateError(
        'Set MARKLINE_TEST_LIBRARY and MARKLINE_TEST_FALLBACK_FONT; these tests require the real native library.',
      );
    }
    library = File(path).absolute.path;
    fonts = [
      MarklineFontAsset(
        'Body',
        await File(
          '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
        ).readAsBytes(),
      ),
      MarklineFontAsset('Symbols', await File(fallback).readAsBytes()),
    ];
  });
  setUp(() async {
    engine = await MarklineEngine.create(fonts: fonts, libraryPath: library);
  });
  tearDown(() {
    engine.dispose();
  });

  test(
    'background builds preserve original source and native document ownership',
    () async {
      const source =
          '# Heading\n\nA **bold** paragraph.\n\n- first\n- second\n';
      final document = await engine.build(source, config: config);
      final retained = document.retain();
      try {
        expect(document.source, source);
        expect(document.text, contains('Heading'));
        expect(document.text, isNot(contains('**')));
        expect(document.size.height, greaterThan(0));
        document.dispose();
        document.dispose();
        expect(() => document.text, throwsStateError);
        expect(retained.text, contains('first'));
      } finally {
        document.dispose();
        retained.dispose();
      }
    },
  );

  test(
    'disposing an engine defers release until its pending build finishes',
    () async {
      final future = engine.build('A retained result.', config: config);
      engine.dispose();
      final document = await future;
      try {
        expect(document.text, contains('retained'));
      } finally {
        document.dispose();
      }
      await expectLater(
        engine.build('closed', config: config),
        throwsStateError,
      );
    },
  );

  test('queued streaming updates match a full build after finish', () async {
    final stream = await engine.createStream(config: config);
    const chunks = [
      'Hello [title](https://',
      'example.com)\n\n',
      '```json\n{"value":1}\n```\n',
    ];
    final futures = chunks.map(stream.append).toList();
    final finished = stream.finish();
    final updates = await Future.wait(futures);
    final finalUpdate = await finished;
    final whole = await engine.build(chunks.join(), config: config);
    try {
      expect(updates.map((value) => value.revision), [1, 2, 3]);
      for (final update in updates) {
        expect(
          update.published || update.status == MarklineStreamRenderStatus.stale,
          isTrue,
        );
        if (update.published)
          expect(update.document!.text, isNot(contains('https://')));
      }
      expect(finalUpdate.published, isTrue);
      expect(finalUpdate.finalUpdate, isTrue);
      expect(finalUpdate.document!.text, whole.text);
      expect(finalUpdate.document!.size.height, whole.size.height);
      stream.dispose();
      expect(finalUpdate.document!.source, chunks.join());
      await expectLater(stream.append('closed'), throwsStateError);
    } finally {
      stream.dispose();
      whole.dispose();
      finalUpdate.document!.dispose();
      for (final update in updates) {
        update.document?.dispose();
      }
    }
  });

  test(
    'parallel streams keep their own revisions across worker idle',
    () async {
      final a = await engine.createStream(
        config: config,
        preparesPlayback: true,
      );
      final b = await engine.createStream(
        config: config,
        preparesPlayback: true,
      );
      final snapshots = <MarklineDocument>[];

      Future<void> appendBoth(int revision, String suffix) async {
        final updates = await Future.wait([
          a.append('A$suffix'),
          b.append('B$suffix'),
        ]).timeout(const Duration(seconds: 5));
        for (final update in updates) {
          if (update.document != null) snapshots.add(update.document!);
          expect(update.revision, revision);
          expect(update.published, isTrue);
        }
      }

      try {
        await appendBoth(1, '1');
        // Let the reusable isolate stop. The next append must run exactly once.
        await Future<void>.delayed(const Duration(milliseconds: 1200));
        await appendBoth(2, '2');
        a.dispose();
        final last = await b.finish();
        if (last.document != null) snapshots.add(last.document!);
        expect(last.finalUpdate, isTrue);
        expect(last.document!.source, 'B1B2');
        expect(snapshots.take(4).map((d) => d.source), [
          'A1',
          'B1',
          'A1A2',
          'B1B2',
        ]);
      } finally {
        for (final doc in snapshots) {
          doc.dispose();
        }
        a.dispose();
        b.dispose();
      }
    },
  );

  test('a rejected update does not poison the stream queue', () async {
    final stream = await engine.createStream(config: config);
    try {
      await expectLater(
        stream.append('x' * (4 * 1024 * 1024 + 1)),
        throwsA(isA<MarklineException>()),
      );
      final update = await stream.append('Recovered text.');
      try {
        expect(update.document!.text, contains('Recovered'));
      } finally {
        update.document!.dispose();
      }
      final finished = await stream.finish();
      finished.document!.dispose();
    } finally {
      stream.dispose();
    }
  });

  test(
    'disposing a queued stream settles stale work without using freed native state',
    () async {
      final stream = await engine.createStream(config: config);
      final update = stream.append('Pending work.');
      stream.dispose();
      final cancelled = await update;
      expect(cancelled.status, MarklineStreamRenderStatus.stale);
      expect(cancelled.document, isNull);
      await expectLater(stream.append('closed'), throwsStateError);
      stream.dispose();
    },
  );
}
