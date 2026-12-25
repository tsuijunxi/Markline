import 'package:flutter/widgets.dart';
import 'package:markline/markline.dart';

/// Business chrome composition; the SDK only sees the final hosted widget.
class DemoChrome {
  const DemoChrome({this.top, this.bottom, this.left, this.right});
  final Widget? top, bottom, left, right;
  Widget build(MarklineCustomElementHost host) {
    final body = host.markdownRect;
    return Stack(
      children: [
        if (top != null)
          Positioned(
            left: 0,
            top: 0,
            width: host.rect.width,
            height: body.top,
            child: top!,
          ),
        if (bottom != null)
          Positioned(
            left: 0,
            top: body.bottom,
            width: host.rect.width,
            height: host.rect.height - body.bottom,
            child: bottom!,
          ),
        if (left != null)
          Positioned(
            left: 0,
            top: body.top,
            width: body.left,
            height: body.height,
            child: left!,
          ),
        if (right != null)
          Positioned(
            left: body.right,
            top: body.top,
            width: host.rect.width - body.right,
            height: body.height,
            child: right!,
          ),
      ],
    );
  }
}

MarklineCustomElementRegistration demoBadgeElement(
  String tag,
  MarklineCustomElementSize size,
  MarklineCustomElementViewFactory factory,
) => MarklineCustomElementRegistration.tag(
  tag,
  MarklineCustomElementProvider(
    prepare: (_, __) => MarklineCustomElementPreparation.ready(
      MarklinePreparedCustomElement.hostedView(
        size: size,
        viewFactory: factory,
      ),
    ),
  ),
);
MarklineCustomElementRegistration demoCardElement(
  String markdown,
  String identifier,
  MarklineInsets insets,
  MarklineCustomElementViewFactory factory,
) => MarklineCustomElementRegistration.tag(
  'business-card',
  MarklineCustomElementProvider(
    declare: (_) => MarklineCustomElementDeclaration(
      markdownIdentifier: identifier,
      markdownSource: markdown,
    ),
    prepare: (_, context) async {
      final width = context.maxWidth > 0 ? context.maxWidth : 320.0;
      final inside = width - insets.left - insets.right;
      final height = await context.measureMarkdown(inside);
      return MarklineCustomElementPreparation.ready(
        MarklinePreparedCustomElement.hostedView(
          size: MarklineCustomElementSize(
            width,
            insets.top + height + insets.bottom,
          ),
          markdownRect: Rect.fromLTWH(insets.left, insets.top, inside, height),
          viewFactory: factory,
        ),
      );
    },
  ),
  structure: MarklineCustomElementStructure.markdownContainer,
);
