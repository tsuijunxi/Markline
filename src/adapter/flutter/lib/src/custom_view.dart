//
//  custom_view.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// Native-equivalent attachment dimensions in logical units. Height is
/// above the text baseline and depth below it. Tag/id matches the source HTML.
final class MarklineCustomViewDefinition {
  const MarklineCustomViewDefinition({
    required this.tag,
    this.key = '',
    this.width = 0,
    this.height = 0,
    this.depth = 0,
    this.measure,
  }) : _measureAddress = 0;
  const MarklineCustomViewDefinition._native(
    this.tag,
    this.key,
    this.width,
    this.height,
    this.depth,
    this._measureAddress,
  ) : measure = null;
  /// Empty key matches tags without an id; explicit ids require a matching declaration.
  final String tag, key;
  final double width, height, depth;

  /// Pure synchronous sizing on the owning isolate. Takes precedence over fixed
  /// dimensions; do not access widgets, wait for a build or return asynchronous work.
  final MarklineCustomViewMeasure? measure;
  final int _measureAddress;
}

/// Immutable mounting data from this document publication. The rectangle and
/// baseline use unscrolled document/content coordinates. Attributes follow the
/// shared parser's HTML policy and are detached from native storage.
final class MarklineCustomView {
  MarklineCustomView._(
    this.identifier,
    this.tag,
    this.key,
    this.rect,
    this.baseline,
    this.blockIdentifier,
    this.sourceStart,
    this.sourceEnd,
    Map<String, String> attributes,
  ) : attributes = Map.unmodifiable(attributes);
  final String identifier, tag, key, blockIdentifier;
  final ui.Rect rect;
  final double baseline;
  final int sourceStart, sourceEnd;
  final Map<String, String> attributes;
}

typedef MarklineCustomViewBuilder =
    widgets.Widget Function(
      widgets.BuildContext context,
      MarklineCustomView view,
    );

final class _NativeAttributeView extends Struct {
  external Pointer<Uint8> name;
  @UintPtr()
  external int nameLength;
  external Pointer<Uint8> value;
  @UintPtr()
  external int valueLength;
}

final class _NativeCustomView extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double baseline;
  external Pointer<Uint8> identifier;
  @UintPtr()
  external int identifierLength;
  external Pointer<Uint8> tag;
  @UintPtr()
  external int tagLength;
  external Pointer<Uint8> key;
  @UintPtr()
  external int keyLength;
  external Pointer<Uint8> block;
  @UintPtr()
  external int blockLength;
  external Pointer<_NativeAttributeView> attributes;
  @UintPtr()
  external int attributeCount;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
}

List<MarklineCustomView> _copyCustomViews(
  _Bindings api,
  Pointer<_NativeDocument> document,
) {
  final count = calloc<UintPtr>(), item = calloc<_NativeCustomView>();
  try {
    _check(api.customViewCount(document, count), 'customViewCount');
    final result = <MarklineCustomView>[];
    for (var i = 0; i < count.value; i++) {
      _check(api.customView(document, i, item), 'customView');
      final v = item.ref, attributes = <String, String>{};
      for (var j = 0; j < v.attributeCount; j++) {
        final entry = v.attributes[j];
        attributes[_readSpan(entry.name, entry.nameLength)] = _readSpan(
          entry.value,
          entry.valueLength,
        );
      }
      result.add(
        MarklineCustomView._(
          _readSpan(v.identifier, v.identifierLength),
          _readSpan(v.tag, v.tagLength),
          _readSpan(v.key, v.keyLength),
          ui.Rect.fromLTWH(v.x, v.y, v.width, v.height),
          v.baseline,
          _readSpan(v.block, v.blockLength),
          v.sourceStart,
          v.sourceEnd,
          attributes,
        ),
      );
    }
    return List.unmodifiable(result);
  } finally {
    calloc.free(item);
    calloc.free(count);
  }
}

widgets.Widget _positionCustomView(
  widgets.BuildContext context,
  MarklineCustomView view,
  ui.Offset origin,
  MarklineCustomViewBuilder? builder,
  MarklinePlaybackFrame? frame,
) {
  if (builder == null)
    throw StateError('Custom views require a customViewBuilder');
  return widgets.Positioned(
    key: widgets.ValueKey(('custom-view', view.identifier)),
    left: view.rect.left - origin.dx,
    top: view.rect.top - origin.dy,
    width: view.rect.width,
    height: view.rect.height,
    child: _revealMask(
      frame,
      view.rect.topLeft,
      widgets.Semantics(
        container: true,
        explicitChildNodes: true,
        identifier: 'markline-custom-view-${view.identifier}',
        child: widgets.ClipRect(child: builder(context, view)),
      ),
    ),
  );
}
