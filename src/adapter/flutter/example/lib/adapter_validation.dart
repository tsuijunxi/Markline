import 'custom_elements.dart';
// Isolated technical playground retained for adapter regressions.
import 'dart:async';
import 'package:flutter/widgets.dart';
import 'package:flutter/services.dart';
import 'package:markline/markline.dart';

class NativeMarkdownExample extends StatefulWidget {
  const NativeMarkdownExample({super.key});
  @override
  State<NativeMarkdownExample> createState() => _ExampleState();
}

class _ExampleState extends State<NativeMarkdownExample> {
  MarklineEngine? _engine;
  MarklineDocument? _document;
  MarklineStream? _stream;
  MarklineSelectionController _selectionController =
      MarklineSelectionController();
  String? _error;
  String? _openedLink;
  String? _queryResult;
  String _searchQuery = '';
  bool _longSearch = false;
  bool _businessCard = false;
  bool _playbackEnabled = false,
      _playbackPaused = false,
      _playbackFinal = true,
      _playbackActive = false;
  bool _followTail = true;
  final _scrollController = ScrollController();
  int _activeSearchMatch = 0, _searchCount = 0;
  int _generation = 0, _playbackSession = 0;
  static const _width = 320.0;
  static const _source = '''# Direct C++ rendering

The **same engine** performs parsing, shaping and layout in the background.
[Flutter](https://flutter.dev) paints its retained glyphs on Canvas.

![Inline photo](https://example.test/markline-inline.png)

| Phase | Owner |
|---|---|
| Parse and layout | Shared C++ |
| Paint and scrolling | Flutter |
| Table image | ![Table photo](https://example.test/markline-table.png) |

```json
{"description":"A deliberately long line to exercise horizontal scrolling", "ready":true}
```

The final paragraph appears after the code block.
''';

  @override
  void initState() {
    super.initState();
    _initialize();
  }

  Future<void> _initialize() async {
    try {
      final bytes = await rootBundle.load('assets/fonts/Roboto-Regular.ttf');
      const path = String.fromEnvironment('MARKLINE_LIBRARY');
      final engine = await MarklineEngine.create(
        libraryPath: path.isEmpty ? null : path,
        fonts: [MarklineFontAsset('Body', Uint8List.sublistView(bytes))],
      );
      if (!mounted) {
        engine.dispose();
        return;
      }
      _engine = engine;
      await _showWhole();
    } catch (error) {
      if (mounted)
        setState(() {
          _error = '$error';
        });
    }
  }

  void _receiveStreamUpdate(MarklineStreamUpdate update, int generation) {
    final document = update.document;
    if (!mounted || generation != _generation) {
      document?.dispose();
      return;
    }
    if (document != null)
      _publish(document);
    else if (update.status == MarklineStreamRenderStatus.buildFailed) {
      setState(
        () => _error = 'Stream build failed at revision ${update.revision}',
      );
    }
  }

  void _publish(MarklineDocument document) {
    final previous = _document;
    setState(() {
      _document = document;
      _queryResult = null;
      _searchQuery = '';
      _longSearch = false;
      _businessCard = false;
      _activeSearchMatch = 0;
      _openedLink = null;
      _error = null;
    });
    previous?.dispose();
  }

  static const _cardSource = '''Before card.

<business-card id="trip">
<gallery>Business-owned images</gallery>
<markdown>
## Card description

This **Markdown body** shares selection with the paragraphs outside the card.
Open the [card link](https://example.test/card).
</markdown>
<actions>Details and Save</actions>
</business-card>

After card.
''';

  static final _customViewSource =
      '# Custom attachments\n\n'
      'Inline <badge id="offer" title="Inline offer" alt="Offer"/> after.\n\n'
      'This sample keeps ordinary Markdown text in the same document while the host supplies the pink controls. '
      'Layout and baseline measurements come from C++, and each control remains independently interactive.\n\n'
      '| Item | Details | Action |\n|---|---|---|\n'
      '| Product | ${'long_column_' * 18} | <badge id="offer" title="Table offer" alt="Offer"/> |\n\n'
      'End of attachment demo.';

  Widget _customViewChrome(
    BuildContext context,
    MarklineCustomElementHost view,
  ) {
    final title = view.request.attributes['title'] ?? view.request.tag;
    void activate() => setState(() => _queryResult = 'Custom view: $title');
    return Semantics(
      button: true,
      label: title,
      excludeSemantics: true,
      onTap: activate,
      identifier:
          'markline-business-attachment-${title == 'Table offer' ? 'table' : 'inline'}',
      child: GestureDetector(
        onTap: activate,
        child: ColoredBox(
          color: const Color(0xffec4899),
          child: Center(
            child: Text(
              title,
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
              style: const TextStyle(fontSize: 12, color: Color(0xffffffff)),
            ),
          ),
        ),
      ),
    );
  }

  static MarklineCustomElementSize _measureBadge(
    Map<String, String> attributes,
    MarklineCustomElementContext context,
  ) {
    final width = context.maxWidth > 0 && context.maxWidth < 100
        ? context.maxWidth
        : 100.0;
    return MarklineCustomElementSize(width, context.fontSize + 8, 4);
  }

  Future<void> _showCustomViews({bool playback = false}) async {
    final engine = _engine;
    if (engine == null) return;
    final generation = ++_generation;
    _stream?.dispose();
    _stream = null;
    try {
      final document = await engine.build(
        _customViewSource,
        config: MarklineConfig(
          width: _width,
          customElements: [
            MarklineCustomElementRegistration.tag(
              'badge',
              MarklineCustomElementProvider(
                prepare: (request, context) =>
                    MarklineCustomElementPreparation.ready(
                      MarklinePreparedCustomElement.hostedView(
                        size: _measureBadge(request.attributes, context),
                        viewFactory: _customViewChrome,
                      ),
                    ),
              ),
            ),
          ],
        ),
      );
      if (!mounted || generation != _generation) {
        document.dispose();
        return;
      }
      _publish(document);
      setState(() {
        _startViewSession();
        _playbackEnabled = playback;
        _playbackPaused = false;
        _playbackFinal = true;
        _playbackActive = playback;
        _followTail = true;
      });
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (mounted &&
            generation == _generation &&
            _scrollController.hasClients)
          _scrollController.jumpTo(0);
      });
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() => _error = '$error');
    }
  }

  Future<void> _showCards() async {
    final engine = _engine;
    if (engine == null) return;
    final generation = ++_generation;
    _stream?.dispose();
    _stream = null;
    // Business extracts its own slot; no engine-side HTML masking/extraction.
    const opening = '<markdown>', closing = '</markdown>';
    final start = _cardSource.indexOf(opening) + opening.length;
    final end = _cardSource.indexOf(closing, start);
    final definition = demoCardElement(
      _cardSource.substring(start, end),
      'description',
      const MarklineInsets(top: 140, left: 12, bottom: 56, right: 12),
      (context, host) => _cardChrome(context, host).build(host),
    );
    try {
      final document = await engine.build(
        _cardSource,
        config: MarklineConfig(width: _width, customElements: [definition]),
      );
      if (!mounted || generation != _generation) {
        document.dispose();
        return;
      }
      _publish(document);
      setState(() {
        _businessCard = true;
        _startViewSession();
        _playbackEnabled = false;
        _playbackActive = false;
        _playbackFinal = true;
      });
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (mounted && _scrollController.hasClients)
          _scrollController.jumpTo(0);
      });
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() => _error = '$error');
    }
  }

  Future<void> _reflow() async {
    final current = _document;
    if (current == null) return;
    final generation = ++_generation;
    final businessCard = _businessCard;
    final width = current.size.width < _width ? _width : _width * .75;
    _stream?.dispose();
    _stream = null;
    try {
      final document = await current.relayoutToWidth(width);
      if (!mounted || generation != _generation) {
        document.dispose();
        return;
      }
      _publish(document);
      setState(() {
        _businessCard = businessCard;
        _queryResult = 'Width ${width.toStringAsFixed(0)}';
        _startViewSession();
        _playbackEnabled = false;
        _playbackActive = false;
        _playbackFinal = true;
      });
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() => _error = '$error');
    }
  }

  DemoChrome _cardChrome(BuildContext context, MarklineCustomElementHost card) {
    return DemoChrome(
      top: Semantics(
        container: true,
        explicitChildNodes: true,
        identifier: 'markline-business-gallery',
        child: SingleChildScrollView(
          scrollDirection: Axis.horizontal,
          child: Row(
            children: [
              for (var i = 1; i <= 3; i++)
                Padding(
                  padding: const EdgeInsets.all(8),
                  child: Column(
                    mainAxisAlignment: MainAxisAlignment.center,
                    children: [
                      Image.asset(
                        'assets/markline-image.png',
                        width: 128,
                        height: 80,
                        fit: BoxFit.cover,
                        semanticLabel: 'Gallery photo $i',
                      ),
                      Text('Photo $i'),
                    ],
                  ),
                ),
            ],
          ),
        ),
      ),
      bottom: Row(
        mainAxisAlignment: MainAxisAlignment.spaceEvenly,
        children: [
          _action(
            'Details',
            () => setState(() => _queryResult = 'Card details'),
          ),
          _action('Save', () => setState(() => _queryResult = 'Card saved')),
        ],
      ),
    );
  }

  Future<void> _showWhole({bool playback = false}) async {
    final engine = _engine;
    if (engine == null) return;
    final generation = ++_generation;
    _stream?.dispose();
    _stream = null;
    try {
      final document = await engine.build(
        _source,
        config: const MarklineConfig(width: _width),
      );
      if (!mounted || generation != _generation) {
        document.dispose();
        return;
      }
      _publish(document);
      setState(() {
        _startViewSession();
        _playbackEnabled = playback;
        _playbackPaused = false;
        _playbackFinal = true;
        _playbackActive = playback;
        _followTail = true;
      });
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (mounted &&
            generation == _generation &&
            _scrollController.hasClients)
          _scrollController.jumpTo(0);
      });
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() {
          _error = '$error';
        });
    }
  }

  Future<void> _showLongSearch() async {
    final engine = _engine;
    if (engine == null) return;
    final generation = ++_generation;
    _stream?.dispose();
    _stream = null;
    final paragraphs = List.generate(
      18,
      (i) => 'Section $i describes a different part of a long document.',
    ).join('\n\n');
    final source =
        '# Search navigation\n\n[top needle](https://example.test/top)\n\n$paragraphs\n\n'
        '| Left | Right |\n|---|---|\n| ${'long_column_' * 18} | [deep needle](https://example.test/deep) |';
    try {
      final document = await engine.build(
        source,
        config: const MarklineConfig(width: _width),
      );
      if (!mounted || generation != _generation) {
        document.dispose();
        return;
      }
      _publish(document);
      setState(() {
        _startViewSession();
        _playbackEnabled = false;
        _playbackActive = false;
        _playbackFinal = true;
        _longSearch = true;
        _searchQuery = 'needle';
        _activeSearchMatch = 1;
        _searchCount = 0;
      });
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() {
          _error = '$error';
        });
    }
  }

  Future<void> _showQueries() async {
    if (_longSearch) {
      if (_searchCount > 0)
        setState(() {
          _activeSearchMatch = (_activeSearchMatch + 1) % _searchCount;
          _queryResult =
              '$_searchCount matches, current ${_activeSearchMatch + 1}';
        });
      return;
    }
    final document = _document;
    if (document == null) return;
    final generation = _generation;
    // The view can publish another stream revision while the query is running.
    final retained = document.retain();
    try {
      final headings = await retained.headings();
      final matches = await retained.findText('Flutter');
      if (mounted &&
          generation == _generation &&
          identical(document, _document)) {
        setState(() {
          _queryResult =
              '${headings.length} heading, ${matches.length} matches';
          _searchQuery = 'Flutter';
        });
      }
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() {
          _error = '$error';
        });
    } finally {
      retained.dispose();
    }
  }

  void _buildDemandChanged(bool needed) {
    _stream?.setBuildDemand(needed);
  }

  Future<void> _showStream() async {
    final engine = _engine;
    if (engine == null) return;
    final generation = ++_generation;
    _stream?.dispose();
    _stream = null;
    final previous = _document;
    setState(() {
      _document = null;
      _startViewSession();
      _playbackEnabled = true;
      _playbackPaused = false;
      _playbackFinal = false;
      _playbackActive = true;
      _followTail = true;
    });
    previous?.dispose();
    MarklineStream? stream;
    try {
      stream = await engine.createStream(
        config: const MarklineConfig(width: _width),
      );
      if (!mounted || generation != _generation) return;
      _stream = stream;
      final clock = Stopwatch()..start();
      final characters = _source.runes.toList();
      var position = 0;
      while (position < characters.length &&
          mounted &&
          generation == _generation) {
        await Future<void>.delayed(const Duration(milliseconds: 25));
        if (!mounted || generation != _generation) break;
        final target = (clock.elapsedMilliseconds * 60 ~/ 1000)
            .clamp(position, characters.length)
            .toInt();
        if (target == position) continue;
        final pending = stream.append(
          String.fromCharCodes(characters.sublist(position, target)),
        );
        pending.then(
          (update) => _receiveStreamUpdate(update, generation),
          onError: (Object error, StackTrace stack) {
            if (mounted && generation == _generation)
              setState(() => _error = '$error');
          },
        );
        position = target;
      }
      if (mounted && generation == _generation) {
        final update = await stream.finish();
        if (!mounted || generation != _generation) {
          update.document?.dispose();
          return;
        }
        _receiveStreamUpdate(update, generation);
        if (update.published)
          setState(() {
            _playbackFinal = true;
          });
      }
    } catch (error) {
      if (mounted && generation == _generation)
        setState(() {
          _error = '$error';
        });
    } finally {
      stream?.dispose();
      if (identical(_stream, stream)) _stream = null;
    }
  }

  void _startViewSession() {
    _selectionController.dispose();
    _selectionController = MarklineSelectionController();
    _playbackSession++;
  }

  Future<void> _selectAll() async {
    final controller = _selectionController;
    final accepted = await controller.selectAllText();
    if (!mounted || !identical(controller, _selectionController)) return;
    setState(
      () => _queryResult = accepted
          ? 'Selected: ${controller.selectedText.split('\n').first}'
          : 'Selection unavailable',
    );
  }

  void _clearSelection() {
    _selectionController.clearSelection();
    setState(() => _queryResult = 'Selection cleared');
  }

  @override
  void dispose() {
    _generation++;
    _selectionController.dispose();
    _stream?.dispose();
    _document?.dispose();
    _engine?.dispose();
    _scrollController.dispose();
    super.dispose();
  }

  Widget _action(String label, VoidCallback action, {String? identifier}) =>
      Semantics(
        identifier: identifier,
        button: true,
        child: GestureDetector(
          onTap: action,
          behavior: HitTestBehavior.opaque,
          child: Padding(
            padding: const EdgeInsets.all(16),
            child: Text(
              label,
              style: const TextStyle(color: Color(0xff2563eb)),
            ),
          ),
        ),
      );

  @override
  Widget build(BuildContext context) => ColoredBox(
    color: const Color(0xffffffff),
    child: SafeArea(
      child: Column(
        children: [
          Padding(
            padding: const EdgeInsets.all(16),
            child: Row(
              children: [
                Expanded(
                  child: Text(
                    _queryResult ??
                        (_openedLink == null
                            ? 'Markline native canvas'
                            : 'Opened $_openedLink'),
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                  ),
                ),
                _action(
                  _playbackActive
                      ? (_playbackPaused ? 'Resume' : 'Pause')
                      : 'Play',
                  () {
                    if (_playbackActive) {
                      setState(() {
                        _playbackPaused = !_playbackPaused;
                      });
                    } else {
                      if (_document?.customElements.isNotEmpty ?? false)
                        _showCustomViews(playback: true);
                      else
                        _showWhole(playback: true);
                    }
                  },
                ),
                _action('Long search', _showLongSearch),
              ],
            ),
          ),
          Expanded(
            child: NotificationListener<ScrollNotification>(
              onNotification: (notice) {
                if (notice.metrics.axis == Axis.vertical) {
                  if (notice is ScrollStartNotification &&
                      notice.dragDetails != null)
                    _followTail = false;
                  if (notice is ScrollEndNotification)
                    _followTail = notice.metrics.extentAfter < 24;
                }
                return false;
              },
              child: SingleChildScrollView(
                controller: _scrollController,
                child: Center(
                  child: SizedBox(
                    width: _width,
                    child: Column(
                      children: [
                        if (_error != null) Text(_error!),
                        if (_document != null)
                          MarklineView(
                            key: ValueKey(_playbackSession),
                            document: _document!,
                            selectionController: _selectionController,

                            selectionActions: [
                              MarklineSelectionAction(
                                identifier: 'review',
                                title: 'Review',
                              ),
                            ],
                            onSelectionAction: (identifier, text) => setState(() {
                              _queryResult =
                                  'Reviewed selection: ${text.split('\n').first}';
                            }),

                            playbackEnabled: _playbackEnabled,
                            playbackPaused: _playbackPaused,
                            playbackFinal: _playbackFinal,
                            onBuildDemandChanged: _buildDemandChanged,
                            onPlaybackComplete: () {
                              if (mounted)
                                setState(() {
                                  _playbackActive = false;
                                });
                            },
                            onPlaybackChanged: (frame, height) {
                              if (_playbackActive && _followTail)
                                WidgetsBinding.instance.addPostFrameCallback((
                                  _,
                                ) {
                                  if (mounted &&
                                      _followTail &&
                                      _scrollController.hasClients) {
                                    final position = _scrollController.position;
                                    if (position.pixels !=
                                        position.maxScrollExtent)
                                      _scrollController.jumpTo(
                                        position.maxScrollExtent,
                                      );
                                  }
                                });
                            },
                            searchQuery: _searchQuery,
                            activeSearchMatch: _activeSearchMatch,
                            revealActiveSearchMatch: _longSearch,
                            onSearchResults: (matches) {
                              if (_longSearch)
                                setState(() {
                                  _searchCount = matches.length;
                                  _queryResult =
                                      '$_searchCount matches, current ${_activeSearchMatch + 1}';
                                });
                            },
                            onLink: (link) => setState(() {
                              _queryResult = null;
                              _openedLink = link.url;
                            }),
                            // Stable semantic URLs use a bundled PNG here so the
                            // demo exercises real decoding without network setup.
                            imageProvider: (_) =>
                                const AssetImage('assets/markline-image.png'),
                            onError: (error, stack) {
                              if (mounted)
                                setState(() {
                                  _error = '$error';
                                });
                            },
                          ),
                      ],
                    ),
                  ),
                ),
              ),
            ),
          ),
          Wrap(
            alignment: WrapAlignment.center,
            children: [
              _action('Whole document', _showWhole),
              _action('Streaming', _showStream),
              _action('Query', _showQueries),
              _action('Cards', _showCards),
              _action('Reflow', _reflow),
              _action('Attachments', _showCustomViews),
              _action(
                'Select all',
                _selectAll,
                identifier: 'markline-host-select-all',
              ),
              _action(
                'Clear',
                _clearSelection,
                identifier: 'markline-host-clear-selection',
              ),
            ],
          ),
        ],
      ),
    ),
  );
}
