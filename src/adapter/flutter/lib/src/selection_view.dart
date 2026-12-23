//
//  selection_view.dart
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

// Native selection is the only text/geometry model. Flutter supplies platform
// handle overlays, toolbar placement, leader tracking and parent edge scrolling.
final class _ViewSelection {
  _ViewSelection(this.state);
  final _MarklineViewState state;
  final focusNode = widgets.FocusNode();
  final toolbarLink = rendering.LayerLink();
  final _startLink = rendering.LayerLink(), _endLink = rendering.LayerLink();
  final _startVisible = foundation.ValueNotifier<bool>(false);
  final _endVisible = foundation.ValueNotifier<bool>(false);
  widgets.SelectionOverlay? _overlay;
  widgets.EdgeDraggingAutoScroller? _autoScroll;
  widgets.ScrollableState? _scrollable;
  MarklineSelection? value;
  ui.Offset? _anchor, _pointer;
  ui.Offset _pointerAdjustment = ui.Offset.zero;
  bool? _draggingStart;
  bool _dragging = false, _toolbarWanted = false, _overlayPending = false;
  bool _busy = false;
  int _generation = 0;
  (ui.Offset, ui.Offset, MarklineSelectionMode, bool, Completer<bool>?)?
  _pending;
  Completer<bool>? _activeCompletion;
  void _complete(Completer<bool>? completion, bool accepted) {
    if (completion != null && !completion.isCompleted)
      completion.complete(accepted);
  }

  Future<bool> selectAllText() {
    final drawing = state._drawing;
    if (!state.mounted ||
        !state.widget.selectionEnabled ||
        drawing == null ||
        state._preparing != 0 ||
        !identical(drawing.input, state.widget.document) ||
        (state.widget.playbackEnabled &&
            state._playback.frame?.complete != true))
      return Future<bool>.value(false);
    clear();
    focusNode.requestFocus();
    _toolbarWanted = true;
    final completion = Completer<bool>();
    _request(
      ui.Offset.zero,
      ui.Offset.zero,
      MarklineSelectionMode.all,
      false,
      completion: completion,
    );
    return completion.future;
  }

  rendering.RenderBox? get _box {
    final box = state.context.findRenderObject();
    return box is rendering.RenderBox && box.attached && box.hasSize
        ? box
        : null;
  }

  ui.Offset? _contentPoint(ui.Offset global, {bool clampHostedBody = false}) {
    final box = _box;
    if (box == null) return null;
    final local = box.globalToLocal(global);
    for (final block in state._drawing?.data.blocks ?? const <_BlockData>[]) {
      final bounds = ui.Rect.fromLTWH(
        block.frame[0],
        block.frame[1],
        block.frame[2],
        block.frame[3],
      );
      if (local.dy < bounds.top || local.dy >= bounds.bottom) continue;
      if (!clampHostedBody && !bounds.contains(local)) continue;
      final bodyLeft = bounds.left + block.pinnedWidth;
      if (local.dy < bounds.top + block.headerHeight ||
          bodyLeft >= bounds.right ||
          (!clampHostedBody && local.dx < bodyLeft))
        return null;
      final x = clampHostedBody
          ? local.dx.clamp(bodyLeft, bounds.right).toDouble()
          : local.dx;
      return ui.Offset(x + (state._blockOffsets[block.id] ?? 0), local.dy);
    }
    return local;
  }

  // Preserve unclipped caret geometry. Visibility separately rejects fixed
  // gutters, horizontal overflow and ancestor viewport clipping.
  ui.Rect _visibleCaret(MarklineSelectionPosition p) => p.rect.shift(
    ui.Offset(-(state._blockOffsets[p.blockIdentifier] ?? 0), 0),
  );

  ui.Rect? _caretBounds(MarklineSelectionPosition p) {
    final rect = _visibleCaret(p);
    final box = _box;
    if (box == null) return null;
    if (p.blockIdentifier.isNotEmpty) {
      for (final block in state._drawing?.data.blocks ?? const <_BlockData>[]) {
        if (block.id != p.blockIdentifier) continue;
        final body = ui.Rect.fromLTRB(
          block.frame[0] + block.pinnedWidth,
          block.frame[1] + block.headerHeight,
          block.frame[0] + block.frame[2],
          block.frame[1] + block.frame[3],
        );
        if (rect.center.dx < body.left ||
            rect.center.dx > body.right ||
            !rect.overlaps(body.inflate(0.5)))
          return null;
      }
    }
    var bounds = box.localToGlobal(ui.Offset.zero) & box.size;
    final view = widgets.View.of(state.context);
    bounds = bounds.intersect(
      ui.Offset.zero & (view.physicalSize / view.devicePixelRatio),
    );
    for (
      rendering.RenderObject? parent = box.parent;
      parent != null;
      parent = parent.parent
    ) {
      if (parent is rendering.RenderAbstractViewport &&
          parent is rendering.RenderBox) {
        final viewport = parent as rendering.RenderBox;
        if (viewport.hasSize)
          bounds = bounds.intersect(
            viewport.localToGlobal(ui.Offset.zero) & viewport.size,
          );
      }
    }
    final global = rect.shift(box.localToGlobal(ui.Offset.zero));
    return bounds.inflate(0.5).contains(global.bottomCenter) ? global : null;
  }

  (MarklineSelectionPosition, MarklineSelectionPosition, bool) get _positions {
    final s = value!;
    final swapped = _draggingStart == true
        ? !s.backward
        : _draggingStart == false && s.backward;
    return swapped ? (s.end, s.start, true) : (s.start, s.end, false);
  }

  List<widgets.Widget> targets() {
    if (value == null) return const [];
    final (start, end, _) = _positions;
    return [
      for (final pair in [(start, _startLink), (end, _endLink)])
        widgets.Positioned(
          left: _visibleCaret(pair.$1).left,
          top: _visibleCaret(pair.$1).bottom,
          width: 0,
          height: 0,
          child: widgets.CompositedTransformTarget(
            link: pair.$2,
            child: const widgets.SizedBox.shrink(),
          ),
        ),
    ];
  }

  void begin(ui.Offset global) {
    clear();
    final point = _contentPoint(global);
    if (point == null) return;
    focusNode.requestFocus();
    _anchor = point;
    _pointer = global;
    _dragging = true;
    _request(point, point, MarklineSelectionMode.word, false);
  }

  void move(ui.Offset global) {
    if (!_dragging || _anchor == null) return;
    _pointer = global;
    final point = _contentPoint(
      global + _pointerAdjustment,
      clampHostedBody: true,
    );
    if (point != null)
      _request(
        _anchor!,
        point,
        _draggingStart == null
            ? MarklineSelectionMode.word
            : MarklineSelectionMode.grapheme,
        true,
      );
    final scrollable = widgets.Scrollable.maybeOf(state.context);
    if (scrollable == null) return;
    if (!identical(scrollable, _scrollable)) {
      _autoScroll?.stopAutoScroll();
      _scrollable = scrollable;
      _autoScroll = widgets.EdgeDraggingAutoScroller(
        scrollable,
        velocityScalar: 20,
      );
    }
    _autoScroll!.startAutoScrollIfNecessary(
      ui.Rect.fromCenter(center: global, width: 20, height: 40),
    );
  }

  void _handleStart(bool start, widgets.DragStartDetails details) {
    final s = value;
    final box = _box;
    if (s == null || box == null) return;
    _overlay?.hideToolbar();
    _toolbarWanted = false;
    _dragging = true;
    _draggingStart = start;
    _anchor = start ? s.end.rect.center : s.start.rect.center;
    final moving = start ? s.start : s.end;
    _pointerAdjustment =
        box.localToGlobal(_visibleCaret(moving).center) -
        details.globalPosition;
    _pointer = details.globalPosition;
    move(details.globalPosition);
  }

  void endDrag() {
    if (!_dragging) return;
    _dragging = false;
    _draggingStart = null;
    _pointer = null;
    _pointerAdjustment = ui.Offset.zero;
    _autoScroll?.stopAutoScroll();
    _toolbarWanted = true;
    state._selectionChanged();
    _queueOverlay();
  }

  void refreshMenu() {
    _overlay?.hideToolbar();
    _queueOverlay();
  }

  void scrolled() {
    if (!state.mounted || value == null) return;
    _overlay?.hideToolbar();
    if (_dragging && _pointer != null) move(_pointer!);
    _queueOverlay();
  }

  void _request(
    ui.Offset anchor,
    ui.Offset focus,
    MarklineSelectionMode mode,
    bool clamp, {
    Completer<bool>? completion,
  }) {
    _complete(_pending?.$5, false);
    _complete(_activeCompletion, false);
    _pending = (anchor, focus, mode, clamp, completion);
    if (!_busy) _drain();
  }

  Future<void> _drain() async {
    if (_busy) return;
    _busy = true;
    try {
      while (_pending != null && state.mounted) {
        final request = _pending!;
        _pending = null;
        final drawing = state._drawing;
        if (drawing == null) {
          _complete(request.$5, false);
          break;
        }
        _activeCompletion = request.$5;
        final generation = _generation;
        try {
          final result = await drawing.source.resolveSelection(
            request.$1,
            request.$2,
            mode: request.$3,
            clampToContent: request.$4,
          );
          if (!state.mounted ||
              generation != _generation ||
              !identical(drawing, state._drawing) ||
              _pending != null) {
            _complete(request.$5, false);
            continue;
          }
          value = result.valid ? result : null;
          state._selectionChanged();
          _queueOverlay();
          _complete(request.$5, value != null && value!.text.isNotEmpty);
        } catch (error, stack) {
          _complete(request.$5, false);
          if (state.mounted && generation == _generation)
            state._reportError(error, stack);
        } finally {
          if (identical(_activeCompletion, request.$5))
            _activeCompletion = null;
        }
      }
    } finally {
      _busy = false;
    }
  }

  void _queueOverlay() {
    if (!state.mounted || _overlayPending) return;
    _overlayPending = true;
    widgets.WidgetsBinding.instance.addPostFrameCallback((_) {
      _overlayPending = false;
      if (!state.mounted || value == null) {
        _overlay?.hide();
        return;
      }
      _updateOverlay();
    });
  }

  widgets.TextSelectionHandleType _type(
    MarklineSelectionPosition p,
    bool start,
  ) => (start != p.rightToLeft)
      ? widgets.TextSelectionHandleType.left
      : widgets.TextSelectionHandleType.right;

  void _updateOverlay() {
    if (widgets.Overlay.maybeOf(state.context) == null || value == null) return;
    final (start, end, swapped) = _positions;
    _startVisible.value = _caretBounds(start) != null;
    _endVisible.value = _caretBounds(end) != null;
    _overlay ??= widgets.SelectionOverlay(
      context: state.context,
      startHandleType: _type(start, !swapped),
      lineHeightAtStart: start.rect.height,
      endHandleType: _type(end, swapped),
      lineHeightAtEnd: end.rect.height,
      startHandlesVisible: _startVisible,
      endHandlesVisible: _endVisible,
      onStartHandleDragStart: (details) => _handleStart(true, details),
      onStartHandleDragUpdate: (details) => move(details.globalPosition),
      onStartHandleDragEnd: (_) => endDrag(),
      onEndHandleDragStart: (details) => _handleStart(false, details),
      onEndHandleDragUpdate: (details) => move(details.globalPosition),
      onEndHandleDragEnd: (_) => endDrag(),
      selectionEndpoints: const [],
      selectionControls: _MarklineSelectionControls(
        state.widget.selectionColor.withAlpha(255),
      ),
      dragStartBehavior: gestures.DragStartBehavior.down,
      selectionDelegate: null,
      clipboardStatus: null,
      startHandleLayerLink: _startLink,
      endHandleLayerLink: _endLink,
      toolbarLayerLink: toolbarLink,
      onSelectionHandleTapped: () {
        _toolbarWanted = true;
        _queueOverlay();
      },
    );
    _overlay!
      ..startHandleType = _type(start, !swapped)
      ..endHandleType = _type(end, swapped)
      ..lineHeightAtStart = start.rect.height
      ..lineHeightAtEnd = end.rect.height
      ..showHandles();
    if (_toolbarWanted &&
        !_dragging &&
        _pending == null &&
        (_startVisible.value || _endVisible.value)) {
      _overlay!.hideToolbar();
      _overlay!.showToolbar(
        context: state.context,
        contextMenuBuilder: _toolbar,
      );
    }
  }

  widgets.Widget _toolbar(widgets.BuildContext context) {
    final s = value;
    final box = _box;
    if (s == null || box == null) return const widgets.SizedBox.shrink();
    final generation = _generation;
    final identifiers = <String>{};
    final actions = state._selectionActions
        .where((action) => identifiers.add(action.identifier))
        .toList();
    final first = _caretBounds(s.start), last = _caretBounds(s.end);
    final bounds = first == null
        ? last
        : last == null
        ? first
        : first.expandToInclude(last);
    if (bounds == null) return const widgets.SizedBox.shrink();
    return widgets.TapRegion(
      groupId: widgets.SelectableRegion,
      child: widgets.CustomSingleChildLayout(
        delegate: widgets.TextSelectionToolbarLayoutDelegate(
          anchorAbove: bounds.topCenter - const ui.Offset(0, 8),
          anchorBelow: bounds.bottomCenter + const ui.Offset(0, 8),
        ),
        child: widgets.DecoratedBox(
          decoration: widgets.BoxDecoration(
            color: const ui.Color(0xff202124),
            borderRadius: widgets.BorderRadius.circular(8),
          ),
          child: widgets.Wrap(
            children: [
              _menuButton('Copy', 'markline-selection-copy', () {
                if (_menuCurrent(s, generation)) _copy();
              }),
              _menuButton('Select all', 'markline-selection-all', () {
                if (!_menuCurrent(s, generation)) return;
                _overlay?.hideToolbar();
                _toolbarWanted = true;
                _request(
                  ui.Offset.zero,
                  ui.Offset.zero,
                  MarklineSelectionMode.all,
                  false,
                );
              }),
              _menuButton('Cancel', 'markline-selection-cancel', () {
                if (_menuCurrent(s, generation)) clear();
              }),
              for (final action in actions)
                _menuButton(
                  action.title,
                  'markline-selection-action-${action.identifier}',
                  () {
                    if (!_menuCurrent(s, generation) ||
                        !state._selectionActions.any(
                          (current) => current.identifier == action.identifier,
                        ))
                      return;
                    final callback = state.widget.onSelectionAction;
                    final text = s.text;
                    clear();
                    try {
                      callback?.call(action.identifier, text);
                    } catch (error, stack) {
                      state._reportError(error, stack);
                    }
                  },
                ),
            ],
          ),
        ),
      ),
    );
  }

  bool _menuCurrent(MarklineSelection expected, int generation) =>
      state.mounted &&
      state.widget.selectionEnabled &&
      !_dragging &&
      !_busy &&
      _pending == null &&
      generation == _generation &&
      identical(value, expected);

  widgets.Widget _menuButton(
    String label,
    String identifier,
    void Function() action,
  ) => widgets.Semantics(
    button: true,
    label: label,
    identifier: identifier,
    excludeSemantics: true,
    onTap: action,
    child: widgets.GestureDetector(
      excludeFromSemantics: true,
      behavior: widgets.HitTestBehavior.opaque,
      onTap: action,
      child: widgets.Padding(
        padding: const widgets.EdgeInsets.symmetric(
          horizontal: 16,
          vertical: 12,
        ),
        child: widgets.Text(
          label,
          style: const widgets.TextStyle(
            color: ui.Color(0xffffffff),
            fontSize: 14,
          ),
        ),
      ),
    ),
  );

  widgets.KeyEventResult keyEvent(widgets.FocusNode node, KeyEvent event) {
    if (event is! KeyDownEvent) return widgets.KeyEventResult.ignored;
    final keyboard = HardwareKeyboard.instance;
    final command = keyboard.isControlPressed || keyboard.isMetaPressed;
    if (event.logicalKey == LogicalKeyboardKey.escape && value != null) {
      clear();
      return widgets.KeyEventResult.handled;
    }
    if (!command || keyboard.isAltPressed || keyboard.isShiftPressed)
      return widgets.KeyEventResult.ignored;
    if (event.logicalKey == LogicalKeyboardKey.keyA) {
      _overlay?.hideToolbar();
      _toolbarWanted = false;
      _request(
        ui.Offset.zero,
        ui.Offset.zero,
        MarklineSelectionMode.all,
        false,
      );
      return widgets.KeyEventResult.handled;
    }
    if (event.logicalKey == LogicalKeyboardKey.keyC && value != null) {
      _copy();
      return widgets.KeyEventResult.handled;
    }
    return widgets.KeyEventResult.ignored;
  }

  Future<void> _copy() async {
    final text = value?.text;
    if (text == null) return;
    clear();
    try {
      await Clipboard.setData(ClipboardData(text: text));
    } catch (error, stack) {
      if (state.mounted) state._reportError(error, stack);
    }
  }

  void clear({bool notify = true}) {
    _generation++;
    _complete(_pending?.$5, false);
    _complete(_activeCompletion, false);
    _activeCompletion = null;
    _pending = null;
    _anchor = null;
    _pointer = null;
    _dragging = false;
    _draggingStart = null;
    _toolbarWanted = false;
    _pointerAdjustment = ui.Offset.zero;
    _autoScroll?.stopAutoScroll();
    _overlay?.dispose();
    _overlay = null;
    final changed = value != null;
    value = null;
    if (notify && changed && state.mounted) state._selectionChanged();
  }

  void dispose() {
    clear(notify: false);
    _startVisible.dispose();
    _endVisible.dispose();
    focusNode.dispose();
  }
}

// The default controls need only Widgets; hosts need no Material/Cupertino app
// or extra design-system dependencies. Geometry/hit targets use SelectionOverlay.
final class _MarklineSelectionControls
    extends widgets.EmptyTextSelectionControls
    with widgets.TextSelectionHandleControls {
  _MarklineSelectionControls(this.color);
  final ui.Color color;
  @override
  ui.Size getHandleSize(double textLineHeight) =>
      ui.Size(20, textLineHeight + 12);
  @override
  ui.Offset getHandleAnchor(
    widgets.TextSelectionHandleType type,
    double textLineHeight,
  ) => ui.Offset(
    10,
    type == widgets.TextSelectionHandleType.left
        ? textLineHeight + 12
        : textLineHeight,
  );
  @override
  widgets.Widget buildHandle(
    widgets.BuildContext context,
    widgets.TextSelectionHandleType type,
    double textLineHeight, [
    void Function()? onTap,
  ]) => widgets.GestureDetector(
    key: widgets.ValueKey(('markline-selection-handle', type)),
    onTap: onTap,
    child: widgets.CustomPaint(
      size: getHandleSize(textLineHeight),
      painter: _SelectionHandlePainter(
        color,
        type == widgets.TextSelectionHandleType.left,
        textLineHeight,
      ),
    ),
  );
}

final class _SelectionHandlePainter extends widgets.CustomPainter {
  const _SelectionHandlePainter(this.color, this.start, this.lineHeight);
  final ui.Color color;
  final bool start;
  final double lineHeight;
  @override
  void paint(ui.Canvas canvas, ui.Size size) {
    final paint = ui.Paint()..color = color;
    final top = start ? 12.0 : 0.0;
    canvas.drawRect(ui.Rect.fromLTWH(9, top, 2, lineHeight), paint);
    canvas.drawCircle(ui.Offset(10, start ? 6 : lineHeight + 6), 6, paint);
  }

  @override
  bool shouldRepaint(_SelectionHandlePainter old) =>
      color != old.color || start != old.start || lineHeight != old.lineHeight;
}
