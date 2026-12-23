//
//  build_demand_view_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'playback_view_test.dart' show engine, waitNative;

void main() {
  testWidgets('visible playback refills a blocked stream and pause holds input', (
    tester,
  ) async {
    final native = (await tester.runAsync(engine))!;
    final stream = (await tester.runAsync(
      () => native.createStream(config: const MarklineConfig(width: 240)),
    ))!;
    final first = (await tester.runAsync(
      () => stream.append(
        'First paragraph has enough text to keep playback running for several seconds.\n\n',
      ),
    ))!;
    final documents = <MarklineDocument>[first.document!];
    final demands = <bool>[];
    final errors = <Object>[];
    var document = first.document!;
    var paused = true;
    var latestPublished = false;
    void demand(bool needed) {
      demands.add(needed);
      stream.setBuildDemand(needed);
    }

    Widget host() => Directionality(
      textDirection: TextDirection.ltr,
      child: Align(
        alignment: Alignment.topLeft,
        child: SizedBox(
          width: 240,
          child: MarklineView(
            document: document,
            playbackEnabled: true,
            playbackPaused: paused,
            playbackFinal: false,
            playbackRate: 60,
            onBuildDemandChanged: demand,
            onError: (error, stack) => errors.add(error),
          ),
        ),
      ),
    );
    try {
      await tester.pumpWidget(host());
      await waitNative(tester, () => demands.isNotEmpty);
      expect(demands.last, isFalse);
      final pending = stream.append('Second paragraph from accumulated input.');
      pending.then((update) {
        latestPublished = update.published;
        if (update.document != null) {
          documents.add(update.document!);
          document = update.document!;
        }
      });
      await tester.runAsync(
        () => Future<void>.delayed(const Duration(milliseconds: 80)),
      );
      await tester.pump(const Duration(milliseconds: 100));
      expect(latestPublished, isFalse);
      paused = false;
      await tester.pumpWidget(host());
      final deadline = DateTime.now().add(const Duration(seconds: 10));
      while (!latestPublished && DateTime.now().isBefore(deadline)) {
        await tester.pump(const Duration(milliseconds: 100));
        await tester.runAsync(
          () => Future<void>.delayed(const Duration(milliseconds: 10)),
        );
      }
      expect(latestPublished, isTrue);
      expect(demands, contains(true));
      expect(demands.last, isTrue);
      tester.binding.handleAppLifecycleStateChanged(AppLifecycleState.paused);
      expect(demands.last, isFalse); // Background blocking needs no new frame.
      tester.binding.handleAppLifecycleStateChanged(AppLifecycleState.resumed);
      await tester.pump();
      expect(
        document.source,
        endsWith('Second paragraph from accumulated input.'),
      );
      await tester.pumpWidget(host());
      paused = true;
      await tester.pumpWidget(host());
      await tester.pump();
      expect(demands.last, isFalse);
      MarklineStreamUpdate? heldUpdate, finished;
      stream.append(' Final tail.').then((update) => heldUpdate = update);
      stream.finish().then((update) {
        finished = update;
        if (update.document != null) documents.add(update.document!);
      });
      await waitNative(tester, () => finished != null && heldUpdate != null);
      final finalUpdate = finished!;
      expect(finalUpdate.published, isTrue);
      expect(finalUpdate.finalUpdate, isTrue);
      expect(heldUpdate!.status, MarklineStreamRenderStatus.stale);
      expect(finalUpdate.document!.source, endsWith(' Final tail.'));
      expect(errors, isEmpty);
    } finally {
      await tester.pumpWidget(const SizedBox());
      stream.dispose();
      for (final owned in documents) owned.dispose();
      native.dispose();
    }
  });
}
