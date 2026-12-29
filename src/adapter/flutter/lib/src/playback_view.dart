//
//  playback_view.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

// The view owns this clock; its document is borrowed from the retained drawing.
// Index preparation, glyph pacing and source resume all stay in the core.
final class _ViewPlayback extends foundation.ChangeNotifier {
  _ViewPlayback(widgets.TickerProvider vsync, this.changed, this.viewports) {
    ticker = vsync.createTicker(_tick);
  }
  final void Function() changed;
  final List<MarklinePlaybackViewport> Function() viewports;
  late final scheduler.Ticker ticker;
  MarklineDocument? document;
  MarklinePlaybackFrame? frame;
  Duration? lastElapsed;
  double progress = 0, minimumHeight = 0, fullHeight = 0, rate = 60;
  bool active = false, paused = false, includeText = false;

  double get height => frame == null
      ? fullHeight
      : frame!.complete
      ? fullHeight
      : math.max(frame!.contentHeight, minimumHeight);

  void bind(MarklineDocument next) {
    final previous = document;
    final resume =
        previous != null && frame != null && next.sourceExtends(previous)
        ? frame!.sourceEnd
        : -1;
    final oldHeight = height;
    document = next;
    fullHeight = next.size.height;
    minimumHeight = resume >= 0 ? math.min(oldHeight, fullHeight) : 0;
    frame = next.playbackFrame(
      0,
      resumeSource: resume,
      includeText: includeText,
    );
    progress = frame!.progress;
    sync();
  }

  void configure({
    required bool active,
    required bool paused,
    required double rate,
    required bool includeText,
  }) {
    if (!rate.isFinite || rate <= 0 || rate > 10000)
      throw ArgumentError.value(rate, 'playbackRate');
    this.active = active;
    this.paused = paused;
    this.rate = rate;
    if (includeText != this.includeText) {
      this.includeText = includeText;
      frame = document?.playbackFrame(progress, includeText: includeText);
    }
    sync();
  }

  void sync() {
    final run = active && !paused && frame != null && !frame!.complete;
    if (run && !ticker.isActive) {
      lastElapsed = null;
      ticker.start();
    }
    if (!run && ticker.isActive) {
      ticker.stop();
      lastElapsed = null;
    }
  }

  void _tick(Duration elapsed) {
    final previous = lastElapsed ?? Duration.zero;
    lastElapsed = elapsed;
    if (document == null || frame == null) return;
    final seconds = ((elapsed - previous).inMicroseconds / 1000000).clamp(
      0.0,
      0.15,
    );
    if (seconds == 0) return;
    progress = document!.advancePlayback(
      progress,
      seconds * rate,
      viewports: viewports(),
    );
    // Fractional budget changes alone do not invalidate the retained picture.
    if (progress < frame!.nextProgress && progress < frame!.total) return;
    frame = document!.playbackFrame(progress, includeText: includeText);
    sync();
    // Publications and completion change interaction/semantics ownership.
    // Intermediate ticks only move the existing clips and visible extent.
    if (!frame!.complete) notifyListeners();
    changed();
  }

  void clear() {
    ticker.stop();
    document = null;
    frame = null;
    lastElapsed = null;
    progress = 0;
    minimumHeight = 0;
    fullHeight = 0;
  }

  @override
  void dispose() {
    clear();
    ticker.dispose();
    super.dispose();
  }
}

// Same decaying peak estimate as the native PlaybackBuildBudget. This is a
// refill safety margin, not a performance report or a fixed per-frame budget.
final class _PlaybackBuildBudget {
  double _preparation = -1, _mount = -1;
  double get leadSeconds => _preparation < 0
      ? 0.5
      : 0.05 + 1.5 * (_preparation + math.max(0, _mount));
  double _observe(double peak, double seconds) =>
      seconds.isFinite && seconds >= 0
      ? math.max(seconds, math.max(0, peak) * 0.9)
      : peak;
  void observePreparation(double seconds) =>
      _preparation = _observe(_preparation, seconds);
  void observeMount(double seconds) => _mount = _observe(_mount, seconds);
}

widgets.Widget _revealMask(
  _ViewPlayback? playback,
  ui.Offset origin,
  widgets.Widget child, {
  bool chrome = false,
}) {
  if (playback == null) return child;
  return widgets.ClipPath(
    clipBehavior: ui.Clip.hardEdge,
    clipper: _PlaybackClip(playback, origin, chrome),
    child: child,
  );
}

final class _PlaybackClip extends widgets.CustomClipper<ui.Path> {
  _PlaybackClip(this.playback, this.origin, this.chrome)
    : publication = playback.document,
      super(reclip: playback);

  final _ViewPlayback playback;
  final MarklineDocument? publication;
  final ui.Offset origin;
  final bool chrome;
  @override
  ui.Path getClip(ui.Size size) {
    final path = ui.Path();
    final frame = playback.frame;
    if (frame == null || frame.complete)
      return path..addRect(ui.Offset.zero & size);
    final rects = chrome && frame.chromeClips.isNotEmpty
        ? frame.chromeClips
        : frame.clips;
    if (origin == ui.Offset.zero) {
      for (final rect in rects) path.addRect(rect);
    } else {
      final delta = -origin;
      for (final rect in rects) path.addRect(rect.shift(delta));
    }
    return path;
  }

  @override
  bool shouldReclip(_PlaybackClip old) =>
      !identical(playback, old.playback) ||
      !identical(publication, old.publication) ||
      origin != old.origin ||
      chrome != old.chrome;
}

widgets.Widget _playbackViewport(
  MarklineSize size,
  _ViewPlayback? playback,
  widgets.Widget child,
  void Function(String, double) onOffset,
) {
  child = widgets.NotificationListener<widgets.ScrollNotification>(
    onNotification: (notice) {
      if (notice.metrics.axis == widgets.Axis.horizontal) {
        final host = notice.context
            ?.findAncestorWidgetOfExactType<_HostedBlock>();
        if (host != null) onOffset(host.block.id, notice.metrics.pixels);
      }
      return false;
    },
    child: child,
  );
  if (playback == null)
    return widgets.SizedBox(
      width: size.width,
      height: size.height,
      child: child,
    );
  return _PlaybackExtent(
    playback: playback,
    width: size.width,
    child: widgets.ClipRect(
      child: widgets.OverflowBox(
        alignment: widgets.Alignment.topLeft,
        minWidth: size.width,
        maxWidth: size.width,
        minHeight: size.height,
        maxHeight: size.height,
        child: widgets.SizedBox(
          width: size.width,
          height: size.height,
          child: _revealMask(
            playback,
            ui.Offset.zero,
            widgets.ExcludeSemantics(
              child: widgets.IgnorePointer(child: child),
            ),
            chrome: true,
          ),
        ),
      ),
    ),
  );
}

// Keep the full document under fixed constraints. Only the outer viewport
// participates in the parent list's changing height.
final class _PlaybackExtent extends widgets.SingleChildRenderObjectWidget {
  const _PlaybackExtent({
    required this.playback,
    required this.width,
    required super.child,
  });

  final _ViewPlayback playback;
  final double width;

  @override
  _RenderPlaybackExtent createRenderObject(widgets.BuildContext context) =>
      _RenderPlaybackExtent(playback, width);

  @override
  void updateRenderObject(
    widgets.BuildContext context,
    _RenderPlaybackExtent renderObject,
  ) {
    renderObject.update(playback, width);
  }
}

final class _RenderPlaybackExtent extends rendering.RenderConstrainedBox {
  _RenderPlaybackExtent(this._playback, this._width)
    : super(
        additionalConstraints: rendering.BoxConstraints.tightFor(
          width: _width,
          height: _playback.height,
        ),
      );

  _ViewPlayback _playback;
  double _width;

  void update(_ViewPlayback playback, double width) {
    if (!identical(playback, _playback)) {
      if (attached) _playback.removeListener(_resize);
      _playback = playback;
      if (attached) _playback.addListener(_resize);
    }
    _width = width;
    _resize();
  }

  void _resize() {
    final height = _playback.height;
    if (additionalConstraints.maxHeight == height &&
        additionalConstraints.maxWidth == _width)
      return;
    additionalConstraints = rendering.BoxConstraints.tightFor(
      width: _width,
      height: height,
    );
  }

  @override
  void attach(rendering.PipelineOwner owner) {
    super.attach(owner);
    _playback.addListener(_resize);
    _resize();
  }

  @override
  void detach() {
    _playback.removeListener(_resize);
    super.detach();
  }
}

widgets.Widget _documentSemantics(
  _ViewPlayback? playback, {
  required widgets.Widget child,
}) {
  widgets.Widget wrap(widgets.Widget content) => widgets.Semantics(
    container: true,
    explicitChildNodes: true,
    label: 'Markdown document',
    value: playback?.frame?.text,
    identifier: 'markline-document',
    child: content,
  );

  if (playback == null || !playback.includeText) return wrap(child);
  return widgets.ListenableBuilder(
    listenable: playback,
    builder: (_, content) => wrap(content!),
    child: child,
  );
}
