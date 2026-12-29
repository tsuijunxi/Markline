//
//  markline.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

/// Direct Dart FFI access to Markline's shared C++ engine.
///
/// Document building runs in a background isolate. Native documents have explicit
/// ownership: dispose each returned document, engine and stream when no longer used.
library;

import 'dart:async';
import 'dart:convert';
import 'dart:math' as math;
import 'dart:ui' as ui;

import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter/gestures.dart' as gestures;
import 'package:flutter/foundation.dart' as foundation;
import 'package:flutter/services.dart';
import 'package:flutter/scheduler.dart' as scheduler;
import 'package:flutter/rendering.dart' as rendering;
import 'package:flutter/semantics.dart' as semantics;

import 'dart:ffi';
import 'dart:io';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:ffi/ffi.dart';

part 'src/native_bindings.dart';
part 'src/stream.dart';
part 'src/paint_snapshot.dart';
part 'src/markline_view.dart';
part 'src/image.dart';
part 'src/document_query.dart';
part 'src/layout_style.dart';
part 'src/custom_element.dart';
part 'src/activation.dart';
part 'src/summary_view.dart';
part 'src/search_highlight.dart';
part 'src/playback.dart';
part 'src/playback_view.dart';
part 'src/selection.dart';
part 'src/selection_view.dart';

/// Font bytes are copied once into an immutable native collection during creation.
/// Register the required regular/bold/italic faces and Unicode fallback fonts.
final class MarklineFontAsset {
  const MarklineFontAsset(
    this.family,
    this.data, {
    this.faceIndex = 0,
    this.style = 0,
  });
  final String family;
  final Uint8List data;
  final int faceIndex;
  final int style;
}

/// Natural follows the paragraph base direction. Justified expansion retains
/// the shared core's existing limitations.
enum MarklineAlignment { natural, left, right, center, justified }

/// Sizes and coordinates use logical units, independent of physical pixel density.
final class MarklineConfig {
  const MarklineConfig({
    required this.width,
    this.fontSize = 16,
    this.lineHeightMultiple = 0.35,
    this.fontFamily,
    this.fontStyle = 0,
    this.rightToLeft = false,
    this.enableMath = false,
    this.alignment = MarklineAlignment.natural,
    this.layoutStyle,
    this.customElements = const [],
    this.foregroundColor,
    this.backgroundColor,
    this.rasterScale = 1,
  }) : _nativeCustomElements = const [];
  MarklineConfig._prepared(MarklineConfig c, this._nativeCustomElements)
    : foregroundColor = c.foregroundColor,
      backgroundColor = c.backgroundColor,
      rasterScale = c.rasterScale,
      width = c.width,
      fontSize = c.fontSize,
      lineHeightMultiple = c.lineHeightMultiple,
      fontFamily = c.fontFamily,
      fontStyle = c.fontStyle,
      rightToLeft = c.rightToLeft,
      enableMath = c.enableMath,
      alignment = c.alignment,
      layoutStyle = c.layoutStyle,
      customElements = const [];
  final ui.Color? foregroundColor, backgroundColor;
  final double rasterScale;
  final List<MarklineCustomElementRegistration> customElements;
  final List<_ElementRegistrationData> _nativeCustomElements;
  final double width;
  final double fontSize;
  final double lineHeightMultiple;
  final String? fontFamily;
  final int fontStyle;
  final bool rightToLeft;
  final bool enableMath;
  final MarklineAlignment alignment;
  final MarklineLayoutStyle? layoutStyle;
}

final class MarklineSize {
  const MarklineSize(this.width, this.height);
  final double width;
  final double height;
}

final class MarklineException implements Exception {
  const MarklineException(this.status, this.operation);

  /// Status value defined by MarklineStatus in the shared markline.h header.
  final int status;
  final String operation;
  @override
  String toString() => 'MarklineException($operation, status=$status)';
}

final class MarklineEngine implements Finalizable {
  MarklineEngine._(this._api, this._pointer) {
    _api.engineFinalizer.attach(this, _pointer.cast(), detach: this);
  }
  final _Bindings _api;
  Pointer<_NativeEngine> _pointer;
  int _pending = 0;
  bool _disposed = false;

  /// [libraryPath] overrides native loading for host tests/manual integration.
  /// Android/iOS source packaging is provided; a manual path supports host tests.
  static Future<MarklineEngine> create({
    required List<MarklineFontAsset> fonts,
    String? libraryPath,
  }) async {
    if (fonts.isEmpty)
      throw ArgumentError.value(fonts, 'fonts', 'Must not be empty');
    final api = _Bindings.open(libraryPath);
    final address = await _createWorker(api.path, fonts);
    return MarklineEngine._(api, Pointer.fromAddress(address));
  }

  /// Uses this device's system fonts and emoji on iOS/macOS/Android.
  /// Custom font assets remain supported by [create].
  static Future<MarklineEngine> createSystemFonts({String? libraryPath}) async {
    final api = _Bindings.open(libraryPath);
    final path = api.path;
    final address = await Isolate.run(() => _createSystemNative(path));
    return MarklineEngine._(api, Pointer.fromAddress(address));
  }

  Future<MarklineDocument> build(
    String source, {
    required MarklineConfig config,
  }) async {
    _checkOpen();
    _pending++;
    try {
      final address = await _buildWorker(
        _api.path,
        _pointer.address,
        config,
        source,
      );
      return MarklineDocument._(_api, Pointer.fromAddress(address));
    } finally {
      _finishOperation();
    }
  }

  /// Set [preparesPlayback] for animated streams to share stable playback rows
  /// across publications. This does not change scheduling or enable animation.
  Future<MarklineStream> createStream({
    bool preparesPlayback = false,
    required MarklineConfig config,
    MarklineStreamSchedulingPolicy schedulingPolicy =
        MarklineStreamSchedulingPolicy.playbackBuffered,
    Duration coalescingInterval = const Duration(milliseconds: 80),
  }) async {
    if (coalescingInterval.isNegative ||
        coalescingInterval.inMilliseconds > 1000) {
      throw ArgumentError.value(coalescingInterval, 'coalescingInterval');
    }
    _checkOpen();
    _pending++;
    try {
      final address = await _streamWorker(
        _api.path,
        _pointer.address,
        config,
        preparesPlayback,
      );
      final stream = Pointer<_NativeStream>.fromAddress(address);
      try {
        _check(
          _api.streamConfigureScheduling(
            stream,
            schedulingPolicy.index,
            coalescingInterval.inMilliseconds,
          ),
          'streamConfigureScheduling',
        );
        return MarklineStream._(_api, stream, schedulingPolicy);
      } catch (_) {
        _api.streamRelease(stream);
        rethrow;
      }
    } finally {
      _finishOperation();
    }
  }

  void _checkOpen() {
    if (_disposed) throw StateError('MarklineEngine is disposed');
  }

  void _finishOperation() {
    _pending--;
    if (_disposed && _pending == 0) _release();
  }

  void _release() {
    _api.engineFinalizer.detach(this);
    _api.engineRelease(_pointer);
    _pointer = nullptr;
  }

  /// In-flight builds retain the engine until they finish. Their documents remain valid.
  void dispose() {
    if (_disposed) return;
    _disposed = true;
    if (_pending == 0) _release();
  }
}

/// A link activation request. The host decides whether/how to open its URL.
final class MarklineLink {
  const MarklineLink(this.url, this.label);
  final String url, label;
}

final class MarklineDocument implements Finalizable {
  MarklineDocument._(this._api, this._pointer) {
    _api.documentFinalizer.attach(this, _pointer.cast(), detach: this);
  }
  final _Bindings _api;
  Stopwatch? _streamPreparation;
  Pointer<_NativeDocument> _pointer;

  /// Detached placement of the prepared factories captured by this document.
  List<MarklineCustomElementHost> get customElements {
    _checkOpen();
    return _copyCustomElements(_api, _pointer);
  }

  void _checkOpen() {
    if (_pointer == nullptr) throw StateError('MarklineDocument is disposed');
  }

  MarklineSize get size {
    _checkOpen();
    final result = calloc<_NativeSize>();
    try {
      _check(_api.documentSize(_pointer, result), 'documentSize');
      return MarklineSize(result.ref.width, result.ref.height);
    } finally {
      calloc.free(result);
    }
  }

  String get text => _text(false);
  String get source => _text(true);
  String _text(bool source) {
    _checkOpen();
    final required = calloc<UintPtr>();
    Pointer<Uint8> bytes = nullptr;
    try {
      _check(
        _api.copyText(_pointer, source ? 1 : 0, nullptr, 0, required),
        'textSize',
      );
      bytes = calloc<Uint8>(required.value);
      _check(
        _api.copyText(
          _pointer,
          source ? 1 : 0,
          bytes,
          required.value,
          required,
        ),
        'copyText',
      );
      return utf8.decode(bytes.asTypedList(required.value - 1));
    } finally {
      calloc.free(bytes);
      calloc.free(required);
    }
  }

  /// Hit tests native link regions in document coordinates, including a hosted
  /// block's content offset. Returns null for whitespace and non-link content.
  MarklineLink? linkAt(ui.Offset point) {
    _checkOpen();
    final index = calloc<Int32>();
    final node = calloc<_NativeAccessibilityNode>();
    try {
      _check(_api.hitLink(_pointer, point.dx, point.dy, index), 'hitLink');
      if (index.value < 0) return null;
      _check(
        _api.accessibilityNode(_pointer, index.value, node),
        'accessibilityNode',
      );
      final n = node.ref;
      return MarklineLink(
        _readSpan(n.url, n.urlLength),
        _readSpan(n.label, n.labelLength),
      );
    } finally {
      calloc.free(index);
      calloc.free(node);
    }
  }

  /// Summarizes visual lines off the UI isolate. Zero means no line limit.
  Future<MarklineSummary> summarize({int lineLimit = 0}) async {
    if (lineLimit < 0) throw ArgumentError.value(lineLimit, 'lineLimit');
    final retained = retain();
    try {
      return await _summaryWorker(
        _api.path,
        retained._pointer.address,
        lineLimit,
      );
    } finally {
      retained.dispose();
    }
  }

  /// Published headings and native anchors, prepared off the UI isolate.
  Future<List<MarklineHeading>> headings() async {
    final retained = retain();
    try {
      return await _headingsWorker(_api.path, retained._pointer.address);
    } finally {
      retained.dispose();
    }
  }

  /// Literal rendered-text search using native Unicode matching and geometry.
  /// Results are detached values; UTF-8 source offsets refer to original Markdown.
  Future<List<MarklineSearchMatch>> findText(
    String query, {
    bool caseSensitive = true,
    int limit = 1000,
  }) async {
    if (limit < 0)
      throw ArgumentError.value(limit, 'limit', 'Must not be negative');
    final retained = retain();
    try {
      return await _searchWorker(
        _api.path,
        retained._pointer.address,
        query,
        caseSensitive,
        limit,
      );
    } finally {
      retained.dispose();
    }
  }

  /// Resolve selection from published content coordinates on a worker. Hosted
  /// points include their block's horizontal scroll offset. Initial hits remain
  /// bounded; use clampToContent only after a drag has started.
  Future<MarklineSelection> resolveSelection(
    ui.Offset anchor,
    ui.Offset focus, {
    MarklineSelectionMode mode = MarklineSelectionMode.word,
    bool clampToContent = false,
  }) async {
    final retained = retain();
    try {
      return await _selectionWorker(
        _api.path,
        retained._pointer.address,
        anchor.dx,
        anchor.dy,
        focus.dx,
        focus.dy,
        mode.index,
        clampToContent,
      );
    } finally {
      retained.dispose();
    }
  }

  Future<MarklineSelection> selectAll() => resolveSelection(
    ui.Offset.zero,
    ui.Offset.zero,
    mode: MarklineSelectionMode.all,
  );

  /// Published image rectangles; source offsets use UTF-8 bytes. A first query
  /// prepares native reading metadata; views perform that work on their worker.
  List<MarklineImage> get images {
    _checkOpen();
    return _copyImages(_api, _pointer);
  }

  /// Reports decoded dimensions; returns whether this publication needs a
  /// resource rebuild. The document itself stays immutable.
  bool publishImageSize(int index, MarklineSize size) {
    _checkOpen();
    final changed = calloc<Int32>();
    try {
      _check(
        _api.publishImageSize(
          _pointer,
          index,
          size.width,
          size.height,
          changed,
        ),
        'publishImageSize',
      );
      return changed.value != 0;
    } finally {
      calloc.free(changed);
    }
  }

  /// Rebuilds with known resource sizes on a worker, retaining the original
  /// source, style and streaming presentation boundary. Own the returned result.
  Future<MarklineDocument> rebuildResources() async {
    final retained = retain();
    try {
      final address = await _rebuildDocumentWorker(
        _api.path,
        retained._pointer.address,
      );
      return MarklineDocument._(_api, Pointer.fromAddress(address));
    } finally {
      retained.dispose();
    }
  }

  /// Rebuilds on a worker at [width] logical units (1..32768), preserving source,
  /// captured style, fonts, container declarations and streaming visibility.
  /// Own the returned document; this publication remains unchanged.
  Future<MarklineDocument> relayoutToWidth(double width) async {
    if (!width.isFinite || width < 1 || width > 32768) {
      throw ArgumentError.value(
        width,
        'width',
        'Expected a finite value in 1..32768',
      );
    }
    final retained = retain();
    try {
      final address = await _rebuildDocumentWorker(
        _api.path,
        retained._pointer.address,
        width,
      );
      return MarklineDocument._(_api, Pointer.fromAddress(address));
    } finally {
      retained.dispose();
    }
  }

  /// Creates a separately owned reference, for example when sharing with a view.
  MarklineDocument retain() {
    _checkOpen();
    return MarklineDocument._(_api, _api.documentRetain(_pointer))
      .._streamPreparation = _streamPreparation;
  }

  void dispose() {
    if (_pointer == nullptr) return;
    _api.documentFinalizer.detach(this);
    _api.documentRelease(_pointer);
    _pointer = nullptr;
  }
}
