import 'dart:convert';
import 'dart:typed_data';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:markline/markline.dart';
import 'selection_view_test.dart'
    show selectionEngine, selectionHost, waitSelection;

void main() {
  test(
    'new providers prepare on owning isolate, measure nested body, and survive relayout',
    () async {
      final engine = await selectionEngine();
      var count = 0;
      MarklineCustomElementContext? expired;
      final badge = MarklineCustomElementProvider(
        prepare: (request, context) {
          count++;
          expect(context.rasterScale, 2);
          expect(context.foreground, const Color(0xff123456));
          return const MarklineCustomElementPreparation.ready(
            MarklinePreparedCustomElement.hostedView(
              size: MarklineCustomElementSize(32, 12, 4),
              viewFactory: _badge,
            ),
          );
        },
      );
      final card = MarklineCustomElementProvider(
        declare: (_) => const MarklineCustomElementDeclaration(
          markdownIdentifier: 'body',
          markdownSource: 'Inner **text** <badge alt="Nested"/>',
        ),
        prepare: (request, context) async {
          expired = context;
          final height = await context.measureMarkdown(context.maxWidth - 20);
          return MarklineCustomElementPreparation.ready(
            MarklinePreparedCustomElement.hostedView(
              size: MarklineCustomElementSize(context.maxWidth, height + 20),
              markdownRect: Rect.fromLTWH(
                10,
                10,
                context.maxWidth - 20,
                height,
              ),
              viewFactory: _badge,
            ),
          );
        },
      );
      final document = await engine.build(
        '<card>opaque</card>',
        config: MarklineConfig(
          width: 240,
          rasterScale: 2,
          foregroundColor: const Color(0xff123456),
          customElements: [
            MarklineCustomElementRegistration.tag('badge', badge),
            MarklineCustomElementRegistration.tag(
              'card',
              card,
              structure: MarklineCustomElementStructure.markdownContainer,
            ),
          ],
        ),
      );
      expect(document.customElements, hasLength(2));
      expect(count, greaterThan(0));
      expect(document.text, contains('Inner text'));
      expect(() => expired!.measureMarkdown(100), throwsStateError);
      final narrow = await document.relayoutToWidth(180);
      expect(
        narrow.customElements
            .firstWhere((v) => v.request.tag == 'card')
            .rect
            .width,
        180,
      );
      expect(
        document.customElements
            .firstWhere((v) => v.request.tag == 'card')
            .rect
            .width,
        240,
      );
      engine.dispose();
      document.dispose();
      narrow.dispose();
      await Future<void>.delayed(const Duration(milliseconds: 20));
    },
  );
  testWidgets(
    'host state survives publications and resets for a new provider',
    (tester) async {
      late MarklineEngine engine;
      final documents = <MarklineDocument>[];
      var creations = 0;
      MarklineCustomElementProvider provider() => MarklineCustomElementProvider(
        prepare: (_, __) => MarklineCustomElementPreparation.ready(
          MarklinePreparedCustomElement.hostedView(
            size: const MarklineCustomElementSize(32, 12, 4),
            viewFactory: (_, __) => _StateProbe(() => creations++),
          ),
        ),
      );
      final original = provider();
      await tester.runAsync(() async {
        engine = await selectionEngine();
        for (final entry in [
          (original, 'first'),
          (original, 'second'),
          (provider(), 'third'),
        ]) {
          documents.add(
            await engine.build(
              '<badge/> ${entry.$2}',
              config: MarklineConfig(
                width: 240,
                customElements: [
                  MarklineCustomElementRegistration.tag('badge', entry.$1),
                ],
              ),
            ),
          );
        }
      });
      final current = ValueNotifier(documents.first);
      await tester.pumpWidget(
        selectionHost(
          ValueListenableBuilder<MarklineDocument>(
            valueListenable: current,
            builder: (_, document, __) => MarklineView(document: document),
          ),
        ),
      );
      await waitSelection(tester, () => creations == 1);
      current.value = documents[1];
      await waitSelection(
        tester,
        () => find.byType(_StateProbe).evaluate().isNotEmpty,
      );
      await tester.pump(const Duration(milliseconds: 100));
      expect(creations, 1);
      current.value = documents[2];
      await waitSelection(tester, () => creations == 2);
      expect(tester.takeException(), isNull);
      await tester.pumpWidget(const SizedBox());
      current.dispose();
      for (final document in documents) {
        document.dispose();
      }
      engine.dispose();
    },
  );
  testWidgets('hosted factories mount lazily and PNG draws through canvas', (
    tester,
  ) async {
    late MarklineEngine engine;
    late MarklineDocument document;
    var mounted = 0;
    await tester.runAsync(() async {
      engine = await selectionEngine();
      document = await engine.build(
        'Before <badge alt="Badge"/> after\n\n'
        r'$x+1$',
        config: MarklineConfig(
          width: 240,
          enableMath: true,
          customElements: [
            MarklineCustomElementRegistration.tag(
              'badge',
              MarklineCustomElementProvider(
                prepare: (_, __) => MarklineCustomElementPreparation.ready(
                  MarklinePreparedCustomElement.hostedView(
                    size: const MarklineCustomElementSize(32, 12, 4),
                    viewFactory: (context, host) {
                      mounted++;
                      expect(host.size.height, 12);
                      return const ColoredBox(
                        key: ValueKey('prepared-badge'),
                        color: Color(0xff00aa00),
                      );
                    },
                  ),
                ),
              ),
            ),
            MarklineCustomElementRegistration.latex(
              MarklineCustomElementProvider(
                prepare: (request, context) {
                  expect(request.body, 'x+1');
                  final Uint8List png = base64Decode(
                    'iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAEElEQVR4nGNgWMXwH4xhDAA3MAaleUHfpwAAAABJRU5ErkJggg==',
                  );
                  return MarklineCustomElementPreparation.ready(
                    MarklinePreparedCustomElement.drawable(
                      size: const MarklineCustomElementSize(40, 20),
                      png: png,
                    ),
                  );
                },
              ),
            ),
          ],
        ),
      );
    });
    expect(mounted, 0);
    await tester.pumpWidget(selectionHost(MarklineView(document: document)));
    await waitSelection(
      tester,
      () => find.byKey(const ValueKey('prepared-badge')).evaluate().isNotEmpty,
    );
    expect(tester.takeException(), isNull);
    await tester.pumpWidget(const SizedBox());
    document.dispose();
    engine.dispose();
  });
}

Widget _badge(BuildContext context, MarklineCustomElementHost element) =>
    const SizedBox();

class _StateProbe extends StatefulWidget {
  const _StateProbe(this.created);
  final VoidCallback created;
  @override
  State<_StateProbe> createState() => _StateProbeState();
}

class _StateProbeState extends State<_StateProbe> {
  @override
  void initState() {
    super.initState();
    widget.created();
  }

  @override
  Widget build(BuildContext context) => const SizedBox();
}
