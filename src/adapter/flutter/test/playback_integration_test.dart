//
//  playback_integration_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  test(
    'native playback preserves rows, source resume, refresh independence and ownership',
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
      const prefix = 'First **visible** text.\n\n';
      final previous = await engine.build(
        prefix,
        config: const MarklineConfig(width: 240),
      );
      final document = await engine.build(
        '$prefix```txt\n${'W' * 180} tail\nsecond row\n```\n\nLast paragraph.',
        config: const MarklineConfig(width: 240),
      );
      try {
        expect(document.sourceExtends(previous), isTrue);
        expect(previous.sourceExtends(document), isFalse);
        await document.preparePlayback();
        final start = document.playbackFrame(0);
        expect(start.complete, isFalse);
        expect(start.clips, isEmpty);
        expect(start.total, greaterThan(180));
        expect(start.text, isEmpty);
        double at(int frequency) {
          var cursor = 0.0;
          for (var i = 0; i < frequency; i++)
            cursor = document.advancePlayback(cursor, 30 / frequency);
          return cursor;
        }

        expect(at(60), closeTo(at(120), 0.00001));
        final partial = document.playbackFrame(30, includeText: true);
        expect(partial.activeBlockIdentifier, isNotEmpty);
        expect(partial.chromeClips, isNotEmpty);
        expect(partial.clips, isNotEmpty);
        final scrolled = document.advancePlayback(
          30,
          2,
          viewports: const [MarklinePlaybackViewport(0, 600)],
        );
        expect(
          (scrolled - document.advancePlayback(30, 2)).abs(),
          greaterThan(1),
        );
        final resumed = document.playbackFrame(0, resumeSource: prefix.length);
        expect(resumed.progress, greaterThan(0));
        expect(resumed.sourceEnd, greaterThan(0));
        expect(
          () => document.playbackFrame(double.nan),
          throwsA(isA<MarklineException>()),
        );
        expect(
          () => document.advancePlayback(0, double.infinity),
          throwsA(isA<MarklineException>()),
        );
        expect(
          () => document.advancePlayback(
            0,
            1,
            viewports: const [MarklinePlaybackViewport(-1, 0)],
          ),
          throwsArgumentError,
        );
        expect(
          () => document.advancePlayback(
            0,
            1,
            viewports: const [MarklinePlaybackViewport(0, -1)],
          ),
          throwsA(isA<MarklineException>()),
        );
        final finalFrame = document.playbackFrame(
          double.infinity,
          includeText: true,
        );
        document.dispose();
        previous.dispose();
        engine.dispose();
        expect(finalFrame.complete, isTrue);
        expect(finalFrame.text, contains('Last paragraph.'));
        expect(finalFrame.progress, finalFrame.total);
        expect(finalFrame.nextProgress, double.infinity);
        expect(() => finalFrame.clips.clear(), throwsUnsupportedError);
        expect(
          partial.clips,
          isNotEmpty,
        ); // Detached data survives native releases.
        expect(() => document.playbackFrame(0), throwsStateError);
      } finally {
        document.dispose();
        previous.dispose();
        engine.dispose();
      }
    },
  );

  test(
    'preparation retains a disposed wrapper and zero budgets do not reveal glyphs',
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
        'Hello **native** playback.',
        config: const MarklineConfig(width: 240),
      );
      final retained = document.retain();
      try {
        final pending = document.preparePlayback();
        document.dispose();
        engine.dispose();
        await pending;
        expect(retained.advancePlayback(0, 0), 0);
        expect(retained.playbackFrame(1, includeText: true).text, 'H');
        expect(retained.playbackFrame(1).text, isEmpty);
        expect(retained.playbackFrame(double.infinity).complete, isTrue);
      } finally {
        retained.dispose();
        document.dispose();
        engine.dispose();
      }
    },
  );
}
