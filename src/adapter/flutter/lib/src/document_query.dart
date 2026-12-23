//
//  document_query.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// A published heading. The anchor is assigned by the shared engine.
final class MarklineHeading {
  const MarklineHeading(
    this.identifier,
    this.title,
    this.level,
    this.rect,
    this.sourceStart,
    this.sourceEnd,
  );
  final String identifier, title;
  final int level, sourceStart, sourceEnd;
  final ui.Rect rect;
}

/// A visual portion of a match. Hosted block fragments use content coordinates;
/// subtract the block origin and its scroll offset when mounting a highlight.
final class MarklineTextFragment {
  const MarklineTextFragment(
    this.rect,
    this.blockIdentifier,
    this.sourceStart,
    this.sourceEnd,
  );
  final ui.Rect rect;
  final String blockIdentifier;
  final int sourceStart, sourceEnd;
}

/// Detached search values remain valid after their document is disposed.
final class MarklineSearchMatch {
  MarklineSearchMatch(
    this.text,
    this.sourceStart,
    this.sourceEnd,
    List<MarklineTextFragment> fragments,
  ) : fragments = List.unmodifiable(fragments);
  final String text;
  final int sourceStart, sourceEnd;
  final List<MarklineTextFragment> fragments;
}

final class _NativeSearchResults extends Opaque {}

final class _NativeHeading extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  external Pointer<Uint8> identifier;
  @UintPtr()
  external int identifierLength;
  external Pointer<Uint8> title;
  @UintPtr()
  external int titleLength;
  @Int32()
  external int level;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
}

final class _NativeSearchMatch extends Struct {
  external Pointer<Uint8> text;
  @UintPtr()
  external int textLength;
  @UintPtr()
  external int fragmentCount;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
}

final class _NativeTextFragment extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  external Pointer<Uint8> blockIdentifier;
  @UintPtr()
  external int blockIdentifierLength;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
}

Future<List<MarklineHeading>> _headingsWorker(String path, int address) =>
    Isolate.run(() {
      final api = _Bindings.open(path);
      final doc = Pointer<_NativeDocument>.fromAddress(address);
      final count = calloc<UintPtr>(), heading = calloc<_NativeHeading>();
      try {
        _check(api.headingCount(doc, count), 'headingCount');
        final result = <MarklineHeading>[];
        for (var i = 0; i < count.value; i++) {
          _check(api.heading(doc, i, heading), 'heading');
          final h = heading.ref;
          result.add(
            MarklineHeading(
              _readSpan(h.identifier, h.identifierLength),
              _readSpan(h.title, h.titleLength),
              h.level,
              ui.Rect.fromLTWH(h.x, h.y, h.width, h.height),
              h.sourceStart,
              h.sourceEnd,
            ),
          );
        }
        return List<MarklineHeading>.unmodifiable(result);
      } finally {
        calloc.free(count);
        calloc.free(heading);
      }
    });

Future<List<MarklineSearchMatch>> _searchWorker(
  String path,
  int address,
  String query,
  bool caseSensitive,
  int limit,
) => Isolate.run(() {
  final api = _Bindings.open(path);
  final encoded = utf8.encode(query);
  final bytes = calloc<Uint8>(math.max(1, encoded.length));
  final out = calloc<Pointer<_NativeSearchResults>>(),
      count = calloc<UintPtr>();
  final match = calloc<_NativeSearchMatch>(),
      fragment = calloc<_NativeTextFragment>();
  try {
    bytes.asTypedList(encoded.length).setAll(0, encoded);
    _check(
      api.findText(
        Pointer<_NativeDocument>.fromAddress(address),
        bytes,
        encoded.length,
        caseSensitive ? 1 : 0,
        limit,
        out,
      ),
      'findText',
    );
    _check(api.searchCount(out.value, count), 'searchCount');
    final result = <MarklineSearchMatch>[];
    for (var i = 0; i < count.value; i++) {
      _check(api.searchMatch(out.value, i, match), 'searchMatch');
      final m = match.ref;
      final fragments = <MarklineTextFragment>[];
      for (var j = 0; j < m.fragmentCount; j++) {
        _check(api.searchFragment(out.value, i, j, fragment), 'searchFragment');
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
      result.add(
        MarklineSearchMatch(
          _readSpan(m.text, m.textLength),
          m.sourceStart,
          m.sourceEnd,
          fragments,
        ),
      );
    }
    return List<MarklineSearchMatch>.unmodifiable(result);
  } finally {
    api.searchRelease(out.value);
    calloc.free(bytes);
    calloc.free(out);
    calloc.free(count);
    calloc.free(match);
    calloc.free(fragment);
  }
});

/// Native summary text and clipping height; lineCount is the full visual count.
final class MarklineSummary {
  const MarklineSummary(
    this.text,
    this.contentHeight,
    this.lineCount,
    this.truncated,
  );
  final String text;
  final double contentHeight;
  final int lineCount;
  final bool truncated;
}

final class _NativeSummary extends Struct {
  @Double()
  external double contentHeight;
  @UintPtr()
  external int lineCount;
  @Int32()
  external int truncated;
}

Future<MarklineSummary> _summaryWorker(String path, int address, int limit) =>
    Isolate.run(() {
      final api = _Bindings.open(path);
      final doc = Pointer<_NativeDocument>.fromAddress(address);
      final info = calloc<_NativeSummary>();
      final required = calloc<UintPtr>();
      Pointer<Uint8> text = nullptr;
      try {
        _check(api.summary(doc, limit, info, nullptr, 0, required), 'summary');
        text = calloc<Uint8>(required.value);
        _check(
          api.summary(doc, limit, info, text, required.value, required),
          'summary',
        );
        return MarklineSummary(
          _readSpan(text, required.value - 1),
          info.ref.contentHeight,
          info.ref.lineCount,
          info.ref.truncated != 0,
        );
      } finally {
        calloc.free(text);
        calloc.free(info);
        calloc.free(required);
      }
    });
