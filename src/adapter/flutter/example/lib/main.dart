//
//  main.dart
//  Markline
//
//  Created on 12/19/2026.
//

import 'dart:async';
import 'package:flutter/widgets.dart';
import 'package:flutter/services.dart';
import 'package:markline/markline.dart';

// The iOS runner links the shared C++ Pod directly. Manual host integration can
// override the library using --dart-define=MARKLINE_LIBRARY=/path/to/libmarkline_ffi.dylib.
void main() => runApp(
  WidgetsApp(
    color: const Color(0xffffffff),
    builder: (context, child) => DefaultTextStyle(
      style: TextStyle(color: Color(0xff1f2937), fontSize: 16),
      child: child ?? const SizedBox.shrink(),
    ),
    onGenerateRoute: (settings) => PageRouteBuilder<void>(
      settings: settings,
      pageBuilder: (context, animation, secondaryAnimation) =>
          const NativeMarkdownExample(),
    ),
  ),
);

class NativeMarkdownExample extends StatefulWidget {
  const NativeMarkdownExample({super.key});
  @override
  State<NativeMarkdownExample> createState() => _ExampleState();
}

class _ExampleState extends State<NativeMarkdownExample> {
  MarklineEngine? _engine;
  MarklineDocument? _document;
  MarklineStream? _stream;
  String? _error;
  String? _openedLink;
  String? _queryResult;
  String _searchQuery = '';
  bool _longSearch = false;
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

  void _publish(MarklineDocument document) {
    final previous = _document;
    setState(() {
      _document = document;
      _queryResult = null;
      _searchQuery = '';
      _longSearch = false;
      _activeSearchMatch = 0;
      _openedLink = null;
      _error = null;
    });
    previous?.dispose();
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
        _playbackSession++;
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
        _playbackSession++;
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

  Future<void> _showStream() async {
    final engine = _engine;
    if (engine == null) return;
    final generation = ++_generation;
    _stream?.dispose();
    _stream = null;
    final previous = _document;
    setState(() {
      _document = null;
      _playbackSession++;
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
        final update = await stream.append(
          String.fromCharCodes(characters.sublist(position, target)),
        );
        position = target;
        if (!mounted || generation != _generation) {
          update.document.dispose();
          break;
        }
        _publish(update.document);
      }
      if (mounted && generation == _generation) {
        final update = await stream.finish();
        if (!mounted || generation != _generation) {
          update.document.dispose();
          return;
        }
        _publish(update.document);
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

  @override
  void dispose() {
    _generation++;
    _stream?.dispose();
    _document?.dispose();
    _engine?.dispose();
    _scrollController.dispose();
    super.dispose();
  }

  Widget _action(String label, VoidCallback action) => Semantics(
    button: true,
    child: GestureDetector(
      onTap: action,
      behavior: HitTestBehavior.opaque,
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Text(label, style: const TextStyle(color: Color(0xff2563eb))),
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
                            playbackEnabled: _playbackEnabled,
                            playbackPaused: _playbackPaused,
                            playbackFinal: _playbackFinal,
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
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceEvenly,
            children: [
              _action('Whole document', _showWhole),
              _action('Streaming', _showStream),
              _action('Query', _showQueries),
            ],
          ),
        ],
      ),
    ),
  );
}
