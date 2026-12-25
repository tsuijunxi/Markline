import 'element_fixtures.dart';
//
//  stream_scheduling_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart' show selectionEngine;

void main() {
  test('buffered input keeps moving and finish bypasses blocked work', () async {
    final engine = await selectionEngine();
    final stream = await engine.createStream(
      config: MarklineConfig(width: 240),
    );
    final documents = <MarklineDocument>[];
    try {
      stream.setBuildDemand(false);
      final first = await stream.append('Alpha.');
      expect(first.published, isTrue);
      documents.add(first.document!);
      final older = stream.append(' More.');
      final newer = stream.append(' More.');
      // The next input supersedes older and settles its future without a build.
      final discarded = await older;
      expect(discarded.status, MarklineStreamRenderStatus.stale);
      expect(discarded.document, isNull);
      var resumed = false;
      newer.then((_) => resumed = true);
      expect(resumed, isFalse);
      stream.setBuildDemand(true);
      final current = await newer;
      expect(current.published, isTrue);
      documents.add(current.document!);
      expect(current.document!.source, 'Alpha. More. More.');
      expect(first.document!.source, 'Alpha.');
      stream.setBuildDemand(false);
      final held = stream.append(' Final.');
      final finalUpdate = await stream.finish();
      expect((await held).status, MarklineStreamRenderStatus.stale);
      expect(finalUpdate.published, isTrue);
      expect(finalUpdate.finalUpdate, isTrue);
      documents.add(finalUpdate.document!);
      final full = await engine.build(
        'Alpha. More. More. Final.',
        config: MarklineConfig(width: 240),
      );
      documents.add(full);
      expect(finalUpdate.document!.text, full.text);
      expect(finalUpdate.document!.size.height, full.size.height);
      stream.dispose();
      expect(first.document!.source, 'Alpha.');
      await expectLater(stream.append('closed'), throwsStateError);
    } finally {
      for (final doc in documents) doc.dispose();
      stream.dispose();
      engine.dispose();
    }
  });
  test(
    'cancel settles demand-blocked inputs and preserves owned snapshots',
    () async {
      final engine = await selectionEngine();
      final stream = await engine.createStream(
        config: MarklineConfig(width: 240),
      );
      final first = await stream.append('First.');
      try {
        stream.setBuildDemand(false);
        final held = stream.append(' Paused.');
        stream.cancel();
        final result = await held;
        expect(result.published, isFalse);
        expect(result.status, MarklineStreamRenderStatus.stale);
        expect(first.document!.text, 'First.');
      } finally {
        first.document?.dispose();
        stream.dispose();
        engine.dispose();
      }
    },
  );
  test(
    'declarations force a publication through a blocked input barrier',
    () async {
      final engine = await selectionEngine();
      const source =
          'Before.\n\n<business-card id="trip">\nopaque\n</business-card>\n\nAfter.';
      final initial = cardElement(
        tag: 'business-card',
        key: 'trip',
        markdown: 'Original body.',
      );
      final changed = cardElement(
        tag: 'business-card',
        key: 'trip',
        markdown: 'Changed body.',
      );
      final stream = await engine.createStream(
        config: MarklineConfig(width: 240, customElements: [initial]),
      );
      final documents = <MarklineDocument>[];
      try {
        final first = await stream.append(source);
        documents.add(first.document!);
        stream.setBuildDemand(false);
        final held = stream.append('\n\nHeld source.');
        final updated = await stream
            .updateCustomElements([changed])
            .timeout(const Duration(seconds: 5));
        documents.add(updated.document!);
        expect((await held).status, MarklineStreamRenderStatus.stale);
        expect(updated.published, isTrue);
        expect(updated.document!.source, source + '\n\nHeld source.');
        expect(updated.document!.text, contains('Changed body.'));
        expect(first.document!.text, contains('Original body.'));
        final missing = await stream.updateCustomElements([
          cardElement(
            tag: 'business-card',
            key: 'missing',
            markdown: 'Invalid',
          ),
        ]);
        documents.add(missing.document!);
        expect(missing.document!.customElements, isEmpty);
        final restored = await stream.updateCustomElements([changed]);
        documents.add(restored.document!);
        stream.setBuildDemand(true);
        final recovered = await stream
            .append(' Recovered.')
            .timeout(const Duration(seconds: 5));
        documents.add(recovered.document!);
        expect(recovered.published, isTrue);
        expect(recovered.document!.text, contains('Changed body.'));
        final finished = await stream.finish();
        documents.add(finished.document!);
        expect(finished.finalUpdate, isTrue);
      } finally {
        for (final doc in documents) doc.dispose();
        stream.dispose();
        engine.dispose();
      }
    },
  );
  test(
    'coalesced wakeup publishes without polling or a demand resume',
    () async {
      final engine = await selectionEngine();
      final stream = await engine.createStream(
        config: MarklineConfig(width: 240),
        schedulingPolicy: MarklineStreamSchedulingPolicy.coalesced,
        coalescingInterval: const Duration(milliseconds: 100),
      );
      final documents = <MarklineDocument>[];
      try {
        final first = await stream.append('First.');
        documents.add(first.document!);
        stream.setBuildDemand(
          false,
        ); // This policy uses time, not playback demand.
        final older = stream.append(' A.');
        final newer = stream.append(' B.');
        final latest = await newer.timeout(const Duration(seconds: 5));
        documents.add(latest.document!);
        final earlier = await older;
        if (earlier.document != null) documents.add(earlier.document!);
        expect(latest.published, isTrue);
        expect(latest.document!.source, 'First. A. B.');
        final finished = await stream.finish();
        documents.add(finished.document!);
        expect(finished.published, isTrue);
      } finally {
        for (final doc in documents) doc.dispose();
        stream.dispose();
        engine.dispose();
      }
    },
  );
}
