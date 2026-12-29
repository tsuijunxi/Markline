//
//  playback.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// Native glyph reveal geometry, detached from its document and native frame.
/// Rectangles use unscrolled document coordinates. A partially revealed code or
/// table row has chrome clips independent of its glyph clips. Source offsets
/// use UTF-8 bytes; never convert them to Dart string indices.
final class MarklinePlaybackFrame {
  MarklinePlaybackFrame._(
    this.progress,
    this.total,
    this.nextProgress,
    this.contentHeight,
    this.rowTop,
    this.sourceEnd,
    this.complete,
    this.activeBlockIdentifier,
    this.text,
    List<ui.Rect> clips,
    List<ui.Rect> chromeClips,
  ) : clips = clips.isEmpty ? const [] : List.unmodifiable(clips),
      chromeClips = chromeClips.isEmpty
          ? const []
          : List.unmodifiable(chromeClips);
  final double progress, total, nextProgress, contentHeight, rowTop;
  final int sourceEnd;
  final bool complete;
  final String activeBlockIdentifier, text;
  final List<ui.Rect> clips, chromeClips;
}

/// Scroll position of a hosted block in the publication's native block order.
/// Offsets are logical units. The native engine accounts for the pinned gutter.
final class MarklinePlaybackViewport {
  const MarklinePlaybackViewport(this.blockIndex, this.offsetX);
  final int blockIndex;
  final double offsetX;
}

extension MarklineDocumentPlayback on MarklineDocument {
  /// Prepares the immutable playback index off the UI isolate. It is safe to
  /// dispose this wrapper before completion; an owned reference spans the work.
  Future<void> preparePlayback() async {
    final retained = retain();
    try {
      await _preparePlaybackWorker(_api.path, retained._pointer.address);
    } finally {
      retained.dispose();
    }
  }

  /// Query geometry after [preparePlayback]. Positive infinity reveals all.
  /// [resumeSource] carries a visible UTF-8 source boundary to an appended
  /// publication. Set [includeText] only when a visible prefix is needed.
  MarklinePlaybackFrame playbackFrame(
    double progress, {
    int resumeSource = -1,
    bool includeText = false,
  }) {
    _checkOpen();
    if (resumeSource < -1 || resumeSource > 0x7fffffff) {
      throw ArgumentError.value(resumeSource, 'resumeSource');
    }
    final out = calloc<Pointer<_NativePlaybackFrame>>();
    final value = calloc<_NativePlaybackFrameView>();
    try {
      _check(
        _api.playbackFrame(
          _pointer,
          progress,
          resumeSource,
          includeText ? 1 : 0,
          out,
        ),
        'playbackFrame',
      );
      _check(_api.playbackFrameView(out.value, value), 'playbackFrameView');
      final v = value.ref;
      List<ui.Rect> rects(Pointer<_NativePlaybackRect> pointer, int count) =>
          count == 0
          ? const []
          : [
              for (var i = 0; i < count; i++)
                ui.Rect.fromLTWH(
                  pointer[i].x,
                  pointer[i].y,
                  pointer[i].width,
                  pointer[i].height,
                ),
            ];
      return MarklinePlaybackFrame._(
        v.progress,
        v.total,
        v.nextProgress,
        v.contentHeight,
        v.rowTop,
        v.sourceEnd,
        v.complete,
        _readSpan(v.activeBlock, v.activeBlockLength),
        _readSpan(v.text, v.textLength),
        rects(v.clips, v.clipCount),
        rects(v.chromeClips, v.chromeClipCount),
      );
    } finally {
      _api.releasePlaybackFrame(out.value);
      calloc.free(out);
      calloc.free(value);
    }
  }

  /// Advances with a time budget, usually rate * elapsedSeconds. Hidden
  /// horizontal text does not consume the budget; overrides reflect scrolling.
  double advancePlayback(
    double progress,
    double budget, {
    List<MarklinePlaybackViewport> viewports = const [],
  }) {
    _checkOpen();
    if (viewports.any((v) => v.blockIndex < 0)) {
      throw ArgumentError.value(viewports, 'viewports');
    }
    final Pointer<_NativePlaybackViewport> offsets = viewports.isEmpty
        ? nullptr
        : calloc<_NativePlaybackViewport>(viewports.length);
    final out = calloc<Double>();
    try {
      for (var i = 0; i < viewports.length; i++) {
        offsets[i].blockIndex = viewports[i].blockIndex;
        offsets[i].offsetX = viewports[i].offsetX;
      }
      _check(
        _api.advancePlayback(
          _pointer,
          progress,
          budget,
          offsets,
          viewports.length,
          out,
        ),
        'advancePlayback',
      );
      return out.value;
    } finally {
      if (offsets != nullptr) calloc.free(offsets);
      calloc.free(out);
    }
  }

  bool sourceExtends(MarklineDocument previous) {
    _checkOpen();
    previous._checkOpen();
    if (_api.path != previous._api.path)
      throw ArgumentError('Documents must use the same native library');
    final out = calloc<Int32>();
    try {
      _check(
        _api.sourceExtends(_pointer, previous._pointer, out),
        'sourceExtends',
      );
      return out.value != 0;
    } finally {
      calloc.free(out);
    }
  }
}

Future<void> _preparePlaybackWorker(String path, int address) =>
    Isolate.run(() {
      final api = _Bindings.open(path);
      _check(
        api.preparePlayback(Pointer<_NativeDocument>.fromAddress(address)),
        'preparePlayback',
      );
    });

final class _NativePlaybackFrame extends Opaque {}

final class _NativePlaybackRect extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
}

final class _NativePlaybackViewport extends Struct {
  @UintPtr()
  external int blockIndex;
  @Double()
  external double offsetX;
}

final class _NativePlaybackFrameView extends Struct {
  @Double()
  external double progress;
  @Double()
  external double total;
  @Double()
  external double nextProgress;
  @Double()
  external double contentHeight;
  @Double()
  external double rowTop;
  @Int32()
  external int sourceEnd;
  @Int32()
  external int completeValue;
  external Pointer<_NativePlaybackRect> clips;
  @UintPtr()
  external int clipCount;
  external Pointer<_NativePlaybackRect> chromeClips;
  @UintPtr()
  external int chromeClipCount;
  external Pointer<Uint8> activeBlock;
  @UintPtr()
  external int activeBlockLength;
  external Pointer<Uint8> text;
  @UintPtr()
  external int textLength;
  bool get complete => completeValue != 0;
}
