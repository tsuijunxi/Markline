//
//  search_highlight.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

final class _SearchHighlight {
  const _SearchHighlight(this.rect, this.color);
  final ui.Rect rect;
  final ui.Color color;
}

widgets.Widget _highlightLayer(
  List<_SearchHighlight> highlights,
  ui.Offset origin, {
  ui.Rect? revealRect,
  Object? revealToken,
  double leadingInset = 0,
}) => widgets.Positioned.fill(
  child: _SearchHighlightLayer(
    highlights: highlights,
    origin: origin,
    revealRect: revealRect,
    revealToken: revealToken,
    leadingInset: leadingInset,
  ),
);

final class _SearchHighlightLayer extends widgets.StatefulWidget {
  const _SearchHighlightLayer({
    required this.highlights,
    required this.origin,
    required this.revealRect,
    required this.revealToken,
    required this.leadingInset,
  });
  final List<_SearchHighlight> highlights;
  final ui.Offset origin;
  final ui.Rect? revealRect;
  final Object? revealToken;
  final double leadingInset;
  @override
  widgets.State<_SearchHighlightLayer> createState() =>
      _SearchHighlightLayerState();
}

final class _SearchHighlightLayerState
    extends widgets.State<_SearchHighlightLayer> {
  int _generation = 0;
  @override
  void initState() {
    super.initState();
    _reveal();
  }

  @override
  void didUpdateWidget(_SearchHighlightLayer old) {
    super.didUpdateWidget(old);
    if (widget.revealRect != old.revealRect ||
        widget.revealToken != old.revealToken ||
        widget.origin != old.origin ||
        widget.leadingInset != old.leadingInset)
      _reveal();
  }

  void _reveal() {
    final generation = ++_generation;
    if (widget.revealRect == null) return;
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || generation != _generation || widget.revealRect == null)
        return;
      final rect = widget.revealRect!.shift(-widget.origin);
      context.findRenderObject()?.showOnScreen(
        rect: ui.Rect.fromLTRB(
          rect.left - widget.leadingInset,
          rect.top,
          rect.right,
          rect.bottom,
        ),
      );
    });
  }

  @override
  widgets.Widget build(widgets.BuildContext context) => widgets.IgnorePointer(
    child: widgets.ExcludeSemantics(
      child: widgets.CustomPaint(
        painter: _SearchHighlightPainter(widget.highlights, widget.origin),
      ),
    ),
  );
}

// Consumes native rectangles only. Hosted layers live in the actual horizontal
// scroll content, sharing its clipping and fixed-gutter contract.
final class _SearchHighlightPainter extends widgets.CustomPainter {
  const _SearchHighlightPainter(this.highlights, this.origin);
  final List<_SearchHighlight> highlights;
  final ui.Offset origin;
  @override
  void paint(ui.Canvas canvas, ui.Size size) {
    final clip = canvas.getLocalClipBounds();
    final paint = ui.Paint();
    for (final highlight in highlights) {
      final rect = highlight.rect.shift(-origin);
      if (rect.overlaps(clip))
        canvas.drawRect(rect, paint..color = highlight.color);
    }
  }

  @override
  bool shouldRepaint(_SearchHighlightPainter old) =>
      !identical(highlights, old.highlights) || origin != old.origin;
}
