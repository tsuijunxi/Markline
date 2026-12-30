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
  _PaintResourceData(
    this.points,
    this.verbs,
    this.png,
    this.slot,
    this.previousSlot,
  );
  final int slot, previousSlot;
  static final noPoints = Float64List(0);
  static final noVerbs = Uint32List(0);
  static final noImage = Uint8List(0);
  final Float64List points;
  final Uint32List verbs;
  final Uint8List png;
}

final class _PaintData {
  _PaintData(this.geometry, this.tags, this.resources) : pages = null;
  _PaintData.segmented(this.pages)
    : geometry = Float64List(0),
      tags = Uint32List(0),
      resources = [];
  // Null entries borrow the corresponding page of this job's retained input.
  final List<_PaintData?>? pages;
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
  // Null if the recording is shared with the previous publication, or
  // the block has no pinned gutter. Metadata above is always freshly read.
  final _PaintData? body, pinned;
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
  required Pointer<_NativePaintCache> cache,
  required Pointer<_NativePaintCache> previous,
  int layer = 0,
  Pointer<_NativeDocument>? prior,
}) {
  final list = calloc<Pointer<_NativePaintList>>();
  final items = calloc<Pointer<_NativePaintItem>>();
  final count = calloc<UintPtr>();
  final resourceCount = calloc<UintPtr>();
  final resource = calloc<_NativeResource>();
  final slots = calloc<Uint32>(2);
  _PaintData copy(Pointer<_NativePaintList> handle) {
    _check(
      api.paintListItems(handle, items, count, resourceCount),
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
        cache != nullptr
            ? api.cachedResource(handle, i, resource, slots)
            : api.paintListResource(handle, i, resource),
        'paintListResource',
      );
      final value = resource.ref;
      final points = value.commandCount == 0
          ? _PaintResourceData.noPoints
          : Float64List(value.commandCount * 6);
      final verbs = value.commandCount == 0
          ? _PaintResourceData.noVerbs
          : Uint32List(value.commandCount);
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
              ? _PaintResourceData.noImage
              : Uint8List.fromList(value.png.asTypedList(value.pngSize)),
          slots[0],
          slots[1],
        ),
      );
    }
    return _PaintData(geometry, tags, resources);
  }

  try {
    if (cache != nullptr && api.hasPaintPages && (block == -1 || layer == 2)) {
      final owner = calloc<Pointer<Void>>();
      final lists = calloc<Pointer<Pointer<_NativePaintList>>>();
      final length = calloc<UintPtr>();
      try {
        _check(
          api.createPaintPages(
            document,
            prior ?? nullptr,
            block,
            pinned ? 1 : 0,
            foreground,
            cache,
            previous,
            owner,
            lists,
            length,
          ),
          'createPaintPages',
        );
        if (length.value == 1) return copy(lists.value[0]);
        return _PaintData.segmented([
          for (int i = 0; i < length.value; i++)
            lists.value[i] == nullptr ? null : copy(lists.value[i]),
        ]);
      } finally {
        if (owner.value != nullptr) api.releasePaintPages(owner.value);
        calloc.free(owner);
        calloc.free(lists);
        calloc.free(length);
      }
    }
    _check(
      cache != nullptr
          ? api.createCachedPaintList(
              document,
              block,
              pinned ? 1 : 0,
              layer,
              foreground,
              cache,
              previous,
              list,
            )
          : api.createPaintList(
              document,
              block,
              pinned ? 1 : 0,
              layer,
              foreground,
              list,
            ),
      'createPaintList',
    );
    return copy(list.value);
  } finally {
    if (list.value != nullptr) api.paintListRelease(list.value);
    calloc.free(slots);
    calloc.free(resource);
    calloc.free(resourceCount);
    calloc.free(count);
    calloc.free(items);
    calloc.free(list);
  }
}

String _readSpan(Pointer<Uint8> bytes, int length) =>
    length == 0 ? '' : utf8.decode(bytes.asTypedList(length));

// Only the worker needs the masks. Transfer the compact remap separately so
// it can be dropped once the UI has assembled this publication.
typedef _PaintRecording = (_DocumentPaintData, Uint32List?);

_PaintRecording _copyDocumentPaint(
  String path,
  int address,
  int foreground,
  bool playback,
  int cacheAddress,
  int previousCacheAddress,
  int previousAddress,
) {
  final api = _Bindings.open(path);
  final document = Pointer<_NativeDocument>.fromAddress(address);
  final count = calloc<UintPtr>();
  Pointer<_NativeBlock> block = nullptr;
  Pointer<Uint32> reuse = nullptr;
  final old = Pointer<_NativeDocument>.fromAddress(previousAddress);
  final cache = Pointer<_NativePaintCache>.fromAddress(cacheAddress);
  final previous = Pointer<_NativePaintCache>.fromAddress(previousCacheAddress);
  _PaintData paint(int block, bool pinned, int layer) => _copyPaint(
    api,
    document,
    block,
    pinned,
    foreground,
    layer: layer,
    prior: old,
    cache: cache,
    previous: previous,
  );
  try {
    if (playback) _check(api.preparePlayback(document), 'preparePlayback');
    final main = paint(-1, false, 0);
    _check(api.blockCount(document, count), 'blockCount');
    final blocks = <_BlockData>[];
    var hasReusedLayers = false;
    if (old != nullptr && count.value > 0) reuse = calloc<Uint32>(count.value);
    // Copy borrowed strings before returning from this worker. Old native
    // libraries retain the original one-block entry points.
    final batch = count.value > 0 && api.hasBlockBatch;
    if (count.value > 0) block = calloc<_NativeBlock>(batch ? count.value : 1);
    if (batch) {
      _check(
        api.blockBatch(document, old, count.value, block, reuse),
        'blockBatch',
      );
    }
    for (var i = 0; i < count.value; i++) {
      if (!batch) {
        _check(api.block(document, i, block), 'block');
        if (old != nullptr) {
          _check(api.reusableBlock(document, old, i, reuse + i), 'reusableBlock');
        }
      }
      final b = (block + (batch ? i : 0)).ref;
      final mask = old == nullptr ? 0 : reuse[i];
      if (mask != 0) hasReusedLayers = true;
      final body = mask & 1 == 0;
      final pinned = b.pinnedLeadingWidth > 0 && mask & 2 == 0;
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
          body ? paint(i, false, playback ? 2 : 0) : null,
          pinned ? paint(i, true, playback ? 2 : 0) : null,
          playback && body ? paint(i, false, 1) : null,
          playback && pinned ? paint(i, true, 1) : null,
        ),
      );
    }
    Uint32List? carried;
    if (hasReusedLayers &&
        cache != nullptr &&
        previous != nullptr &&
        api.hasCarryBlocks) {
      final slots = calloc<Pointer<Uint32>>();
      final length = calloc<UintPtr>();
      try {
        _check(
          api.carryBlocks(cache, previous, reuse, count.value, slots, length),
          'carryBlocks',
        );
        if (length.value > 0) {
          carried = Uint32List.fromList(slots.value.asTypedList(length.value));
        }
      } finally {
        calloc.free(length);
        calloc.free(slots);
      }
    }
    return (
      _DocumentPaintData(
        main,
        blocks,
        _copyReadingNodes(api, document),
        _copyImages(api, document),
        _copyCustomElements(api, document),
      ),
      carried,
    );
  } finally {
    if (reuse != nullptr) calloc.free(reuse);
    if (block != nullptr) calloc.free(block);
    calloc.free(count);
  }
}

Future<_PaintRecording> _paintWorker(
  String path,
  int address,
  int foreground,
  bool playback,
  int cache,
  int previousCache,
  int previous,
) {
  _PaintRecording copy() => _copyDocumentPaint(
    path,
    address,
    foreground,
    playback,
    cache,
    previousCache,
    previous,
  );
  // One-shot documents can transfer the complete result on isolate exit.
  return playback ? _publicationWorker.run(copy) : Isolate.run(copy);
}

// A glyph slot may be referenced by many pages and successive publications.
// Resolve it once on the UI isolate, only when a visible item needs the path.
// Drop the encoded points as soon as the native path has taken ownership.
final class _GlyphPath {
  _GlyphPath(this._resource);
  _PaintResourceData? _resource;
  ui.Path? _path;

  ui.Path resolve() {
    final resource = _resource;
    if (resource == null) return _path!;
    final path = ui.Path();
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
          path.cubicTo(p[n], p[n + 1], p[n + 2], p[n + 3], p[n + 4], p[n + 5]);
          break;
        case 4:
          path.close();
          break;
        default:
          throw StateError('Unknown native path verb');
      }
    }
    _path = path;
    _resource = null;
    return path;
  }
}

final class _CanvasPaintData {
  _CanvasPaintData(this.data);
  final _PaintData data;
  final List<_CanvasPaintData> pages = [];
  ui.Picture? picture;
  ({double top, double bottom})? _band;
  bool _painted = false;

  // Only reused pages need a band. Work from the compact geometry in the
  // receiving isolate, without growing the message for every paint list.
  void _prepareReuse() {
    if (!_painted && picture != null) {
      // Never discard commands, paths or images. A scroll before the next
      // publication can always repaint this page directly.
      picture!.dispose();
      picture = null;
    }
    if (picture != null || data.tags.isEmpty) return;
    if (_band == null) {
      final g = data.geometry;
      var top = double.infinity, bottom = double.negativeInfinity;
      for (var i = 0; i < g.length; i += 12) {
        final pad = g[i + 11].abs() + 1;
        top = math.min(top, g[i + 1] - pad);
        bottom = math.max(bottom, g[i + 1] + g[i + 3] + pad);
      }
      _band = (top: top, bottom: bottom);
    }
    if (_painted) preparePicture();
  }

  int get tagCount => pages.isEmpty
      ? data.tags.length
      : pages.fold(0, (total, page) => total + page.data.tags.length);
  final List<_GlyphPath?> paths = [];
  final List<ui.Image?> images = [];

  int _owners = 1;
  _CanvasPaintData retain() {
    _owners++;
    return this;
  }

  static Future<_CanvasPaintData> create(
    _PaintData data,
    List<_GlyphPath> slots,
    List<_GlyphPath> prior,
    _CanvasPaintData? previous,
  ) async {
    final result = _CanvasPaintData(data);
    try {
      final pages = data.pages;
      if (pages != null) {
        for (var i = 0; i < pages.length; ++i) {
          final page = pages[i];
          if (page == null) {
            final retained = previous!.pages[i];
            retained._prepareReuse();
            result.pages.add(retained.retain());
          } else {
            result.pages.add(await create(page, slots, prior, null));
          }
        }
        pages.clear();
        return result;
      }
      for (final resource in data.resources) {
        ui.Image? image;
        _GlyphPath? path;
        if (resource.previousSlot != 0) {
          path = prior[resource.previousSlot - 1];
        } else if (resource.slot != 0 && resource.slot <= slots.length) {
          path = slots[resource.slot - 1];
        } else if (resource.png.isNotEmpty) {
          final codec = await ui.instantiateImageCodec(resource.png);
          try {
            image = (await codec.getNextFrame()).image;
          } finally {
            codec.dispose();
          }
        } else {
          path = _GlyphPath(resource);
          // A one-shot list has no visibility cache. Keep its eager path.
          if (resource.slot == 0) path.resolve();
        }
        if (resource.slot > slots.length) {
          if (resource.slot != slots.length + 1 || path == null)
            throw StateError('Invalid path slot');
          slots.add(path);
        }
        result.paths.add(path);
        result.images.add(image);
      }
      // Slots now own the pending outlines. Images have already been decoded.
      data.resources.clear();
      return result;
    } catch (_) {
      result.dispose();
      rethrow;
    }
  }

  // Only a page actually reused by a successor earns a picture. Record in
  // local coordinates so viewport and reveal clips remain caller-owned.
  void preparePicture() {
    if (picture != null || data.tags.isEmpty) return;
    final recorder = ui.PictureRecorder();
    _NativePainter(this)
        .paint(ui.Canvas(recorder, ui.Rect.largest), ui.Size.zero);
    picture = recorder.endRecording();
  }

  void dispose() {
    if (--_owners != 0) return;
    for (final page in pages) {
      page.dispose();
    }
    picture?.dispose();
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
    this.foreground,
    this.cache,
    this.paths,
  );
  final MarklineDocument source;
  final MarklineDocument
  input; // Identity only: the caller may dispose its wrapper.
  final MarklineSize size;
  final _DocumentPaintData data;
  final _CanvasPaintData main;
  final List<(_CanvasPaintData, _CanvasPaintData?)> blocks;
  final List<(_CanvasPaintData, _CanvasPaintData?)> backgrounds;
  final bool playbackPrepared;
  final int foreground;
  final Pointer<_NativePaintCache> cache;
  final List<_GlyphPath> paths;
  int _owners = 1;

  static Future<_CanvasDocument> create(
    MarklineDocument document,
    int foreground, {
    MarklineDocument? input,
    _CanvasDocument? previous,
    bool playback = false,
  }) async {
    final retained = document.retain();
    final owned = <_CanvasPaintData>[];
    final paths = <_GlyphPath>[];
    Pointer<_NativePaintCache> cache = nullptr;
    _CanvasDocument? baseline;
    try {
      final size = retained.size;
      if (playback && retained._api.hasPaintCache) {
        cache = retained._api.createPaintCache();
        if (cache != nullptr &&
            previous != null &&
            previous.cache != nullptr &&
            identical(retained._api, previous.source._api) &&
            previous.foreground == foreground &&
            retained.sourceExtends(previous.source)) {
          // Keep the exact input alive across worker completion and async PNG
          // decoding, even if a newer publication wins or the view unmounts.
          baseline = previous;
          baseline._owners++;
        }
      }
      final (data, carried) = await _paintWorker(
        retained._api.path,
        retained._pointer.address,
        foreground,
        playback,
        cache.address,
        baseline?.cache.address ?? 0,
        baseline?.source._pointer.address ?? 0,
      );
      final prior = baseline?.paths ?? const <_GlyphPath>[];
      Future<_CanvasPaintData> record(
        _PaintData? data,
        _CanvasPaintData? old,
      ) async {
        final value = data == null
            ? old!.retain()
            : await _CanvasPaintData.create(data, paths, prior, old);
        owned.add(value);
        return value;
      }

      // A fully retained layer pair has no new slots or images. Preserve the
      // same ownership and error cleanup without awaiting each layer again.
      void retainPair((_CanvasPaintData, _CanvasPaintData?) pair) {
        owned.add(pair.$1.retain());
        if (pair.$2 != null) owned.add(pair.$2!.retain());
      }

      final main = await record(data.main, baseline?.main);
      final blocks = <(_CanvasPaintData, _CanvasPaintData?)>[];
      final backgrounds = <(_CanvasPaintData, _CanvasPaintData?)>[];
      for (var i = 0; i < data.blocks.length; i++) {
        final b = data.blocks[i];
        final hasPrior = baseline != null && i < baseline.blocks.length;
        final old = hasPrior ? baseline.blocks[i] : null;
        if (old != null &&
            b.body == null &&
            b.pinned == null &&
            b.bodyBackground == null &&
            b.pinnedBackground == null &&
            (b.pinnedWidth > 0) == (old.$2 != null)) {
          retainPair(old);
          blocks.add(old);
          if (playback) {
            final background = baseline!.backgrounds[i];
            retainPair(background);
            backgrounds.add(background);
          }
          continue;
        }
        final body = await record(b.body, old?.$1);
        final pinned = b.pinnedWidth > 0
            ? await record(b.pinned, old?.$2)
            : null;
        blocks.add((body, pinned));
        if (playback) {
          final priorBg = hasPrior ? baseline.backgrounds[i] : null;
          final background = await record(b.bodyBackground, priorBg?.$1);
          final pinnedBackground = b.pinnedWidth > 0
              ? await record(b.pinnedBackground, priorBg?.$2)
              : null;
          backgrounds.add((background, pinnedBackground));
        }
      }
      // Native assigns carried slots after every freshly recorded layer.
      if (carried != null) {
        for (final slot in carried) {
          paths.add(prior[slot - 1]);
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
        foreground,
        cache,
        paths,
      );
    } catch (_) {
      for (final item in owned) {
        item.dispose();
      }
      if (cache != nullptr) retained._api.releasePaintCache(cache);
      retained.dispose();
      rethrow;
    } finally {
      baseline?.dispose();
    }
  }

  void dispose() {
    if (--_owners != 0) return;
    if (cache != nullptr) source._api.releasePaintCache(cache);
    source.dispose();
    for (final pair in backgrounds) {
      pair.$1.dispose();
      pair.$2?.dispose();
    }
    main.dispose();
    for (final block in blocks) {
      block.$1.dispose();
      block.$2?.dispose();
    }
  }
}
