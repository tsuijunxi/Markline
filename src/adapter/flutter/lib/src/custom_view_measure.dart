//
//  custom_view_measure.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// Immutable logical constraints resolved by the native layout node. A
/// non-positive maximum is unconstrained (for example, a table intrinsic probe).
final class MarklineCustomViewMeasureContext {
  const MarklineCustomViewMeasureContext({
    required this.minWidth,
    required this.maxWidth,
    required this.minHeight,
    required this.maxHeight,
    required this.fontFamily,
    required this.fontSize,
    required this.fontStyle,
  });
  final double minWidth, maxWidth, minHeight, maxHeight;
  final String fontFamily;
  final double fontSize;
  final int fontStyle;
}

final class MarklineCustomViewSize {
  const MarklineCustomViewSize(this.width, this.height, [this.depth = 0]);
  final double width, height, depth;
}

typedef MarklineCustomViewMeasure =
    MarklineCustomViewSize Function(
      Map<String, String> attributes,
      MarklineCustomViewMeasureContext context,
    );

typedef _NativeMeasureDispatch =
    Void Function(Pointer<Void>, Pointer<_NativeMeasureRequest>);

final class _NativeMeasureRequest extends Struct {
  @Double()
  external double minWidth;
  @Double()
  external double maxWidth;
  @Double()
  external double minHeight;
  @Double()
  external double maxHeight;
  external Pointer<Uint8> fontFamily;
  @UintPtr()
  external int fontFamilyLength;
  @Double()
  external double fontSize;
  @Int32()
  external int fontStyle;
  external Pointer<_NativeAttributeView> attributes;
  @UintPtr()
  external int attributeCount;
}

final class _NativeCustomViewSize extends Struct {
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double depth;
}

// Only serializable definition values/native addresses cross to Isolate.run.
// Each listener stays alive until the native handler's FINAL release, including
// retained documents, streams and later resource/width rebuilds. The build
// worker waits in C++, leaving this owning isolate available to dispatch sizing.
Future<T> _withCustomMeasureHandlers<T>(
  String path,
  MarklineConfig config,
  Future<T> Function(MarklineConfig) action,
) async {
  if (config.customViews.length > 1024)
    throw ArgumentError('Too many custom views');
  if (!config.customViews.any((view) => view.measure != null))
    return action(config);
  final api = _Bindings.open(path);
  final handlers = <Pointer<_NativeCustomMeasureHandler>>[];
  try {
    final views = <MarklineCustomViewDefinition>[];
    for (final view in config.customViews) {
      var address = 0;
      final callback = view.measure;
      if (callback != null) {
        late NativeCallable<_NativeMeasureDispatch> listener;
        void dispatch(Pointer<Void> _, Pointer<_NativeMeasureRequest> request) {
          if (request == nullptr) {
            listener.close();
            return;
          }
          Pointer<_NativeCustomViewSize> size = nullptr;
          try {
            final input = request.ref;
            final attributes = <String, String>{};
            for (var i = 0; i < input.attributeCount; i++) {
              final entry = input.attributes[i];
              attributes[_readSpan(entry.name, entry.nameLength)] = _readSpan(
                entry.value,
                entry.valueLength,
              );
            }
            final result = callback(
              Map.unmodifiable(attributes),
              MarklineCustomViewMeasureContext(
                minWidth: input.minWidth,
                maxWidth: input.maxWidth,
                minHeight: input.minHeight,
                maxHeight: input.maxHeight,
                fontFamily: _readSpan(input.fontFamily, input.fontFamilyLength),
                fontSize: input.fontSize,
                fontStyle: input.fontStyle,
              ),
            );
            size = calloc<_NativeCustomViewSize>();
            size.ref
              ..width = result.width
              ..height = result.height
              ..depth = result.depth;
          } catch (_) {
            // Always complete failures too: an exception must not strand the worker.
            api.completeCustomMeasure(request, 7, nullptr);
            return;
          }
          try {
            api.completeCustomMeasure(request, 0, size);
          } finally {
            calloc.free(size);
          }
        }

        listener = NativeCallable<_NativeMeasureDispatch>.listener(dispatch);
        final out = calloc<Pointer<_NativeCustomMeasureHandler>>();
        try {
          final status = api.createCustomMeasureHandler(
            listener.nativeFunction,
            nullptr,
            out,
          );
          if (status != 0) {
            listener.close();
            _check(status, 'customMeasureHandler');
          }
          handlers.add(out.value);
          address = out.value.address;
        } finally {
          calloc.free(out);
        }
      }
      views.add(
        MarklineCustomViewDefinition._native(
          view.tag,
          view.key,
          view.width,
          view.height,
          view.depth,
          address,
        ),
      );
    }
    final prepared = MarklineConfig(
      width: config.width,
      fontSize: config.fontSize,
      lineHeightMultiple: config.lineHeightMultiple,
      fontFamily: config.fontFamily,
      fontStyle: config.fontStyle,
      rightToLeft: config.rightToLeft,
      enableMath: config.enableMath,
      alignment: config.alignment,
      layoutStyle: config.layoutStyle,
      customContainers: config.customContainers,
      customViews: views,
    );
    return await action(prepared);
  } finally {
    // Native definitions retain their own reference before the call returns.
    for (final handler in handlers) api.releaseCustomMeasureHandler(handler);
  }
}
