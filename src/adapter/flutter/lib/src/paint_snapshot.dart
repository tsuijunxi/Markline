//
//  paint_snapshot.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

// Only value data crosses the worker boundary. No native pointer escapes a list's
// lifetime, and no engine/document object is captured by an isolate closure.
final class _PaintResourceData {
  _PaintResourceData(this.points, this.verbs, this.png);
  final Float64List points;
  final Uint32List verbs;
  final Uint8List png;
}

final class _PaintData {
  _PaintData(this.geometry, this.tags, this.resources);
  final Float64List geometry; // 12 doubles per item, following markline.h.
  final Uint32List tags; // kind, ARGB, resource index.
  final List<_PaintResourceData> resources;
}

enum _BlockKind { code, table }

_BlockKind _decodeBlockKind(int value) => switch (value) {
  1 => _BlockKind.code,
  2 => _BlockKind.table,
  _ => throw StateError('Unknown native block kind: $value'),
};

final class _BlockData {
  _BlockData(
    this.id,
    this.kind,
    this.frame,
    this.contentWidth,
    this.contentHeight,
    this.pinnedWidth,
    this.headerHeight,
    this.language,
    this.code,
    this.showLanguage,
    this.showCopy,
    this.body,
    this.pinned,
    this.bodyBackground,
    this.pinnedBackground,
  );
  final String id;
  final _BlockKind kind;
  final List<double> frame;
  final double contentWidth, contentHeight, pinnedWidth, headerHeight;
  final String language, code;
  final bool showLanguage, showCopy;
  final _PaintData body, pinned;
  final _PaintData? bodyBackground, pinnedBackground;
  final List<_ReadingNode> readingNodes = [];
  final List<MarklineImage> images = [];
  final List<MarklineCustomElementHost> customElements = [];
}

final class _ReadingNode {
  _ReadingNode(
    this.id,
    this.role,
    this.headingLevel,
    this.checked,
    this.label,
    this.block,
    this.rect,
    this.url,
  );
  final int id, role, headingLevel;
  final bool checked;
  final String label, block, url;
  final ui.Rect rect;
}

List<_ReadingNode> _copyReadingNodes(
  _Bindings api,
  Pointer<_NativeDocument> document,
) {
  final count = calloc<UintPtr>();
  final node = calloc<_NativeAccessibilityNode>();
  try {
    _check(api.accessibilityCount(document, count), 'accessibilityCount');
    final result = <_ReadingNode>[];
    for (var i = 0; i < count.value; i++) {
      _check(api.accessibilityNode(document, i, node), 'accessibilityNode');
      final n = node.ref;
      if (n.labelLength == 0)
        continue; // Structural nodes have no reading label.
      result.add(
        _ReadingNode(
          n.identifier,
          n.role,
          n.headingLevel,
          n.checked != 0,
          _readSpan(n.label, n.labelLength),
          _readSpan(n.blockIdentifier, n.blockIdentifierLength),
          ui.Rect.fromLTWH(n.x, n.y, n.width, n.height),
          _readSpan(n.url, n.urlLength),
        ),
      );
    }
    return result;
  } finally {
    calloc.free(node);
    calloc.free(count);
  }
}

final class _DocumentPaintData {
  _DocumentPaintData(
    this.main,
    this.blocks,
    this.readingNodes,
    this.images,
    this.customElements,
  ) {
    // Group immutable metadata once instead of rescanning the whole document
    // for every block on every reveal tick.
    final byBlock = {for (final block in blocks) block.id: block};
    for (final node in readingNodes) {
      if (node.role == 6 || node.role == 14) continue;
      if (node.block.isEmpty) {
        mainReadingNodes.add(node);
      } else {
        byBlock[node.block]?.readingNodes.add(node);
      }
    }
    for (final image in images) {
      if (image.blockIdentifier.isEmpty) {
        mainImages.add(image);
      } else {
        byBlock[image.blockIdentifier]?.images.add(image);
      }
    }
    for (final element in customElements) {
      if (element.blockIdentifier.isEmpty) {
        mainCustomElements.add(element);
      } else {
        byBlock[element.blockIdentifier]?.customElements.add(element);
      }
    }
  }
  final List<_ReadingNode> mainReadingNodes = [];
  final List<MarklineImage> mainImages = [];
  final List<MarklineCustomElementHost> mainCustomElements = [];
  final List<MarklineImage> images;
  final List<MarklineCustomElementHost> customElements;
  final List<_ReadingNode> readingNodes;
  final _PaintData main;
  final List<_BlockData> blocks;
}

_PaintData _copyPaint(
  _Bindings api,
  Pointer<_NativeDocument> document,
  int block,
  bool pinned,
  int foreground, {
  int layer = 0,
}) {
  final list = calloc<Pointer<_NativePaintList>>();
  final items = calloc<Pointer<_NativePaintItem>>();
  final count = calloc<UintPtr>();
  final resourceCount = calloc<UintPtr>();
  final resource = calloc<_NativeResource>();
  try {
    _check(
      api.createPaintList(
        document,
        block,
        pinned ? 1 : 0,
        layer,
        foreground,
        list,
      ),
      'createPaintList',
    );
    _check(
      api.paintListItems(list.value, items, count, resourceCount),
      'paintListItems',
    );
    final geometry = Float64List(count.value * 12);
    final tags = Uint32List(count.value * 3);
    for (var i = 0; i < count.value; i++) {
      final item = items.value[i];
      final g = i * 12;
      geometry[g + 0] = item.x;
      geometry[g + 1] = item.y;
      geometry[g + 2] = item.width;
      geometry[g + 3] = item.height;
      geometry[g + 4] = item.originX;
      geometry[g + 5] = item.originY;
      geometry[g + 6] = item.scaleX;
      geometry[g + 7] = item.scaleY;
      geometry[g + 8] = item.skewX;
      geometry[g + 9] = item.radiusX;
      geometry[g + 10] = item.radiusY;
      geometry[g + 11] = item.strokeWidth;
      final t = i * 3;
      tags[t] = item.kind;
      tags[t + 1] = item.argb;
      tags[t + 2] = item.resourceIndex;
    }
    final resources = <_PaintResourceData>[];
    for (var i = 0; i < resourceCount.value; i++) {
      _check(
        api.paintListResource(list.value, i, resource),
        'paintListResource',
      );
      final value = resource.ref;
      final points = Float64List(value.commandCount * 6);
      final verbs = Uint32List(value.commandCount);
      for (var j = 0; j < value.commandCount; j++) {
        final c = value.commands[j];
        final offset = j * 6;
        points[offset + 0] = c.x1;
        points[offset + 1] = c.y1;
        points[offset + 2] = c.x2;
        points[offset + 3] = c.y2;
        points[offset + 4] = c.x3;
        points[offset + 5] = c.y3;
        verbs[j] = c.verb;
      }
      resources.add(
        _PaintResourceData(
          points,
          verbs,
          value.pngSize == 0
              ? Uint8List(0)
              : Uint8List.fromList(value.png.asTypedList(value.pngSize)),
        ),
      );
    }
    return _PaintData(geometry, tags, resources);
  } finally {
    if (list.value != nullptr) api.paintListRelease(list.value);
    calloc.free(resource);
    calloc.free(resourceCount);
    calloc.free(count);
    calloc.free(items);
    calloc.free(list);
  }
}

String _readSpan(Pointer<Uint8> bytes, int length) =>
    length == 0 ? '' : utf8.decode(bytes.asTypedList(length));

_DocumentPaintData _copyDocumentPaint(
  String path,
  int address,
  int foreground,
  bool playback,
) {
  final api = _Bindings.open(path);
  final document = Pointer<_NativeDocument>.fromAddress(address);
  final count = calloc<UintPtr>();
  final block = calloc<_NativeBlock>();
  try {
    if (playback) _check(api.preparePlayback(document), 'preparePlayback');
    final main = _copyPaint(api, document, -1, false, foreground);
    _check(api.blockCount(document, count), 'blockCount');
    final blocks = <_BlockData>[];
    for (var i = 0; i < count.value; i++) {
      _check(api.block(document, i, block), 'block');
      final b = block.ref;
      blocks.add(
        _BlockData(
          _readSpan(b.identifier, b.identifierLength),
          _decodeBlockKind(b.kind),
          [b.x, b.y, b.width, b.height],
          b.contentWidth,
          b.contentHeight,
          b.pinnedLeadingWidth,
          b.headerHeight,
          _readSpan(b.codeLanguage, b.codeLanguageLength),
          _readSpan(b.codeText, b.codeTextLength),
          b.showsCodeLanguage != 0,
          b.showsCodeCopyButton != 0,
          _copyPaint(
            api,
            document,
            i,
            false,
            foreground,
            layer: playback ? 2 : 0,
          ),
          _copyPaint(
            api,
            document,
            i,
            true,
            foreground,
            layer: playback ? 2 : 0,
          ),
          playback
              ? _copyPaint(api, document, i, false, foreground, layer: 1)
              : null,
          playback
              ? _copyPaint(api, document, i, true, foreground, layer: 1)
              : null,
        ),
      );
    }
    return _DocumentPaintData(
      main,
      blocks,
      _copyReadingNodes(api, document),
      _copyImages(api, document),
      _copyCustomElements(api, document),
    );
  } finally {
    calloc.free(block);
    calloc.free(count);
  }
}

Future<_DocumentPaintData> _paintWorker(
  String path,
  int address,
  int foreground,
  bool playback,
) => Isolate.run(() => _copyDocumentPaint(path, address, foreground, playback));

final class _CanvasPaintData {
  _CanvasPaintData(this.data);
  final _PaintData data;
  final List<ui.Path?> paths = [];
  final List<ui.Image?> images = [];

  static Future<_CanvasPaintData> create(_PaintData data) async {
    final result = _CanvasPaintData(data);
    try {
      for (final resource in data.resources) {
        ui.Image? image;
        ui.Path? path;
        if (resource.png.isNotEmpty) {
          final codec = await ui.instantiateImageCodec(resource.png);
          try {
            image = (await codec.getNextFrame()).image;
          } finally {
            codec.dispose();
          }
        } else {
          path = ui.Path();
          final p = resource.points;
          for (var i = 0; i < resource.verbs.length; i++) {
            final n = i * 6;
            switch (resource.verbs[i]) {
              case 0:
                path.moveTo(p[n], p[n + 1]);
                break;
              case 1:
                path.lineTo(p[n], p[n + 1]);
                break;
              case 2:
                path.quadraticBezierTo(p[n], p[n + 1], p[n + 2], p[n + 3]);
                break;
              case 3:
                path.cubicTo(
                  p[n],
                  p[n + 1],
                  p[n + 2],
                  p[n + 3],
                  p[n + 4],
                  p[n + 5],
                );
                break;
              case 4:
                path.close();
                break;
              default:
                throw StateError('Unknown native path verb');
            }
          }
        }
        result.paths.add(path);
        result.images.add(image);
      }
      // Paths and decoded images now own the drawable content. Drop the
      // isolate transfer buffers instead of retaining a second representation.
      data.resources.clear();
      return result;
    } catch (_) {
      result.dispose();
      rethrow;
    }
  }

  void dispose() {
    for (final image in images) {
      image?.dispose();
    }
  }
}

final class _CanvasDocument {
  _CanvasDocument(
    this.source,
    this.input,
    this.size,
    this.data,
    this.main,
    this.blocks,
    this.backgrounds,
    this.playbackPrepared,
  );
  final MarklineDocument source;
  final MarklineDocument
  input; // Identity only: the caller may dispose its wrapper.
  final MarklineSize size;
  final _DocumentPaintData data;
  final _CanvasPaintData main;
  final List<(_CanvasPaintData, _CanvasPaintData)> blocks;
  final List<(_CanvasPaintData, _CanvasPaintData)> backgrounds;
  final bool playbackPrepared;

  static Future<_CanvasDocument> create(
    MarklineDocument document,
    int foreground, {
    MarklineDocument? input,
    bool playback = false,
  }) async {
    final retained = document.retain();
    final owned = <_CanvasPaintData>[];
    try {
      final size = retained.size;
      final data = await _paintWorker(
        retained._api.path,
        retained._pointer.address,
        foreground,
        playback,
      );
      final main = await _CanvasPaintData.create(data.main);
      owned.add(main);
      final blocks = <(_CanvasPaintData, _CanvasPaintData)>[];
      final backgrounds = <(_CanvasPaintData, _CanvasPaintData)>[];
      for (final b in data.blocks) {
        final body = await _CanvasPaintData.create(b.body);
        owned.add(body);
        final pinned = await _CanvasPaintData.create(b.pinned);
        owned.add(pinned);
        blocks.add((body, pinned));
        if (playback) {
          final background = await _CanvasPaintData.create(b.bodyBackground!);
          owned.add(background);
          final pinnedBackground = await _CanvasPaintData.create(
            b.pinnedBackground!,
          );
          owned.add(pinnedBackground);
          backgrounds.add((background, pinnedBackground));
        }
      }
      return _CanvasDocument(
        retained,
        input ?? document,
        size,
        data,
        main,
        blocks,
        backgrounds,
        playback,
      );
    } catch (_) {
      for (final item in owned) {
        item.dispose();
      }
      retained.dispose();
      rethrow;
    }
  }

  void dispose() {
    source.dispose();
    for (final pair in backgrounds) {
      pair.$1.dispose();
      pair.$2.dispose();
    }
    main.dispose();
    for (final block in blocks) {
      block.$1.dispose();
      block.$2.dispose();
    }
  }
}
