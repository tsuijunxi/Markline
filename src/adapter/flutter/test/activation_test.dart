//
//  activation_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';

void main() {
  test(
    'activation owns metadata and rejects old publications and disposed events',
    () async {
      final engine = await MarklineEngine.create(
        libraryPath: Platform.environment['MARKLINE_TEST_LIBRARY']!,
        fonts: [
          MarklineFontAsset(
            'TaskSymbols',
            await File(
              Platform.environment['MARKLINE_TEST_TASK_FONT'] ??
                  (Platform.isMacOS
                      ? '/System/Library/Fonts/Apple Symbols.ttf'
                      : '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'),
            ).readAsBytes(),
          ),
          MarklineFontAsset(
            'Body',
            await File(
              '../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf',
            ).readAsBytes(),
          ),
        ],
      );
      final doc = await engine.build(
        '[Open](https://example.test/page)\n\n![Photo](https://example.test/photo.png)\n\n- [ ] Pending',
        config: const MarklineConfig(width: 240, fontFamily: 'Body'),
      );
      final next = await engine.build(
        'Replacement.',
        config: const MarklineConfig(width: 240, fontFamily: 'Body'),
      );
      MarklineActivation? event, accessible, image, task;
      try {
        final match = (await doc.findText('Open')).single;
        event = doc.activationAt(match.fragments.first.rect.center)!;
        expect(event.kind, MarklineActivationKind.link);
        expect(event.url, 'https://example.test/page');
        expect(event.path, isNotEmpty);
        expect(() => event!.path.add(123), throwsUnsupportedError);
        expect(doc.completeActivation(event).shouldExecute, isTrue);
        expect(
          doc
              .completeActivation(
                event,
                disposition: MarklineEventDisposition.preventDefault,
              )
              .status,
          MarklineActionStatus.prevented,
        );
        expect(
          doc
              .completeActivation(
                event,
                disposition: MarklineEventDisposition.handled,
              )
              .status,
          MarklineActionStatus.handled,
        );
        accessible = doc.activationForTarget(
          event.target,
          origin: MarklineEventOrigin.accessibility,
        )!;
        expect(accessible.origin, MarklineEventOrigin.accessibility);
        expect(accessible.target, event.target);
        image = doc.activationAt(doc.images.single.rect.center)!;
        expect(image.kind, MarklineActivationKind.image);
        expect(image.url, 'https://example.test/photo.png');
        final pending = (await doc.findText('Pending')).single;
        task = doc.activationAt(pending.fragments.first.rect.center)!;
        expect(task.kind, MarklineActivationKind.task);
        expect(task.taskMark, ' ');
        expect(doc.completeActivation(task).kind, MarklineActivationKind.task);
        expect(doc.activationAt(const Offset(-100, -100)), isNull);
        expect(
          () => doc.activationAt(const Offset(double.nan, 0)),
          throwsA(isA<MarklineException>()),
        );
        expect(() => doc.activationForTarget(-1), throwsArgumentError);
        doc.dispose();
        expect(event.url, 'https://example.test/page');
        expect(
          next.completeActivation(event).status,
          MarklineActionStatus.stale,
        );
        expect(next.completeActivation(event).shouldExecute, isFalse);
        event.dispose();
        expect(event.url, 'https://example.test/page');
        expect(() => next.completeActivation(event!), throwsStateError);
      } finally {
        event?.dispose();
        accessible?.dispose();
        image?.dispose();
        task?.dispose();
        doc.dispose();
        next.dispose();
        engine.dispose();
      }
    },
  );
}
