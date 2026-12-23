//
//  selection.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

enum MarklineSelectionMode { grapheme, word, all }

/// Programmatic selection for one mounted MarklineView. It owns no document.
/// Keep it for the view's lifetime; dispose it when the host is finished.
final class MarklineSelectionController {
  _ViewSelection? _owner;
  bool _disposed = false;

  /// Attached does not imply that document preparation has finished.
  bool get isAttached => !_disposed && _owner != null;

  /// Current native selected text, or empty when unbound/cleared.
  String get selectedText {
    _checkOpen();
    return _owner?.value?.text ?? '';
  }

  /// Returns false when unbound, unprepared, disabled, revealing, superseded or
  /// cancelled. Completion means the native result was applied to this view.
  Future<bool> selectAllText() {
    _checkOpen();
    return _owner?.selectAllText() ?? Future<bool>.value(false);
  }

  /// Clears highlights, handles, menu and pending programmatic commands.
  void clearSelection() {
    _checkOpen();
    _owner?.clear();
  }

  void _checkOpen() {
    if (_disposed) throw StateError('MarklineSelectionController is disposed');
  }

  void _attach(_ViewSelection owner) {
    _checkOpen();
    if (_owner != null && !identical(_owner, owner))
      throw StateError('A selection controller can attach to only one view');
    _owner = owner;
  }

  void _detach(_ViewSelection owner) {
    if (identical(_owner, owner)) _owner = null;
  }

  /// Detaches selection only; the view and its document remain owned by the host.
  void dispose() {
    if (_disposed) return;
    final owner = _owner;
    _owner = null;
    try {
      owner?.clear();
    } finally {
      _disposed = true;
    }
  }
}

/// A host action appended to the selection menu. The markline. prefix is reserved.
final class MarklineSelectionAction {
  MarklineSelectionAction({required this.identifier, required this.title}) {
    if (identifier.isEmpty ||
        title.isEmpty ||
        identifier.startsWith('markline.')) {
      throw ArgumentError(
        'Selection actions need a title and a nonreserved identifier',
      );
    }
  }
  final String identifier, title;
}

/// A caret in published content coordinates. UTF-8 region offsets disambiguate
/// Markdown slots owned by custom containers; they are not Dart string indices.
final class MarklineSelectionPosition {
  const MarklineSelectionPosition(
    this.rect,
    this.blockIdentifier,
    this.sourceRegionIdentifier,
    this.sourceOffset,
    this.regionOffset,
    this.upstream,
    this.rightToLeft,
  );
  final ui.Rect rect;
  final String blockIdentifier, sourceRegionIdentifier;
  final int sourceOffset, regionOffset;
  final bool upstream, rightToLeft;
}

/// Detached geometry and logical copy text from the native selection resolver.
/// An empty initial hit returns valid=false; it does not select nearest content.
final class MarklineSelection {
  MarklineSelection(
    this.text,
    this.sourceStart,
    this.sourceEnd,
    this.valid,
    this.backward,
    this.start,
    this.end,
    List<MarklineTextFragment> fragments,
  ) : fragments = List.unmodifiable(fragments);
  final String text;
  final int sourceStart, sourceEnd;
  final bool valid, backward;
  final MarklineSelectionPosition start, end;
  final List<MarklineTextFragment> fragments;
}

final class _NativeSelection extends Opaque {}

final class _NativeSelectionPosition extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  external Pointer<Uint8> block;
  @UintPtr()
  external int blockLength;
  external Pointer<Uint8> region;
  @UintPtr()
  external int regionLength;
  @Int32()
  external int sourceOffset;
  @Int32()
  external int regionOffset;
  @Int32()
  external int affinity;
  @Int32()
  external int rtl;
}

final class _NativeSelectionView extends Struct {
  external Pointer<Uint8> text;
  @UintPtr()
  external int textLength;
  @UintPtr()
  external int fragmentCount;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
  @Int32()
  external int valid;
  @Int32()
  external int backward;
  external _NativeSelectionPosition start;
  external _NativeSelectionPosition end;
}

MarklineSelectionPosition _selectionPosition(_NativeSelectionPosition p) =>
    MarklineSelectionPosition(
      ui.Rect.fromLTWH(p.x, p.y, p.width, p.height),
      _readSpan(p.block, p.blockLength),
      _readSpan(p.region, p.regionLength),
      p.sourceOffset,
      p.regionOffset,
      p.affinity == 0,
      p.rtl != 0,
    );

Future<MarklineSelection> _selectionWorker(
  String path,
  int address,
  double ax,
  double ay,
  double fx,
  double fy,
  int mode,
  bool clamp,
) => Isolate.run(() {
  final api = _Bindings.open(path);
  final out = calloc<Pointer<_NativeSelection>>();
  final view = calloc<_NativeSelectionView>();
  final fragment = calloc<_NativeTextFragment>();
  try {
    _check(
      api.select(
        Pointer<_NativeDocument>.fromAddress(address),
        ax,
        ay,
        fx,
        fy,
        mode,
        clamp ? 1 : 0,
        out,
      ),
      'select',
    );
    _check(api.selectionView(out.value, view), 'selectionView');
    final v = view.ref;
    final fragments = <MarklineTextFragment>[];
    for (var i = 0; i < v.fragmentCount; i++) {
      _check(
        api.selectionFragment(out.value, i, fragment),
        'selectionFragment',
      );
      final f = fragment.ref;
      fragments.add(
        MarklineTextFragment(
          ui.Rect.fromLTWH(f.x, f.y, f.width, f.height),
          _readSpan(f.blockIdentifier, f.blockIdentifierLength),
          f.sourceStart,
          f.sourceEnd,
        ),
      );
    }
    return MarklineSelection(
      _readSpan(v.text, v.textLength),
      v.sourceStart,
      v.sourceEnd,
      v.valid != 0,
      v.backward != 0,
      _selectionPosition(v.start),
      _selectionPosition(v.end),
      fragments,
    );
  } finally {
    if (out.value != nullptr) api.selectionRelease(out.value);
    calloc.free(fragment);
    calloc.free(view);
    calloc.free(out);
  }
});
