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
final class _ViewPlayback {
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

  void dispose() {
    clear();
    ticker.dispose();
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
  MarklinePlaybackFrame? frame,
  ui.Offset origin,
  widgets.Widget child, {
  bool chrome = false,
}) {
  if (frame == null || frame.complete) return child;
  return widgets.ClipPath(
    clipBehavior: ui.Clip.hardEdge,
    clipper: _PlaybackClip(frame, origin, chrome),
    child: child,
  );
}

final class _PlaybackClip extends widgets.CustomClipper<ui.Path> {
  const _PlaybackClip(this.frame, this.origin, this.chrome);
  final MarklinePlaybackFrame frame;
  final ui.Offset origin;
  final bool chrome;
  @override
  ui.Path getClip(ui.Size size) {
    final path = ui.Path();
    final rects = chrome && frame.chromeClips.isNotEmpty
        ? frame.chromeClips
        : frame.clips;
    for (final rect in rects) path.addRect(rect.shift(-origin));
    return path;
  }

  @override
  bool shouldReclip(_PlaybackClip old) =>
      !identical(frame, old.frame) ||
      origin != old.origin ||
      chrome != old.chrome;
}

widgets.Widget _playbackViewport(
  MarklineSize size,
  MarklinePlaybackFrame? frame,
  double height,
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
  if (frame == null || frame.complete)
    return widgets.SizedBox(
      width: size.width,
      height: size.height,
      child: child,
    );
  return widgets.SizedBox(
    width: size.width,
    height: height,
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
            frame,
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
