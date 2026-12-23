//
//  summary_view.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// A static collapsed preview with a full interactive document when expanded.
/// Use a document laid out at the host width. Summary geometry follows
/// published layouts, including image-size updates.
final class MarklineSummaryView extends widgets.StatefulWidget {
  const MarklineSummaryView({
    super.key,
    required this.document,
    this.lineLimit = 3,
    this.initiallyExpanded = false,
    this.expandLabel = 'Show more',
    this.collapseLabel = 'Show less',
    this.onExpandedChanged,
    this.onError,
    this.imageProvider,
    this.containerBuilder,
    this.customViewBuilder,
    this.onLink,
    this.selectionActions = const [],
    this.selectionController,
    this.onSelectionAction,
  }) : assert(lineLimit >= 0);
  final MarklineDocument document;
  final int lineLimit;
  final bool initiallyExpanded;
  final String expandLabel, collapseLabel;
  final void Function(bool)? onExpandedChanged;
  final void Function(Object, StackTrace)? onError;
  final MarklineImageProvider? imageProvider;
  final MarklineContainerBuilder? containerBuilder;
  final MarklineCustomViewBuilder? customViewBuilder;
  final void Function(MarklineLink)? onLink;
  final List<MarklineSelectionAction> selectionActions;
  final MarklineSelectionController? selectionController;
  final void Function(String identifier, String selectedText)?
  onSelectionAction;
  @override
  widgets.State<MarklineSummaryView> createState() => _SummaryViewState();
}

final class _SummaryViewState extends widgets.State<MarklineSummaryView> {
  MarklineSummary? _summary;
  late bool _expanded;
  int _generation = 0;
  @override
  void initState() {
    super.initState();
    _expanded = widget.initiallyExpanded;
    _load();
  }

  @override
  void didUpdateWidget(MarklineSummaryView old) {
    super.didUpdateWidget(old);
    if (!identical(old.document, widget.document) ||
        old.lineLimit != widget.lineLimit) {
      _summary = null;
      _load();
    }
  }

  Future<void> _load() async {
    final generation = ++_generation;
    try {
      final summary = await widget.document.summarize(
        lineLimit: widget.lineLimit,
      );
      if (mounted && generation == _generation)
        setState(() => _summary = summary);
    } catch (error, stack) {
      if (mounted && generation == _generation)
        widget.onError?.call(error, stack);
    }
  }

  void _toggle() {
    setState(() => _expanded = !_expanded);
    widget.onExpandedChanged?.call(_expanded);
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final summary = _summary;
    if (summary == null) return const widgets.SizedBox.shrink();
    final collapsed = summary.truncated && !_expanded;
    final view = MarklineView(
      key: widgets.ValueKey(collapsed),
      document: widget.document,
      imageProvider: widget.imageProvider,
      containerBuilder: widget.containerBuilder,
      customViewBuilder: widget.customViewBuilder,
      summaryLineLimit: widget.lineLimit,
      onSummaryChanged: (value) {
        if (!mounted) return;
        _generation++;
        setState(() => _summary = value);
      },
      onError: widget.onError,
      onLink: collapsed ? null : widget.onLink,
      selectionEnabled: !collapsed,
      selectionController: collapsed ? null : widget.selectionController,
      selectionActions: widget.selectionActions,
      onSelectionAction: collapsed ? null : widget.onSelectionAction,
    );
    return widgets.Column(
      mainAxisSize: widgets.MainAxisSize.min,
      crossAxisAlignment: widgets.CrossAxisAlignment.start,
      children: [
        if (collapsed)
          widgets.Semantics(
            label: summary.text,
            identifier: 'markline-summary-preview',
            child: widgets.ExcludeSemantics(
              child: widgets.IgnorePointer(
                child: widgets.SizedBox(
                  width: widget.document.size.width,
                  height: summary.contentHeight,
                  child: widgets.ClipRect(
                    child: widgets.OverflowBox(
                      alignment: widgets.Alignment.topLeft,
                      minHeight: 0,
                      maxHeight: double.infinity,
                      child: view,
                    ),
                  ),
                ),
              ),
            ),
          )
        else
          view,
        if (summary.truncated)
          widgets.Semantics(
            button: true,
            onTap: _toggle,
            label: _expanded ? widget.collapseLabel : widget.expandLabel,
            identifier: 'markline-summary-toggle',
            excludeSemantics: true,
            child: widgets.GestureDetector(
              onTap: _toggle,
              behavior: widgets.HitTestBehavior.opaque,
              child: widgets.SizedBox(
                width: widget.document.size.width,
                height: 44,
                child: widgets.Center(
                  child: widgets.Text(
                    _expanded ? widget.collapseLabel : widget.expandLabel,
                  ),
                ),
              ),
            ),
          ),
      ],
    );
  }
}
