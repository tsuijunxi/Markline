//
//  custom_container.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// Business extracts its Markdown explicitly; the engine treats the card HTML
/// body as opaque. Current layout reserves fixed chrome around a measured child.
final class MarklineContainerDefinition {
  const MarklineContainerDefinition({
    required this.tag,
    required this.key,
    required this.markdown,
    this.region = 'body',
    this.chromeInsets = const MarklineInsets(),
  });
  final String tag, key, region, markdown;
  final MarklineInsets chromeInsets;
}

/// Detached mounting geometry in logical document units. bodyRect is card-local.
final class MarklineContainer {
  const MarklineContainer(
    this.rect,
    this.bodyRect,
    this.tag,
    this.key,
    this.region,
    this.sourceStart,
    this.sourceEnd,
  );
  final ui.Rect rect, bodyRect;
  final String tag, key, region;
  final int sourceStart, sourceEnd;
}

/// Slots are constrained/clipped outside the engine-owned Markdown rectangle.
final class MarklineContainerChrome {
  const MarklineContainerChrome({this.top, this.bottom, this.left, this.right});
  final widgets.Widget? top, bottom, left, right;
}

typedef MarklineContainerBuilder =
    MarklineContainerChrome Function(
      widgets.BuildContext context,
      MarklineContainer container,
    );

final class _NativeContainerDefinition extends Struct {
  external Pointer<Utf8> tag;
  external Pointer<Utf8> key;
  external Pointer<Utf8> region;
  external Pointer<Utf8> markdown;
  @UintPtr()
  external int markdownLength;
  external _NativeInsets chromeInsets;
}

final class _NativeContainerView extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double bodyX;
  @Double()
  external double bodyY;
  @Double()
  external double bodyWidth;
  @Double()
  external double bodyHeight;
  external Pointer<Uint8> tag;
  @UintPtr()
  external int tagLength;
  external Pointer<Uint8> key;
  @UintPtr()
  external int keyLength;
  external Pointer<Uint8> region;
  @UintPtr()
  external int regionLength;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
}

T _withContainers<T>(
  List<MarklineContainerDefinition> definitions,
  T Function(Pointer<_NativeContainerDefinition>, int) action,
) {
  if (definitions.isEmpty) return action(nullptr, 0);
  final native = calloc<_NativeContainerDefinition>(definitions.length);
  try {
    for (var i = 0; i < definitions.length; i++) {
      final value = definitions[i];
      for (final identifier in [value.tag, value.key, value.region]) {
        if (identifier.contains('\u0000'))
          throw ArgumentError('Container identifier contains a zero byte');
      }
      native[i]
        ..tag = value.tag.toNativeUtf8()
        ..key = value.key.toNativeUtf8()
        ..region = value.region.toNativeUtf8()
        ..markdown = value.markdown.toNativeUtf8()
        ..markdownLength = utf8.encode(value.markdown).length;
      native[i].chromeInsets
        ..top = value.chromeInsets.top
        ..left = value.chromeInsets.left
        ..bottom = value.chromeInsets.bottom
        ..right = value.chromeInsets.right;
    }
    return action(native, definitions.length);
  } finally {
    for (var i = 0; i < definitions.length; i++) {
      calloc.free(native[i].tag);
      calloc.free(native[i].key);
      calloc.free(native[i].region);
      calloc.free(native[i].markdown);
    }
    calloc.free(native);
  }
}

List<MarklineContainer> _copyContainers(
  _Bindings api,
  Pointer<_NativeDocument> doc,
) {
  final count = calloc<UintPtr>(), value = calloc<_NativeContainerView>();
  try {
    _check(api.containerCount(doc, count), 'containerCount');
    final result = <MarklineContainer>[];
    for (var i = 0; i < count.value; i++) {
      _check(api.container(doc, i, value), 'container');
      final v = value.ref;
      result.add(
        MarklineContainer(
          ui.Rect.fromLTWH(v.x, v.y, v.width, v.height),
          ui.Rect.fromLTWH(v.bodyX, v.bodyY, v.bodyWidth, v.bodyHeight),
          _readSpan(v.tag, v.tagLength),
          _readSpan(v.key, v.keyLength),
          _readSpan(v.region, v.regionLength),
          v.sourceStart,
          v.sourceEnd,
        ),
      );
    }
    return List.unmodifiable(result);
  } finally {
    calloc.free(count);
    calloc.free(value);
  }
}

widgets.Widget _mountContainer(
  widgets.BuildContext context,
  MarklineContainer value,
  MarklineContainerBuilder? builder,
) {
  if (builder == null)
    throw StateError('A custom container requires a containerBuilder');
  final chrome = builder(context, value), body = value.bodyRect;
  final slots = <(ui.Rect, widgets.Widget?)>[
    (ui.Rect.fromLTWH(0, 0, value.rect.width, body.top), chrome.top),
    (
      ui.Rect.fromLTWH(
        0,
        body.bottom,
        value.rect.width,
        value.rect.height - body.bottom,
      ),
      chrome.bottom,
    ),
    (ui.Rect.fromLTWH(0, body.top, body.left, body.height), chrome.left),
    (
      ui.Rect.fromLTWH(
        body.right,
        body.top,
        value.rect.width - body.right,
        body.height,
      ),
      chrome.right,
    ),
  ];
  return widgets.Positioned.fromRect(
    key: widgets.ValueKey((value.tag, value.key, value.region)),
    rect: value.rect,
    child: widgets.Stack(
      children: [
        for (var i = 0; i < slots.length; i++)
          if (slots[i].$2 != null &&
              slots[i].$1.width > 0 &&
              slots[i].$1.height > 0)
            widgets.Positioned.fromRect(
              key: widgets.ValueKey(i),
              rect: slots[i].$1,
              child: widgets.ClipRect(child: slots[i].$2!),
            ),
      ],
    ),
  );
}
