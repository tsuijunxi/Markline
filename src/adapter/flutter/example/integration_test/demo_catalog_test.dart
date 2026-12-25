// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:markline/markline.dart';
import '../lib/demo_home.dart';
import '../lib/demo_data.dart';

void main() {
  final binding = IntegrationTestWidgetsFlutterBinding.ensureInitialized();
  testWidgets(
    'iOS catalog and all eight demo routes work on the direct C++ adapter',
    (tester) async {
      Future<void> waitFor(bool Function() done, {int seconds = 60}) async {
        final end = DateTime.now().add(Duration(seconds: seconds));
        while (!done() && DateTime.now().isBefore(end)) {
          await tester.pump(const Duration(milliseconds: 100));
        }
        expect(done(), isTrue);
        expect(tester.takeException(), isNull);
      }

      await tester.pumpWidget(const MarklineDemoApp());
      await waitFor(
        () => find.byKey(const ValueKey('demo-extended')).evaluate().isNotEmpty,
      );
      final runtime = await DemoRuntime.load();
      try {
        expect(runtime.entries.map((e) => e.id), [
          'extended',
          'production',
          'stream',
          'chat',
          'large',
          'benchmark',
          'card',
          'profile',
        ]);
        expect(runtime.catalog['extended'], hasLength(24));
        expect(runtime.catalog['production'], hasLength(26));
        expect(
          runtime.catalog['large'],
          (runtime.catalog['production'] as List).join('\n\n'),
        );
        // Every source builds, including samples not initially visible in lazy lists.
        for (final id in ['extended', 'production']) {
          for (final source in runtime.sources(id)) {
            final document = await runtime.engine.build(
              source,
              config: runtime.config(320),
            );
            expect(document.size.height.isFinite, isTrue);
            document.dispose();
          }
        }
        final anonymous = await runtime.engine.build(
          '<stream-badge>状态</stream-badge>\n\n<stream-badge>继续</stream-badge>',
          config: runtime.config(320),
        );
        expect(anonymous.customElements, hasLength(2));
        expect(
          anonymous.customElements[0].request.identifier,
          isNot(anonymous.customElements[1].request.identifier),
        );
        expect(anonymous.customElements.first.request.body, '状态');
        anonymous.dispose();
        for (final id in [
          'extended',
          'production',
          'large',
          'card',
          'stream',
          'profile',
          'chat',
          'benchmark',
        ]) {
          final item = find.byKey(ValueKey('demo-$id'));
          await tester.ensureVisible(item);
          await tester.tap(item);
          await tester.pump();
          await tester.pump(const Duration(milliseconds: 500));
          if (['extended', 'production', 'large', 'card'].contains(id)) {
            await waitFor(
              () => find.byType(MarklineView).evaluate().isNotEmpty,
            );
            if (id == 'large')
              expect(
                tester
                    .widget<MarklineView>(find.byType(MarklineView).first)
                    .document
                    .source,
                runtime.catalog['large'],
              );
            if (id == 'card') {
              final before = tester
                  .widget<MarklineView>(find.byType(MarklineView).first)
                  .document
                  .text;
              final button = find.text('展开正文');
              await tester.ensureVisible(button);
              await tester.tap(button);
              await tester.pump();
              await waitFor(
                () =>
                    find.byType(MarklineView).evaluate().isNotEmpty &&
                    tester
                            .widget<MarklineView>(
                              find.byType(MarklineView).first,
                            )
                            .document
                            .text
                            .length >
                        before.length,
              );
            }
          } else if (id == 'stream' || id == 'profile') {
            await waitFor(
              () => find
                  .byTooltip(id == 'profile' ? '开始' : '播放')
                  .evaluate()
                  .isNotEmpty,
            );
            await tester.tap(find.byTooltip(id == 'profile' ? '开始' : '播放'));
            await waitFor(
              () => find.byType(MarklineView).evaluate().isNotEmpty,
            );
            await tester.pump(const Duration(milliseconds: 500));
            await tester.tap(find.byTooltip(id == 'profile' ? '释放' : '重置'));
            await tester.pump();
          } else if (id == 'chat') {
            await waitFor(() => find.text('发送').evaluate().isNotEmpty);
            await tester.tap(find.text('发送'));
            await waitFor(
              () => find.byType(MarklineView).evaluate().isNotEmpty,
            );
            expect(
              find.text(runtime.turns.first['question'] as String),
              findsOneWidget,
            );
          } else {
            await waitFor(() => find.text('开始对比').evaluate().isNotEmpty);
            await tester.tap(find.text('开始对比'));
            await waitFor(
              () => find.text('已完成（单次观察，建议重复多轮）').evaluate().isNotEmpty,
              seconds: 120,
            );
            expect(find.textContaining('可见 CPU 绘制'), findsWidgets);
          }
          expect(tester.takeException(), isNull);
          await tester.pageBack();
          await tester.pumpAndSettle();
        }
        binding.reportData = {
          'same_eight_ios_entries': true,
          'all_50_gallery_sources_build': true,
          'large_single_document': true,
          'card_expands_same_document': true,
          'anonymous_native_tags': true,
          'stream_chat_profile_and_benchmark': true,
        };
      } finally {
        runtime.engine.dispose();
        await tester.pumpWidget(const SizedBox.shrink());
      }
    },
    timeout: const Timeout(Duration(minutes: 5)),
  );
}
