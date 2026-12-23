//
//  activation.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

enum MarklineActivationKind { none, link, image, task }

enum MarklineEventOrigin { touch, accessibility, programmatic }

enum MarklineEventDisposition { proceed, preventDefault, handled }

enum MarklineActionStatus {
  ready,
  prevented,
  handled,
  unsupported,
  stale,
  invalid,
}

final class MarklineActionDecision {
  const MarklineActionDecision(this.status, this.kind, this.shouldExecute);
  final MarklineActionStatus status;
  final MarklineActivationKind kind;
  final bool shouldExecute;
}

final class _NativeActivation extends Opaque {}

final class _NativeActivationView extends Struct {
  @Uint64()
  external int sequence;
  @Uint64()
  external int generation;
  @Double()
  external double x;
  @Double()
  external double y;
  @Int32()
  external int target;
  @Int32()
  external int parent;
  @Int32()
  external int kind;
  @Int32()
  external int origin;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
  external Pointer<Uint8> url;
  @UintPtr()
  external int urlLength;
  external Pointer<Uint8> label;
  @UintPtr()
  external int labelLength;
  external Pointer<Uint8> taskMark;
  @UintPtr()
  external int taskMarkLength;
  external Pointer<Int32> path;
  @UintPtr()
  external int pathCount;
}

final class _NativeActionDecision extends Struct {
  @Int32()
  external int status;
  @Int32()
  external int kind;
  @Int32()
  external int shouldExecute;
}

/// Owns a native event independently of the originating document. Dispose after
/// completing against the currently displayed document. Metadata is detached;
/// completion never opens a URL or edits task source automatically.
final class MarklineActivation implements Finalizable {
  MarklineActivation._(this._api, this._pointer, _NativeActivationView view)
    : sequence = view.sequence,
      generation = view.generation,
      point = ui.Offset(view.x, view.y),
      target = view.target,
      parent = view.parent,
      kind = MarklineActivationKind.values[view.kind],
      origin = MarklineEventOrigin.values[view.origin],
      sourceStart = view.sourceStart,
      sourceEnd = view.sourceEnd,
      url = _readSpan(view.url, view.urlLength),
      label = _readSpan(view.label, view.labelLength),
      taskMark = _readSpan(view.taskMark, view.taskMarkLength),
      path = List.unmodifiable(
        view.pathCount == 0 ? <int>[] : view.path.asTypedList(view.pathCount),
      ) {
    _api.activationFinalizer.attach(this, _pointer.cast(), detach: this);
  }
  final _Bindings _api;
  Pointer<_NativeActivation> _pointer;
  final int sequence, generation, target, parent, sourceStart, sourceEnd;
  final ui.Offset point;
  final MarklineActivationKind kind;
  final MarklineEventOrigin origin;
  final String url, label, taskMark;
  final List<int> path;
  void dispose() {
    if (_pointer == nullptr) return;
    _api.activationFinalizer.detach(this);
    _api.activationRelease(_pointer);
    _pointer = nullptr;
  }
}

extension MarklineDocumentActivation on MarklineDocument {
  /// Coordinates are document/content coordinates, including hosted scroll.
  MarklineActivation? activationAt(
    ui.Offset point, {
    MarklineEventOrigin origin = MarklineEventOrigin.touch,
  }) => _activate(point, -1, origin);

  MarklineActivation? activationForTarget(
    int target, {
    MarklineEventOrigin origin = MarklineEventOrigin.programmatic,
  }) {
    if (target < 0) throw ArgumentError.value(target, 'target');
    return _activate(ui.Offset.zero, target, origin);
  }

  /// Resolve a published reading-node identifier to its native interaction
  /// target. Multiline semantic bounds need not contain a hittable center point.
  MarklineActivation? activationForReadingNode(int identifier) {
    if (identifier < 0) throw ArgumentError.value(identifier, 'identifier');
    return _activate(
      ui.Offset.zero,
      identifier,
      MarklineEventOrigin.accessibility,
      readingNode: true,
    );
  }

  MarklineActivation? _activate(
    ui.Offset point,
    int target,
    MarklineEventOrigin origin, {
    bool readingNode = false,
  }) {
    _checkOpen();
    final out = calloc<Pointer<_NativeActivation>>();
    final view = calloc<_NativeActivationView>();
    try {
      _check(
        readingNode
            ? _api.activateReadingNode(_pointer, target, out)
            : _api.activate(
                _pointer,
                point.dx,
                point.dy,
                target,
                origin.index,
                out,
              ),
        'activate',
      );
      if (out.value == nullptr) return null;
      _check(_api.activationView(out.value, view), 'activationView');
      final event = MarklineActivation._(_api, out.value, view.ref);
      out.value = nullptr;
      return event;
    } finally {
      if (out.value != nullptr) _api.activationRelease(out.value);
      calloc.free(out);
      calloc.free(view);
    }
  }

  MarklineActionDecision completeActivation(
    MarklineActivation event, {
    MarklineEventDisposition disposition = MarklineEventDisposition.proceed,
  }) {
    _checkOpen();
    if (event._pointer == nullptr) throw StateError('Activation is disposed');
    if (_api.path != event._api.path)
      throw ArgumentError('Activation belongs to a different native library');
    final out = calloc<_NativeActionDecision>();
    try {
      _check(
        _api.completeActivation(
          _pointer,
          event._pointer,
          disposition.index,
          out,
        ),
        'completeActivation',
      );
      return MarklineActionDecision(
        MarklineActionStatus.values[out.ref.status],
        MarklineActivationKind.values[out.ref.kind],
        out.ref.shouldExecute != 0,
      );
    } finally {
      calloc.free(out);
    }
  }
}
