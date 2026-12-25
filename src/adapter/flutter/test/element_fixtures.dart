import 'package:flutter/widgets.dart';
import 'package:markline/markline.dart';

Widget emptyElement(BuildContext context, MarklineCustomElementHost host) =>
    const SizedBox();
MarklineCustomElementRegistration cardElement({
  String tag = 'business-card',
  String key = 'trip',
  String region = 'body',
  required String markdown,
  MarklineInsets chromeInsets = const MarklineInsets(),
  MarklineCustomElementViewFactory factory = emptyElement,
}) => MarklineCustomElementRegistration.tag(
  tag,
  MarklineCustomElementProvider(
    declare: (request) => request.attributes['id'] == key
        ? MarklineCustomElementDeclaration(
            markdownIdentifier: region,
            markdownSource: markdown,
          )
        : const MarklineCustomElementDeclaration.notHandled(),
    prepare: (request, context) async {
      final width = context.maxWidth > 0 ? context.maxWidth : 240.0;
      final inside = width - chromeInsets.left - chromeInsets.right;
      final height = await context.measureMarkdown(inside);
      return MarklineCustomElementPreparation.ready(
        MarklinePreparedCustomElement.hostedView(
          size: MarklineCustomElementSize(
            width,
            chromeInsets.top + height + chromeInsets.bottom,
          ),
          markdownRect: Rect.fromLTWH(
            chromeInsets.left,
            chromeInsets.top,
            inside,
            height,
          ),
          viewFactory: factory,
        ),
      );
    },
  ),
  structure: MarklineCustomElementStructure.markdownContainer,
);
MarklineCustomElementRegistration badgeElement({
  String tag = 'badge',
  String? key,
  MarklineCustomElementSize size = const MarklineCustomElementSize(64, 18, 6),
  MarklineCustomElementSize Function(
    MarklineCustomElementRequest,
    MarklineCustomElementContext,
  )?
  measure,
  MarklineCustomElementViewFactory factory = emptyElement,
}) => MarklineCustomElementRegistration.tag(
  tag,
  MarklineCustomElementProvider(
    declare: (request) => MarklineCustomElementDeclaration(
      handled: key == null || request.attributes['id'] == key,
    ),
    prepare: (request, context) => MarklineCustomElementPreparation.ready(
      MarklinePreparedCustomElement.hostedView(
        size: measure?.call(request, context) ?? size,
        viewFactory: factory,
      ),
    ),
  ),
);
