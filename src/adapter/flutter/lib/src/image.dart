//
//  image.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// A published image in the same document, with UTF-8 source identity and logical
/// geometry. A nonempty [blockIdentifier] places it in a hosted table viewport.
final class MarklineImage {
  const MarklineImage(
    this.index,
    this.url,
    this.label,
    this.blockIdentifier,
    this.sourceStart,
    this.sourceEnd,
    this.rect,
  );
  final int index, sourceStart, sourceEnd;
  final String url, label, blockIdentifier;
  final ui.Rect rect;
}

/// Supplies Flutter image loading/caching, for example authenticated network or
/// business-owned assets. The C++ engine continues to own image placement.
typedef MarklineImageProvider =
    widgets.ImageProvider<Object> Function(MarklineImage image);

List<MarklineImage> _copyImages(
  _Bindings api,
  Pointer<_NativeDocument> document,
) {
  final count = calloc<UintPtr>();
  final image = calloc<_NativeImage>();
  try {
    _check(api.imageCount(document, count), 'imageCount');
    final result = <MarklineImage>[];
    for (var i = 0; i < count.value; i++) {
      _check(api.image(document, i, image), 'image');
      final value = image.ref;
      result.add(
        MarklineImage(
          i,
          _readSpan(value.url, value.urlLength),
          _readSpan(value.label, value.labelLength),
          _readSpan(value.blockIdentifier, value.blockIdentifierLength),
          value.sourceStart,
          value.sourceEnd,
          ui.Rect.fromLTWH(value.x, value.y, value.width, value.height),
        ),
      );
    }
    return result;
  } finally {
    calloc.free(image);
    calloc.free(count);
  }
}

widgets.ImageProvider<Object> _defaultImageProvider(MarklineImage image) {
  final uri = Uri.parse(image.url);
  if (uri.scheme.isEmpty) return widgets.AssetImage(image.url);
  if (uri.scheme == 'http' || uri.scheme == 'https')
    return widgets.NetworkImage(image.url);
  throw UnsupportedError('Supply an imageProvider for ${uri.scheme} images');
}

final class _DocumentImage extends widgets.StatefulWidget {
  const _DocumentImage({
    required this.image,
    required this.onSize,
    required this.semanticsProvidedByParent,
    this.provider,
    this.onError,
  });
  final MarklineImage image;
  final bool semanticsProvidedByParent;
  final MarklineImageProvider? provider;
  final void Function(MarklineImage, MarklineSize) onSize;
  final void Function(Object, StackTrace)? onError;
  @override
  widgets.State<_DocumentImage> createState() => _DocumentImageState();
}

final class _DocumentImageState extends widgets.State<_DocumentImage> {
  widgets.ImageStream? _stream;
  widgets.ImageStreamListener? _listener;
  widgets.ImageProvider<Object>? _provider;
  widgets.ImageInfo? _info;
  Object? _error;
  int _generation = 0;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    _resolve();
  }

  @override
  void didUpdateWidget(_DocumentImage oldWidget) {
    super.didUpdateWidget(oldWidget);
    _resolve();
  }

  void _reportSize() {
    final info = _info;
    if (info == null) return;
    final size = MarklineSize(
      info.image.width / info.scale,
      info.image.height / info.scale,
    );
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted && identical(_info, info)) widget.onSize(widget.image, size);
    });
  }

  void _replaceInfo(widgets.ImageInfo? info) {
    final previous = _info;
    _info = info;
    if (previous != null) {
      widgets.WidgetsBinding.instance.addPostFrameCallback(
        (_) => previous.dispose(),
      );
    }
  }

  void _resolve() {
    try {
      final provider = (widget.provider ?? _defaultImageProvider)(widget.image);
      final next = provider.resolve(
        widgets.createLocalImageConfiguration(context),
      );
      _provider = provider;
      if (_stream?.key == next.key) {
        _reportSize();
        return;
      }
      if (_listener != null) _stream?.removeListener(_listener!);
      final generation = ++_generation;
      _stream = next;
      _replaceInfo(null);
      _error = null;
      _listener = widgets.ImageStreamListener(
        (info, synchronous) {
          if (!mounted || generation != _generation) {
            info.dispose();
            return;
          }
          setState(() {
            _replaceInfo(info);
            _error = null;
          });
          _reportSize();
        },
        onError: (Object error, StackTrace? stack) {
          if (!mounted || generation != _generation) return;
          setState(() {
            _error = error;
            _replaceInfo(null);
          });
          widget.onError?.call(error, stack ?? StackTrace.current);
        },
      );
      next.addListener(_listener!);
    } catch (error, stack) {
      _error = error;
      widget.onError?.call(error, stack);
    }
  }

  Future<void> _retry() async {
    final provider = _provider;
    try {
      if (provider != null)
        await provider.evict(
          configuration: widgets.createLocalImageConfiguration(context),
        );
      if (!mounted) return;
      if (_listener != null) _stream?.removeListener(_listener!);
      _stream = null;
      setState(_resolve);
    } catch (error, stack) {
      if (mounted) widget.onError?.call(error, stack);
    }
  }

  @override
  void dispose() {
    _generation++;
    if (_listener != null) _stream?.removeListener(_listener!);
    _replaceInfo(null);
    super.dispose();
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final info = _info;
    final content = widgets.Semantics(
      identifier: 'markline-image-${widget.image.sourceStart}',
      image: true,
      button: _error != null,
      label: _error == null
          ? widget.image.label
          : 'Retry image: ${widget.image.label}',
      onTap: _error == null ? null : _retry,
      child: widgets.ExcludeSemantics(
        child: _error != null
            ? widgets.GestureDetector(
                onTap: _retry,
                behavior: widgets.HitTestBehavior.opaque,
                child: const widgets.ColoredBox(
                  color: ui.Color(0xfff3f4f6),
                  child: widgets.Center(child: widgets.Text('Retry image')),
                ),
              )
            : info != null
            ? widgets.RawImage(
                image: info.image,
                scale: info.scale,
                fit: widgets.BoxFit.contain,
              )
            : const widgets.ColoredBox(color: ui.Color(0xfff3f4f6)),
      ),
    );
    return widgets.ExcludeSemantics(
      excluding: widget.semanticsProvidedByParent && _error == null,
      child: content,
    );
  }
}
