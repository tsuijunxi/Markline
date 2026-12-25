//
//  stream.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

enum MarklineStreamSchedulingPolicy { adaptive, coalesced, playbackBuffered }

enum MarklineStreamRenderStatus {
  published,
  stale,
  buildFailed,
  closed,
  invalidRequest,
}

/// Each accepted input has a result. Coalesced revisions can be stale and carry
/// no document; only published results own a snapshot that callers must dispose.
final class MarklineStreamUpdate {
  const MarklineStreamUpdate(
    this.revision,
    this.finalUpdate,
    this.document, [
    this.status = MarklineStreamRenderStatus.published,
  ]);
  final int revision;
  final bool finalUpdate;
  final MarklineDocument? document;
  final MarklineStreamRenderStatus status;
  bool get published =>
      status == MarklineStreamRenderStatus.published && document != null;
}

final class _StreamInput {
  _StreamInput(this.kind);
  final int kind;
  int revision = 0;
  final result = Completer<MarklineStreamUpdate>();
  void stale() {
    if (!result.isCompleted)
      result.complete(
        MarklineStreamUpdate(
          revision,
          kind == 2,
          null,
          MarklineStreamRenderStatus.stale,
        ),
      );
  }
}

/// Input is ordered independently from the one layout worker. C++ owns source,
/// revisions and scheduling decisions; Dart supplies wakeups and owned results.
final class MarklineStream implements Finalizable {
  MarklineStream._(this._api, this._pointer, this.schedulingPolicy) {
    _api.streamFinalizer.attach(this, _pointer.cast(), detach: this);
  }
  final _Bindings _api;
  Pointer<_NativeStream> _pointer;
  final MarklineStreamSchedulingPolicy schedulingPolicy;
  Future<void> _ingestion = Future<void>.value();
  Future<void>? _rendering;
  _StreamInput? _pendingInput, _activeInput;
  Timer? _wake;
  int _queuedInputs = 0, _nativeOperations = 0;
  bool _disposed = false, _finishing = false, _barrier = false;

  Future<MarklineStreamUpdate> append(String chunk) => _enqueue(0, chunk);
  Future<MarklineStreamUpdate> replace(String source) => _enqueue(1, source);
  Future<MarklineStreamUpdate> finish() => _enqueue(2, '');

  /// Declarations form an ordered barrier and force a publication. Ordinary
  /// pending revisions become stale, but all their source is retained.
  Future<MarklineStreamUpdate> updateCustomElements(
    List<MarklineCustomElementRegistration> definitions,
  ) => _enqueue(3, '', List.unmodifiable(definitions));

  void setBuildDemand(bool needed) {
    if (_disposed) throw StateError('MarklineStream is disposed');
    _check(
      _api.streamSetBuildDemand(_pointer, needed ? 1 : 0),
      'streamSetBuildDemand',
    );
    _wake?.cancel();
    _wake = null;
    _drain();
  }

  Future<T> _native<T>(Future<T> Function() action) async {
    _nativeOperations++;
    try {
      return await action();
    } finally {
      _nativeOperations--;
      _maybeRelease();
    }
  }

  Future<MarklineStreamUpdate> _enqueue(
    int kind,
    String source, [
    List<MarklineCustomElementRegistration>? definitions,
  ]) {
    if (_disposed || _finishing)
      return Future.error(StateError('MarklineStream is closed'));
    if (kind == 2) _finishing = true;
    final input = _StreamInput(kind);
    _queuedInputs++;
    final accepted = _ingestion.then((_) async {
      if (_disposed) {
        input.stale();
        return;
      }
      if (kind == 3) {
        await _updateDeclarations(input, definitions!);
        return;
      }
      input.revision = await _native(
        () => _submitStreamWorker(_api.path, _pointer.address, kind, source),
      );
      if (_disposed) {
        input.stale();
        return;
      }
      _pendingInput?.stale();
      _pendingInput = input;
      _wake?.cancel();
      _wake = null;
      _drain();
    });
    _ingestion = accepted
        .then<void>(
          (_) {},
          onError: (Object error, StackTrace stack) {
            if (_disposed) {
              input.stale();
              return;
            }
            if (!input.result.isCompleted)
              input.result.completeError(error, stack);
          },
        )
        .whenComplete(() {
          _queuedInputs--;
          _maybeRelease();
        });
    return input.result.future;
  }

  Future<void> _updateDeclarations(
    _StreamInput input,
    List<MarklineCustomElementRegistration> definitions,
  ) async {
    _barrier = true;
    _wake?.cancel();
    _wake = null;
    _pendingInput?.stale();
    _pendingInput = null;
    try {
      await _rendering;
      if (_disposed) {
        input.stale();
        return;
      }
      final preparation = Stopwatch()..start();
      final result = await _native(
        () => _updateCustomElementsWorker(
          _api.path,
          _pointer.address,
          definitions,
        ),
      );
      input.revision = result.$1;
      final pointer = Pointer<_NativeDocument>.fromAddress(result.$3);
      if (_disposed) {
        _api.documentRelease(pointer);
        input.stale();
        return;
      }
      input.result.complete(
        MarklineStreamUpdate(
          result.$1,
          result.$2,
          MarklineDocument._(_api, pointer).._streamPreparation = preparation,
        ),
      );
    } finally {
      _barrier = false;
      _drain();
    }
  }

  void _drain() {
    if (_disposed || _barrier || _rendering != null || _pendingInput == null)
      return;
    final input = _pendingInput!;
    try {
      final decision = _streamDecisionNative(_api, _pointer);
      if (decision.$1 == 3) return; // Demand blocked: leave the worker idle.
      if (decision.$1 == 2) {
        _wake ??= Timer(Duration(milliseconds: decision.$2), () {
          _wake = null;
          _drain();
        });
        return;
      }
      _pendingInput = null;
      if (decision.$1 == 0) {
        input.stale();
        return;
      }
      _activeInput = input;
      // Complete the operation before waking another build or declaration barrier.
      final operation = _render(input);
      _rendering = operation;
      operation.whenComplete(() {
        _activeInput = null;
        _rendering = null;
        _drain();
      });
    } catch (error, stack) {
      _pendingInput = null;
      if (!input.result.isCompleted) input.result.completeError(error, stack);
    }
  }

  Future<void> _render(_StreamInput input) async {
    final preparation = Stopwatch()..start();
    try {
      final result = await _native(
        () => _renderStreamWorker(_api.path, _pointer.address, input.revision),
      );
      final pointer = Pointer<_NativeDocument>.fromAddress(result.$3);
      if (_disposed || input.result.isCompleted) {
        if (pointer != nullptr) _api.documentRelease(pointer);
        input.stale();
        return;
      }
      var status = MarklineStreamRenderStatus.values[result.$4];
      if (status == MarklineStreamRenderStatus.published &&
          !_streamPublishedNative(_api, _pointer, result.$1)) {
        status = MarklineStreamRenderStatus.stale;
      }
      final document =
          status == MarklineStreamRenderStatus.published && pointer != nullptr
          ? (MarklineDocument._(_api, pointer)
              .._streamPreparation = preparation)
          : null;
      if (document == null && pointer != nullptr) _api.documentRelease(pointer);
      input.result.complete(
        MarklineStreamUpdate(result.$1, result.$2, document, status),
      );
    } catch (error, stack) {
      if (!input.result.isCompleted) input.result.completeError(error, stack);
    }
  }

  void _maybeRelease() {
    if (!_disposed ||
        _queuedInputs != 0 ||
        _nativeOperations != 0 ||
        _pointer == nullptr)
      return;
    _api.streamFinalizer.detach(this);
    _api.streamRelease(_pointer);
    _pointer = nullptr;
  }

  /// Stops new input and invalidates pending publications; a running native
  /// build finishes safely and releases its result without notifying the view.
  void cancel() => dispose();
  void dispose() {
    if (_disposed) return;
    _disposed = true;
    _finishing = true;
    _check(_api.streamCancel(_pointer), 'streamCancel');
    _wake?.cancel();
    _wake = null;
    _pendingInput?.stale();
    _pendingInput = null;
    _activeInput?.stale();
    _maybeRelease();
  }
}
