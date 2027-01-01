//
//  markline_view.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// Paints an already laid-out document without embedding a native platform view.
/// Build with the available logical width; place this widget in the host's
/// vertical scroll view. The widget retains its visible document and rebuilds
/// resource geometry on a worker when decoded image dimensions become available.
/// Link activations are delivered to the host. Business chrome mounts around
/// declared Markdown bodies in the same document.
final class MarklineView extends widgets.StatefulWidget {
  const MarklineView({
    super.key,
    required this.document,
    this.foreground = const ui.Color(0xff1f2937),
    this.onError,
    this.summaryLineLimit = 0,
    this.onSummaryChanged,
    this.imageProvider,
    this.onLink,
    this.onActivate,
    this.onDefaultAction,
    this.selectionEnabled = true,
    this.selectionController,
    this.selectionColor = const ui.Color(0x663399ff),
    this.onSelectionChanged,
    this.selectionActions = const [],
    this.onSelectionAction,
    this.searchQuery = '',
    this.searchCaseSensitive = true,
    this.activeSearchMatch = -1,
    this.revealActiveSearchMatch = false,
    this.searchHighlight = const ui.Color(0x66ffd54f),
    this.activeSearchHighlight = const ui.Color(0x99ff9800),
    this.onSearchResults,
    this.playbackEnabled = false,
    this.playbackPaused = false,
    this.playbackRate = 60,
    this.playbackFinal = true,
    this.onPlaybackChanged,
    this.onPlaybackComplete,
    this.onBuildDemandChanged,
  });
  final MarklineDocument document;

  /// Queries summary geometry after each published layout, including image
  /// relayout. Does not clip this view; use MarklineSummaryView for preview UI.
  final int summaryLineLimit;
  final void Function(MarklineSummary)? onSummaryChanged;

  /// Long-press selection reuses native text/geometry. Requires an ancestor
  /// Overlay for selection handles/menu. Selection is cleared on publication
  /// replacement and disabled while glyph playback is incomplete.
  final bool selectionEnabled;
  final MarklineSelectionController? selectionController;
  final ui.Color selectionColor;
  final void Function(MarklineSelection?)? onSelectionChanged;

  /// Host actions follow copy/select-all/cancel. First occurrence of each ID wins.
  /// The view captures the list on binding/update. Selection is cleared before
  /// dispatch; callbacks from an obsolete menu cannot affect a newer selection.
  final List<MarklineSelectionAction> selectionActions;
  final void Function(String identifier, String selectedText)?
  onSelectionAction;

  /// Reveal retained glyphs at weighted units per second using native geometry.
  /// Pause affects the reveal clock only. Set final=false while more source
  /// revisions may arrive. Completion waits for the newest prepared revision.
  final bool playbackEnabled, playbackPaused, playbackFinal;
  final double playbackRate;
  final void Function(MarklinePlaybackFrame, double displayHeight)?
  onPlaybackChanged;
  final void Function()? onPlaybackComplete;

  /// Connect to stream.setBuildDemand for just-in-time buffered publications.
  /// Changes are delivered after a frame, using visible playback and observed
  /// preparation cost. Background blocking dispatches on the lifecycle event,
  /// since a background app may receive no frames. Paused/hidden playback holds
  /// ordinary appends.
  final void Function(bool needed)? onBuildDemandChanged;

  /// Literal visible-text query. Highlight geometry is recomputed when the
  /// displayed publication changes, including decoded-image resource relayout.
  final String searchQuery;
  final bool searchCaseSensitive;
  final int activeSearchMatch;

  /// Requests visibility of the selected match's first visual fragment through
  /// ancestor scroll views. Respects their implicit-scrolling physics.
  final bool revealActiveSearchMatch;
  final ui.Color searchHighlight, activeSearchHighlight;
  final void Function(List<MarklineSearchMatch>)? onSearchResults;
  final void Function(MarklineLink)? onLink;

  /// Called synchronously; the view releases the native event after dispatch.
  /// Detached metadata stays readable. Return a disposition to intercept defaults.
  final MarklineEventDisposition Function(MarklineActivation)? onActivate;
  final void Function(MarklineActivation, MarklineActionDecision)?
  onDefaultAction;
  final ui.Color foreground;
  final MarklineImageProvider? imageProvider;
  final void Function(Object, StackTrace)? onError;

  @override
  widgets.State<MarklineView> createState() => _MarklineViewState();
}

final class _MarklineViewState extends widgets.State<MarklineView>
    with
        widgets.SingleTickerProviderStateMixin<MarklineView>,
        widgets.WidgetsBindingObserver {
  late final _ViewPlayback _playback;
  _PlaybackBuildBudget _buildBudget = _PlaybackBuildBudget();
  bool? _lastBuildDemand;
  bool _demandCallbackPending = false;
  late final _ViewSelection _selection;
  List<MarklineSelectionAction> _selectionActions = const [];
  _CanvasDocument? _pendingDrawing;
  widgets.ScrollPosition? _scrollPosition;
  final Map<String, double> _blockOffsets = {};
  bool _appActive = true, _tickerMode = true, _callbackPending = false;
  bool _completionNotified = false;
  MarklinePlaybackFrame? _notifiedFrame;
  double _notifiedHeight = -1;
  _CanvasDocument? _drawing;
  int _generation = 0;
  int _searchGeneration = 0;
  int _summaryGeneration = 0;
  List<MarklineSearchMatch> _searchMatches = const [];
  int _preparing = 0;
  bool _resourceRebuilding = false, _resourceScheduled = false;
  final Map<(String, int), MarklineSize> _pendingImageSizes = {};
  @override
  void initState() {
    super.initState();
    _selectionActions = List.unmodifiable(widget.selectionActions);
    _selection = _ViewSelection(this);
    _playback = _ViewPlayback(this, _playbackChanged, () {
      final blocks = _drawing?.data.blocks ?? const <_BlockData>[];
      if (_blockOffsets.isEmpty || blocks.isEmpty) return const [];
      return [
        for (var i = 0; i < blocks.length; i++)
          if (_blockOffsets.containsKey(blocks[i].id))
            MarklinePlaybackViewport(i, _blockOffsets[blocks[i].id]!),
      ];
    });
    widgets.WidgetsBinding.instance.addObserver(this);
    semantics.SemanticsBinding.instance.addSemanticsEnabledListener(
      _semanticsChanged,
    );
    widget.selectionController?._attach(_selection);
    _prepare();
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    _tickerMode = widgets.TickerMode.valuesOf(context).enabled;
    final next = widgets.Scrollable.maybeOf(context)?.position;
    if (!identical(next, _scrollPosition)) {
      _scrollPosition?.removeListener(_parentScrolled);
      _scrollPosition = next;
      next?.addListener(_parentScrolled);
    }
    _updatePlaybackClock();
  }

  @override
  void didChangeAppLifecycleState(widgets.AppLifecycleState state) {
    _appActive = state == widgets.AppLifecycleState.resumed;
    if (!_appActive) _selection.clear();
    _updatePlaybackClock();
  }

  void _parentScrolled() {
    _selection.scrolled();
    _updatePlaybackClock();
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) _updatePlaybackClock();
    });
  }

  @override
  void didChangeMetrics() {
    _parentScrolled();
  }

  bool _inViewport() {
    final box = context.findRenderObject();
    if (box is! rendering.RenderBox ||
        !box.attached ||
        !box.hasSize ||
        box.size.height == 0)
      return true;
    final view = widgets.View.of(context);
    final bounds = box.localToGlobal(ui.Offset.zero) & box.size;
    var viewport = ui.Offset.zero & (view.physicalSize / view.devicePixelRatio);
    for (
      rendering.RenderObject? parent = box.parent;
      parent != null;
      parent = parent.parent
    ) {
      if (parent is rendering.RenderAbstractViewport &&
          parent is rendering.RenderBox) {
        final viewportBox = parent as rendering.RenderBox;
        if (viewportBox.hasSize)
          viewport = viewport.intersect(
            viewportBox.localToGlobal(ui.Offset.zero) & viewportBox.size,
          );
      }
    }
    return bounds.overlaps(viewport);
  }

  void _updatePlaybackClock() {
    if (!mounted) return;
    _playback.configure(
      active:
          widget.playbackEnabled && _tickerMode && _appActive && _inViewport(),
      paused: widget.playbackPaused,
      rate: widget.playbackRate,
      includeText: semantics.SemanticsBinding.instance.semanticsEnabled,
    );
    _updateBuildDemand();
  }

  void _emitBuildDemand(bool needed) {
    if (_lastBuildDemand == needed || widget.onBuildDemandChanged == null)
      return;
    _lastBuildDemand = needed;
    try {
      widget.onBuildDemandChanged!(needed);
    } catch (error, stack) {
      _reportError(error, stack);
    }
  }

  void _updateBuildDemand() {
    // A background app may receive no more frames. Block immediately on the
    // lifecycle event instead of waiting for a post-frame notification.
    if (mounted && widget.playbackEnabled && !_appActive) {
      _emitBuildDemand(false);
      return;
    }
    if (!mounted ||
        widget.onBuildDemandChanged == null ||
        _demandCallbackPending)
      return;
    _demandCallbackPending = true;
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      _demandCallbackPending = false;
      if (!mounted || widget.onBuildDemandChanged == null) return;
      final document = _playback.document;
      final frame = _playback.frame;
      final active = _playback.active && !_playback.paused;
      final needed =
          !widget.playbackEnabled ||
          (active &&
              _pendingDrawing == null &&
              _preparing == 0 &&
              (document == null ||
                  frame == null ||
                  document.advancePlayback(
                        _playback.progress,
                        _playback.rate * _buildBudget.leadSeconds,
                        viewports: _playback.viewports(),
                      ) >=
                      frame.total));
      _emitBuildDemand(needed);
    });
  }

  void _semanticsChanged() {
    if (!mounted) return;
    _updatePlaybackClock();
    setState(() {});
  }

  void _playbackChanged() {
    if (!mounted) return;
    if (_playback.frame?.complete == true && _pendingDrawing != null) {
      final next = _pendingDrawing!;
      _pendingDrawing = null;
      _replaceDrawing(next, resumingPending: true);
    } else if (_playback.frame?.complete == true) {
      setState(() {});
    }
    _updatePlaybackClock();
    _queuePlaybackCallback();
  }

  void _queuePlaybackCallback() {
    if (!mounted || !widget.playbackEnabled || _callbackPending) return;
    _callbackPending = true;
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      _callbackPending = false;
      if (!mounted || !widget.playbackEnabled) return;
      final frame = _playback.frame;
      if (frame == null) return;
      final height = _playback.height;
      if (!identical(frame, _notifiedFrame) || height != _notifiedHeight) {
        _notifiedFrame = frame;
        _notifiedHeight = height;
        widget.onPlaybackChanged?.call(frame, height);
      }
      if (!_completionNotified &&
          widget.playbackFinal &&
          frame.complete &&
          _pendingDrawing == null &&
          _preparing == 0 &&
          identical(_drawing?.input, widget.document)) {
        _completionNotified = true;
        widget.onPlaybackComplete?.call();
      }
    });
  }

  @override
  void didUpdateWidget(MarklineView oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!identical(oldWidget.selectionController, widget.selectionController)) {
      oldWidget.selectionController?._detach(_selection);
      widget.selectionController?._attach(_selection);
    }
    if (oldWidget.onBuildDemandChanged != widget.onBuildDemandChanged)
      _lastBuildDemand = null;
    if (!foundation.listEquals(_selectionActions, widget.selectionActions) ||
        oldWidget.onSelectionAction != widget.onSelectionAction) {
      _selectionActions = List.unmodifiable(widget.selectionActions);
      _selection.refreshMenu();
    }
    if (oldWidget.summaryLineLimit != widget.summaryLineLimit ||
        (oldWidget.onSummaryChanged == null && widget.onSummaryChanged != null))
      _updateSummary();
    if (!identical(oldWidget.document, widget.document) ||
        !identical(oldWidget.selectionController, widget.selectionController) ||
        !widget.selectionEnabled ||
        (widget.playbackEnabled && !oldWidget.playbackEnabled)) {
      final hadSelection = _selection.value != null;
      _selection.clear(notify: false);
      if (hadSelection)
        widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
          if (mounted) widget.onSelectionChanged?.call(null);
        });
    }
    if (!identical(oldWidget.document, widget.document) ||
        oldWidget.foreground != widget.foreground ||
        oldWidget.playbackEnabled != widget.playbackEnabled) {
      _pendingDrawing?.dispose();
      _pendingDrawing = null;
      _prepare();
    }
    if (!widget.playbackEnabled) _playback.clear();
    if (!widget.playbackFinal || !widget.playbackEnabled)
      _completionNotified = false;
    _updatePlaybackClock();
    _queuePlaybackCallback();
    if (!identical(oldWidget.document, widget.document)) _searchGeneration++;
    if (oldWidget.searchQuery != widget.searchQuery ||
        oldWidget.searchCaseSensitive != widget.searchCaseSensitive) {
      _searchMatches = const [];
      _search();
    }
  }

  void _search() {
    final generation = ++_searchGeneration;
    final drawing = _drawing;
    final query = widget.searchQuery;
    final sensitive = widget.searchCaseSensitive;
    Future<void>.microtask(() async {
      if (!mounted ||
          generation != _searchGeneration ||
          drawing == null ||
          !identical(drawing.input, widget.document))
        return;
      try {
        final matches = query.isEmpty
            ? const <MarklineSearchMatch>[]
            : await drawing.source.findText(query, caseSensitive: sensitive);
        if (!mounted ||
            generation != _searchGeneration ||
            !identical(drawing, _drawing) ||
            !identical(drawing.input, widget.document))
          return;
        if (query.isNotEmpty)
          setState(() {
            _searchMatches = matches;
          });
        widget.onSearchResults?.call(matches);
      } catch (error, stack) {
        if (mounted && generation == _searchGeneration)
          _reportError(error, stack);
      }
    });
  }

  Future<void> _updateSummary() async {
    final generation = ++_summaryGeneration;
    final drawing = _drawing;
    if (drawing == null || widget.onSummaryChanged == null) return;
    try {
      final summary = await drawing.source.summarize(
        lineLimit: widget.summaryLineLimit,
      );
      if (mounted &&
          generation == _summaryGeneration &&
          identical(drawing, _drawing) &&
          identical(drawing.input, widget.document))
        widget.onSummaryChanged?.call(summary);
    } catch (error, stack) {
      if (mounted && generation == _summaryGeneration)
        _reportError(error, stack);
    }
  }

  void _replaceDrawing(
    _CanvasDocument next, {
    bool resourceRebuild = false,
    bool resumingPending = false,
  }) {
    final previous = _drawing;
    final append =
        previous != null && next.source.sourceExtends(previous.source);
    if (!append) _buildBudget = _PlaybackBuildBudget();
    // A queued publication was already measured when prepared. Its time spent
    // waiting for visible playback is not preparation latency.
    final preparation = resumingPending ? null : next.input._streamPreparation;
    if (preparation != null && !resourceRebuild)
      _buildBudget.observePreparation(
        preparation.elapsedMicroseconds / 1000000,
      );
    if (widget.playbackEnabled &&
        append &&
        !resourceRebuild &&
        _playback.frame?.complete == false) {
      _pendingDrawing?.dispose();
      _pendingDrawing = next;
      return;
    }
    if (!append) {
      _completionNotified = false;
      _blockOffsets.clear();
    }
    _selection.clear();
    if (widget.playbackEnabled)
      _playback.bind(next.source);
    else
      _playback.clear();
    setState(() {
      _drawing = next;
      _searchMatches = const [];
    });
    _search();
    _updateSummary();
    _scheduleResources();
    _updatePlaybackClock();
    _queuePlaybackCallback();
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      previous?.dispose();
      if (mounted) _updatePlaybackClock();
    });
  }

  void _reportError(Object error, StackTrace stack) {
    if (widget.onError != null) {
      widget.onError!(error, stack);
      return;
    }
    foundation.FlutterError.reportError(
      foundation.FlutterErrorDetails(
        exception: error,
        stack: stack,
        library: 'markline',
        context: foundation.ErrorDescription(
          'while preparing the document view',
        ),
      ),
    );
  }

  bool _acceptsPrepared(int generation, {_CanvasDocument? expected}) =>
      mounted && generation == _generation &&
      (expected == null || identical(_drawing, expected));

  // Takes ownership of the candidate on both acceptance and rejection.
  bool _acceptDrawing(_CanvasDocument next, int generation,
      {_CanvasDocument? expected, bool resourceRebuild = false}) {
    if (!_acceptsPrepared(generation, expected: expected)) {
      next.dispose();
      return false;
    }
    _replaceDrawing(next, resourceRebuild: resourceRebuild);
    return true;
  }

  Future<void> _prepare() async {
    final generation = ++_generation;
    _preparing++;
    final mount = Stopwatch()..start();
    _updateBuildDemand();
    try {
      final next = await _CanvasDocument.create(
        widget.document,
        widget.foreground.toARGB32(),
        previous: _drawing,
        playback: widget.playbackEnabled,
      );
      if (!_acceptDrawing(next, generation)) return;
      _buildBudget.observeMount(mount.elapsedMicroseconds / 1000000);
    } catch (error, stack) {
      if (mounted && generation == _generation) _reportError(error, stack);
    } finally {
      _preparing--;
      _updateBuildDemand();
      _scheduleResources();
      _queuePlaybackCallback();
    }
  }

  void _imageSizeChanged(MarklineImage image, MarklineSize size) {
    _pendingImageSizes[(image.url, image.sourceStart)] = size;
    _scheduleResources();
  }

  void _scheduleResources() {
    if (!mounted || _pendingImageSizes.isEmpty || _resourceScheduled) return;
    _resourceScheduled = true;
    Future<void>.microtask(() {
      _resourceScheduled = false;
      _rebuildResources();
    });
  }

  Future<void> _rebuildResources() async {
    final drawing = _drawing;
    if (!mounted ||
        drawing == null ||
        _preparing != 0 ||
        _resourceRebuilding ||
        _pendingImageSizes.isEmpty ||
        !identical(drawing.input, widget.document))
      return;
    _resourceRebuilding = true;
    final generation = _generation;
    final pending = Map<(String, int), MarklineSize>.of(_pendingImageSizes);
    _pendingImageSizes.clear();
    MarklineDocument? rebuilt;
    try {
      var changed = false;
      for (final entry in pending.entries) {
        final index = drawing.data.images.indexWhere(
          (image) =>
              image.url == entry.key.$1 && image.sourceStart == entry.key.$2,
        );
        if (index >= 0)
          changed =
              drawing.source.publishImageSize(index, entry.value) || changed;
      }
      if (!changed) return;
      rebuilt = await drawing.source.rebuildResources();
      if (!_acceptsPrepared(generation, expected: drawing)) return;
      final next = await _CanvasDocument.create(
        rebuilt,
        widget.foreground.toARGB32(),
        input: drawing.input,
        playback: widget.playbackEnabled,
      );
      _acceptDrawing(next, generation, expected: drawing, resourceRebuild: true);
    } catch (error, stack) {
      if (mounted && generation == _generation) _reportError(error, stack);
    } finally {
      rebuilt?.dispose();
      _resourceRebuilding = false;
      _scheduleResources();
    }
  }

  @override
  void deactivate() {
    widget.selectionController?._detach(_selection);
    _selection.clear(notify: false);
    super.deactivate();
  }

  @override
  void activate() {
    super.activate();
    widget.selectionController?._attach(_selection);
  }

  @override
  void dispose() {
    _generation++;
    _searchGeneration++;
    _pendingImageSizes.clear();
    widgets.WidgetsBinding.instance.removeObserver(this);
    semantics.SemanticsBinding.instance.removeSemanticsEnabledListener(
      _semanticsChanged,
    );
    _scrollPosition?.removeListener(_parentScrolled);
    widget.selectionController?._detach(_selection);
    _selection.dispose();
    _playback.dispose();
    _pendingDrawing?.dispose();
    _drawing?.dispose();
    super.dispose();
  }

  bool get _hasActivation =>
      widget.onActivate != null ||
      widget.onDefaultAction != null ||
      widget.onLink != null;

  void _dispatchReadingActivation(_CanvasDocument expected, int identifier) {
    if (!identical(expected, _drawing)) return;
    _dispatchActivation(
      ui.Offset.zero,
      MarklineEventOrigin.accessibility,
      readingNode: identifier,
    );
  }

  void _dispatchActivation(
    ui.Offset point,
    MarklineEventOrigin origin, {
    int? readingNode,
  }) {
    final drawing = _drawing;
    if (drawing == null ||
        !identical(drawing.input, widget.document) ||
        (widget.playbackEnabled && _playback.frame?.complete != true))
      return;
    if (_selection.value != null) {
      _selection.clear();
      return;
    }
    MarklineActivation? event;
    try {
      event = readingNode == null
          ? drawing.source.activationAt(point, origin: origin)
          : drawing.source.activationForReadingNode(readingNode);
      if (event == null) return;
      final disposition =
          widget.onActivate?.call(event) ?? MarklineEventDisposition.proceed;
      if (!mounted ||
          !identical(drawing, _drawing) ||
          !identical(drawing.input, widget.document))
        return;
      final decision = drawing.source.completeActivation(
        event,
        disposition: disposition,
      );
      if (decision.shouldExecute) {
        if (widget.onDefaultAction != null)
          widget.onDefaultAction!(event, decision);
        else if (event.kind == MarklineActivationKind.link)
          widget.onLink?.call(MarklineLink(event.url, event.label));
      }
    } catch (error, stack) {
      if (mounted) _reportError(error, stack);
    } finally {
      event?.dispose();
    }
  }

  void _selectionGeometryChanged() {
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted && _selection.value != null) setState(() {});
    });
  }

  void _selectionChanged() {
    if (!mounted) return;
    setState(() {});
    widget.onSelectionChanged?.call(_selection.value);
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final drawing = _drawing;
    if (drawing == null ||
        (widget.playbackEnabled && !drawing.playbackPrepared))
      return const widgets.SizedBox.shrink();
    final frame = widget.playbackEnabled ? _playback.frame : null;
    final revealing = frame != null && !frame.complete;
    final playback = revealing ? _playback : null;
    MarklineTextFragment? focus;
    if (widget.revealActiveSearchMatch &&
        widget.activeSearchMatch >= 0 &&
        widget.activeSearchMatch < _searchMatches.length &&
        _searchMatches[widget.activeSearchMatch].fragments.isNotEmpty) {
      focus = _searchMatches[widget.activeSearchMatch].fragments.first;
    }
    final revealToken = (_searchMatches, widget.activeSearchMatch);
    final highlights = <String, List<_SearchHighlight>>{};
    for (var i = 0; i < _searchMatches.length; i++) {
      final color = i == widget.activeSearchMatch
          ? widget.activeSearchHighlight
          : widget.searchHighlight;
      for (final fragment in _searchMatches[i].fragments) {
        highlights
            .putIfAbsent(fragment.blockIdentifier, () => [])
            .add(_SearchHighlight(fragment.rect, color));
      }
    }
    final selecting = widget.selectionEnabled && !revealing;
    final selection = _selection.value;
    if (selection != null) {
      for (final fragment in selection.fragments) {
        highlights
            .putIfAbsent(fragment.blockIdentifier, () => [])
            .add(_SearchHighlight(fragment.rect, widget.selectionColor));
      }
    }
    return widgets.Focus(
      includeSemantics: false,
      focusNode: _selection.focusNode,
      onKeyEvent: selecting ? _selection.keyEvent : null,
      onFocusChange: (focused) {
        if (!focused) _selection.clear();
      },
      child: widgets.TapRegion(
        groupId: widgets.SelectableRegion,
        onTapOutside: (_) => _selection.clear(),
        child: widgets.CompositedTransformTarget(
          link: _selection.toolbarLink,
          child: _documentSemantics(
            playback,
            child: widgets.GestureDetector(
              excludeFromSemantics: true,
              behavior: widgets.HitTestBehavior.opaque,
              onLongPressStart: selecting
                  ? (details) => _selection.begin(details.globalPosition)
                  : null,
              onLongPressMoveUpdate: selecting
                  ? (details) => _selection.move(details.globalPosition)
                  : null,
              onLongPressEnd: selecting ? (_) => _selection.endDrag() : null,
              onLongPressCancel: selecting ? _selection.endDrag : null,
              onTapUp: revealing || (!_hasActivation && selection == null)
                  ? null
                  : (details) {
                      if (_selection.value != null) {
                        _selection.clear();
                        return;
                      }
                      _dispatchActivation(
                        details.localPosition,
                        MarklineEventOrigin.touch,
                      );
                    },
              child: _playbackViewport(
                drawing.size,
                playback,
                widgets.Stack(
                  clipBehavior: ui.Clip.hardEdge,
                  children: [
                    ..._selection.targets(),
                    widgets.Positioned.fill(
                      child: _nativePaintLayer(
                        playback,
                        _NativePainter(
                          drawing.main,
                          onActivateReadingNode: _hasActivation
                              ? (id) => _dispatchReadingActivation(drawing, id)
                              : null,
                          semanticDirection: widgets.Directionality.of(context),
                          onActivate: _hasActivation
                              ? _dispatchActivation
                              : null,
                          onLink: _selection.value != null
                              ? (_) => _selection.clear()
                              : widget.onLink,
                          readingNodes: drawing.data.mainReadingNodes,
                        ),
                      ),
                    ),
                    for (final element in drawing.data.mainCustomElements)
                      _positionCustomElement(
                        context,
                        element,
                        ui.Offset.zero,
                        playback,
                      ),
                    for (final image in drawing.data.mainImages)
                      _positionImage(
                        image,
                        ui.Offset.zero,
                        widget.imageProvider,
                        _imageSizeChanged,
                        widget.onError,
                        drawing.data.readingNodes,
                        playback: playback,
                        onActivate: _hasActivation ? _dispatchActivation : null,
                      ),
                    if (highlights[''] case final rects?)
                      _highlightLayer(
                        rects,
                        ui.Offset.zero,
                        revealRect: focus?.blockIdentifier == ''
                            ? focus!.rect
                            : null,
                        revealToken: revealToken,
                      ),
                    for (var i = 0; i < drawing.blocks.length; i++)
                      widgets.Positioned(
                        key: widgets.ValueKey((
                          'hosted-block',
                          drawing.data.blocks[i].id,
                        )),
                        left: drawing.data.blocks[i].frame[0],
                        top: drawing.data.blocks[i].frame[1],
                        width: drawing.data.blocks[i].frame[2],
                        height: drawing.data.blocks[i].frame[3],
                        child: _HostedBlock(
                          key: widgets.ValueKey(drawing.data.blocks[i].id),
                          block: drawing.data.blocks[i],
                          source: drawing.source,
                          onActivateReadingNode: _hasActivation
                              ? (id) => _dispatchReadingActivation(drawing, id)
                              : null,
                          highlights:
                              highlights[drawing.data.blocks[i].id] ?? const [],
                          revealRect:
                              focus?.blockIdentifier ==
                                  drawing.data.blocks[i].id
                              ? focus!.rect
                              : null,
                          revealToken: revealToken,
                          onActivate: _hasActivation
                              ? _dispatchActivation
                              : null,
                          onLink: _selection.value != null
                              ? (_) => _selection.clear()
                              : widget.onLink,
                          customElements: drawing.data.blocks[i].customElements,
                          images: drawing.data.blocks[i].images,
                          imageProvider: widget.imageProvider,
                          onImageSize: _imageSizeChanged,
                          onError: widget.onError,
                          playback: playback,
                          bodyBackground: drawing.playbackPrepared
                              ? drawing.backgrounds[i].$1
                              : null,
                          pinnedBackground: drawing.playbackPrepared
                              ? drawing.backgrounds[i].$2
                              : null,
                          body: drawing.blocks[i].$1,
                          pinned: drawing.blocks[i].$2,
                          readingNodes: drawing.data.blocks[i].readingNodes,
                        ),
                      ),
                  ],
                ),
                (id, offset) {
                  _blockOffsets[id] = math.max(0, offset);
                  if (_selection.value != null) _selectionGeometryChanged();
                  _selection.scrolled();
                },
              ),
            ),
          ),
        ),
      ),
    );
  }
}

widgets.Widget _positionImage(
  MarklineImage image,
  ui.Offset origin,
  MarklineImageProvider? provider,
  void Function(MarklineImage, MarklineSize) onSize,
  void Function(Object, StackTrace)? onError,
  List<_ReadingNode> readingNodes, {
  _ViewPlayback? playback,
  void Function(ui.Offset, MarklineEventOrigin)? onActivate,
}) => widgets.Positioned(
  key: widgets.ValueKey(('image', image.sourceStart, image.url)),
  left: image.rect.left - origin.dx,
  top: image.rect.top - origin.dy,
  width: image.rect.width,
  height: image.rect.height,
  child: _revealMask(
    playback,
    image.rect.topLeft,
    widgets.Semantics(
      onTap:
          onActivate != null &&
              !readingNodes.any(
                (node) =>
                    node.role == 5 &&
                    node.block == image.blockIdentifier &&
                    node.rect.contains(image.rect.center),
              )
          ? () =>
                onActivate(image.rect.center, MarklineEventOrigin.accessibility)
          : null,
      child: _DocumentImage(
        image: image,
        provider: provider,
        onSize: onSize,
        onError: onError,
        semanticsProvidedByParent: readingNodes.any(
          (node) =>
              node.role == 5 &&
              node.block == image.blockIdentifier &&
              node.rect.contains(image.rect.center),
        ),
      ),
    ),
  ),
);

final class _HostedBlock extends widgets.StatelessWidget {
  const _HostedBlock({
    super.key,
    required this.block,
    required this.source,
    required this.highlights,
    required this.revealRect,
    required this.revealToken,
    required this.onLink,
    this.onActivate,
    this.onActivateReadingNode,
    required this.body,
    required this.pinned,
    this.bodyBackground,
    this.pinnedBackground,
    this.playback,
    required this.readingNodes,
    required this.images,
    required this.customElements,
    required this.imageProvider,
    required this.onImageSize,
    required this.onError,
  });
  final _BlockData block;
  final List<_SearchHighlight> highlights;
  final ui.Rect? revealRect;
  final Object revealToken;
  final MarklineDocument source;
  final void Function(MarklineLink)? onLink;
  final void Function(ui.Offset, MarklineEventOrigin)? onActivate;
  final void Function(int)? onActivateReadingNode;
  final List<MarklineImage> images;
  final List<MarklineCustomElementHost> customElements;
  final MarklineImageProvider? imageProvider;
  final void Function(MarklineImage, MarklineSize) onImageSize;
  final void Function(Object, StackTrace)? onError;
  final List<_ReadingNode> readingNodes;
  final _CanvasPaintData body;
  final _CanvasPaintData? pinned;
  final _CanvasPaintData? bodyBackground, pinnedBackground;
  final _ViewPlayback? playback;
  @override
  widgets.Widget build(widgets.BuildContext context) => widgets.Semantics(
    container: true,
    explicitChildNodes: true,
    label: block.kind == _BlockKind.code ? 'Code block' : 'Table',
    identifier:
        'markline-${block.kind == _BlockKind.code ? 'code' : 'table'}-block-${block.id}',
    child: widgets.Stack(
      children: [
        widgets.Positioned.fill(
          child: widgets.ClipRect(
            clipper: _BlockClip(block.pinnedWidth, block.headerHeight),
            child: widgets.SingleChildScrollView(
              scrollDirection: widgets.Axis.horizontal,
              child: widgets.GestureDetector(
                excludeFromSemantics: true,
                behavior: widgets.HitTestBehavior.opaque,
                onTapUp: onLink == null && onActivate == null
                    ? null
                    : (details) {
                        final point =
                            details.localPosition +
                            ui.Offset(block.frame[0], block.frame[1]);
                        if (onActivate != null)
                          onActivate!(point, MarklineEventOrigin.touch);
                        else {
                          final link = source.linkAt(point);
                          if (link != null) onLink?.call(link);
                        }
                      },
                child: widgets.SizedBox(
                  width: math.max(block.contentWidth, block.frame[2]),
                  height: block.frame[3],
                  child: widgets.Stack(
                    children: [
                      if (bodyBackground != null)
                        widgets.Positioned.fill(
                          child: _nativePaintLayer(
                            playback,
                            _NativePainter(bodyBackground!),
                          ),
                        ),
                      widgets.Positioned.fill(
                        child: _revealMask(
                          playback,
                          ui.Offset(block.frame[0], block.frame[1]),
                          _nativePaintLayer(
                            playback,
                            _NativePainter(
                              body,
                              semanticDirection: widgets.Directionality.of(
                                context,
                              ),
                              readingNodes: readingNodes,
                              onLink: onLink,
                              onActivate: onActivate,
                              onActivateReadingNode: onActivateReadingNode,
                              semanticOrigin: ui.Offset(
                                block.frame[0],
                                block.frame[1],
                              ),
                            ),
                          ),
                        ),
                      ),
                      for (final element in customElements)
                        _positionCustomElement(
                          context,
                          element,
                          ui.Offset(block.frame[0], block.frame[1]),
                          playback,
                        ),
                      for (final image in images)
                        _positionImage(
                          image,
                          ui.Offset(block.frame[0], block.frame[1]),
                          imageProvider,
                          onImageSize,
                          onError,
                          readingNodes,
                          playback: playback,
                          onActivate: onActivate,
                        ),
                      if (highlights.isNotEmpty)
                        _highlightLayer(
                          highlights,
                          ui.Offset(block.frame[0], block.frame[1]),
                          revealRect: revealRect,
                          revealToken: revealToken,
                          leadingInset: block.pinnedWidth,
                        ),
                    ],
                  ),
                ),
              ),
            ),
          ),
        ),
        if (block.pinnedWidth > 0)
          widgets.Positioned.fill(
            child: widgets.IgnorePointer(
              child: widgets.ClipRect(
                clipper: _BlockClip(
                  0,
                  block.headerHeight,
                  right: block.pinnedWidth,
                ),
                child: widgets.Stack(
                  children: [
                    if (pinnedBackground != null)
                      widgets.Positioned.fill(
                        child: _nativePaintLayer(
                          playback,
                          _NativePainter(pinnedBackground!),
                        ),
                      ),
                    widgets.Positioned.fill(
                      child: _revealMask(
                        playback,
                        ui.Offset(block.frame[0], block.frame[1]),
                        _nativePaintLayer(playback, _NativePainter(pinned!)),
                      ),
                    ),
                  ],
                ),
              ),
            ),
          ),
        if (block.headerHeight > 0)
          widgets.Positioned(
            left: 0,
            right: 0,
            top: 0,
            height: block.headerHeight,
            child: widgets.ColoredBox(
              color: const ui.Color(0xfff3f4f6),
              child: widgets.Padding(
                padding: const widgets.EdgeInsets.symmetric(horizontal: 8),
                child: widgets.Row(
                  children: [
                    if (block.showLanguage)
                      widgets.Text(
                        block.language,
                        style: const widgets.TextStyle(
                          fontSize: 12,
                          color: ui.Color(0xff374151),
                        ),
                      ),
                    const widgets.Spacer(),
                    if (block.showCopy)
                      widgets.Semantics(
                        button: true,
                        label: 'Copy code',
                        child: widgets.GestureDetector(
                          behavior: widgets.HitTestBehavior.opaque,
                          onTap: () {
                            Clipboard.setData(ClipboardData(text: block.code));
                          },
                          child: const widgets.Padding(
                            padding: widgets.EdgeInsets.all(6),
                            child: widgets.Text(
                              'Copy',
                              style: widgets.TextStyle(
                                fontSize: 12,
                                color: ui.Color(0xff374151),
                              ),
                            ),
                          ),
                        ),
                      ),
                  ],
                ),
              ),
            ),
          ),
      ],
    ),
  );
}

final class _BlockClip extends widgets.CustomClipper<ui.Rect> {
  const _BlockClip(this.left, this.top, {this.right});
  final double left, top;
  final double? right;
  @override
  ui.Rect getClip(ui.Size size) => ui.Rect.fromLTRB(
    left,
    top,
    math.max(left, math.min(right ?? size.width, size.width)),
    math.max(top, size.height),
  );
  @override
  bool shouldReclip(_BlockClip oldClipper) =>
      left != oldClipper.left ||
      top != oldClipper.top ||
      right != oldClipper.right;
}

// Keep the reveal clip outside the retained layer. A tick can then move the
// clip without replaying the publication's glyphs. Hosted content, backgrounds
// and pinned columns have independent clips and scroll transforms.
widgets.Widget _nativePaintLayer(
  _ViewPlayback? playback,
  _NativePainter painter,
) {
  final paint = widgets.CustomPaint(painter: painter);
  if (playback == null || painter.drawing.tagCount == 0) return paint;
  return widgets.RepaintBoundary(child: paint);
}

final class _NativePainter extends widgets.CustomPainter {
  _NativePainter(
    this.drawing, {
    this.readingNodes = const [],
    this.semanticOrigin = ui.Offset.zero,
    this.semanticDirection = ui.TextDirection.ltr,
    this.onLink,
    this.onActivate,
    this.onActivateReadingNode,
  });
  final void Function(ui.Offset, MarklineEventOrigin)? onActivate;
  final void Function(int)? onActivateReadingNode;
  final _CanvasPaintData drawing;
  final List<_ReadingNode> readingNodes;
  final ui.Offset semanticOrigin;
  final ui.TextDirection semanticDirection;
  final void Function(MarklineLink)? onLink;

  @override
  widgets.SemanticsBuilderCallback get semanticsBuilder =>
      (ui.Size size) => [
        for (final node in readingNodes)
          if (node.rect.shift(-semanticOrigin).overlaps(ui.Offset.zero & size))
            widgets.CustomPainterSemantics(
              key: widgets.ValueKey(node.id),
              rect: node.rect
                  .shift(-semanticOrigin)
                  .intersect(ui.Offset.zero & size),
              properties: semantics.SemanticsProperties(
                label: node.label,
                textDirection: semanticDirection,
                header: node.headingLevel > 0,
                image: node.role == 6,
                link: node.role == 5,
                onTap:
                    (node.role == 5 || node.role == 6 || node.role == 7) &&
                        onActivateReadingNode != null
                    ? () => onActivateReadingNode!(node.id)
                    : (node.role == 5 || node.role == 6 || node.role == 7) &&
                          onActivate != null
                    ? () => onActivate!(
                        node.rect.center,
                        MarklineEventOrigin.accessibility,
                      )
                    : node.role == 5 && node.url.isNotEmpty && onLink != null
                    ? () => onLink!(MarklineLink(node.url, node.label))
                    : null,
                checked: node.role == 7 ? node.checked : null,
              ),
            ),
      ];

  @override
  bool shouldRebuildSemantics(_NativePainter oldDelegate) =>
      !identical(readingNodes, oldDelegate.readingNodes) ||
      semanticOrigin != oldDelegate.semanticOrigin ||
      semanticDirection != oldDelegate.semanticDirection ||
      onLink != oldDelegate.onLink ||
      onActivate != oldDelegate.onActivate ||
      onActivateReadingNode != oldDelegate.onActivateReadingNode;
  @override
  bool? hitTest(ui.Offset position) => false;

  @override
  void paint(ui.Canvas canvas, ui.Size size) {
    if (drawing.pages.isNotEmpty) {
      // Only trust the current canvas clip. An outer scroll/reveal mask can
      // move without repainting the retained layer.
      final clip = canvas.getLocalClipBounds();
      for (final page in drawing.pages) {
        final band = page._band;
        if (band != null &&
            band.bottom > band.top &&
            (band.bottom < clip.top || band.top > clip.bottom)) {
          // Evict on the next publication, outside paint. Leave a buffer for
          // small reverse scrolls, and ignore empty or unbounded clips.
          if (!clip.isEmpty &&
              clip.isFinite &&
              band.bottom + math.max(160.0, clip.height / 3) < clip.top) {
            page._painted = false;
          }
          continue;
        }

        final recorded = page.picture;
        if (recorded != null) {
          page._painted = true;
          canvas.drawPicture(recorded);
        } else {
          _NativePainter(page).paint(canvas, size);
        }
      }
      return;
    }
    final data = drawing.data;
    final g = data.geometry, tags = data.tags;
    if (tags.isEmpty) return;
    final paint = ui.Paint()..isAntiAlias = true;
    final clip = canvas.getLocalClipBounds();
    for (var i = 0; i < tags.length ~/ 3; i++) {
      final n = i * 12, t = i * 3;
      final bounds = ui.Rect.fromLTWH(g[n], g[n + 1], g[n + 2], g[n + 3]);
      if (!bounds.overlaps(clip)) continue;
      drawing._painted = true;
      paint
        ..color = ui.Color(tags[t + 1])
        ..style = ui.PaintingStyle.fill;
      switch (tags[t]) {
        case 0:
          canvas.drawRRect(
            ui.RRect.fromRectAndRadius(
              bounds,
              ui.Radius.elliptical(g[n + 9], g[n + 10]),
            ),
            paint,
          );
          break;
        case 1:
          final path = drawing.paths[tags[t + 2]]!.resolve();
          canvas.save();
          canvas.transform(
            Float64List.fromList([
              g[n + 6],
              0,
              0,
              0,
              g[n + 8],
              g[n + 7],
              0,
              0,
              0,
              0,
              1,
              0,
              g[n + 4],
              g[n + 5],
              0,
              1,
            ]),
          );
          canvas.drawPath(path, paint);
          if (g[n + 11] > 0) {
            paint
              ..style = ui.PaintingStyle.stroke
              ..strokeWidth = g[n + 11] / g[n + 6].abs();
            canvas.drawPath(path, paint);
          }
          canvas.restore();
          break;
        case 2:
          final image = drawing.images[tags[t + 2]]!;
          canvas.drawImageRect(
            image,
            ui.Rect.fromLTWH(
              0,
              0,
              image.width.toDouble(),
              image.height.toDouble(),
            ),
            bounds,
            ui.Paint()..filterQuality = ui.FilterQuality.medium,
          );
          break;
        default:
          throw StateError('Unknown native paint kind');
      }
    }
  }

  @override
  bool shouldRepaint(_NativePainter oldDelegate) =>
      !identical(drawing, oldDelegate.drawing);
}
