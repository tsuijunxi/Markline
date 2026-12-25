import 'custom_elements.dart';
import 'dart:async';
import 'dart:math' as math;
// Keep compatibility with Flutter releases before Material moved packages.
// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'package:markline/markline.dart';
import 'demo_data.dart';

class DemoReaderPage extends StatefulWidget {
  const DemoReaderPage({
    super.key,
    required this.runtime,
    required this.entry,
    this.searchSource,
  });
  final DemoRuntime runtime;
  final DemoEntry entry;
  final String? searchSource;
  @override
  State<DemoReaderPage> createState() => _ReaderState();
}

class _ReaderState extends State<DemoReaderPage> {
  final _scroll = ScrollController();
  final _query = TextEditingController();
  final _clock = Stopwatch();
  final _docs = <MarklineDocument>[];
  MarklineStream? _stream;
  Timer? _timer;
  int _generation = 0,
      _session = 0,
      _sent = 0,
      _requests = 0,
      _published = 0,
      _frames = 0;
  int _active = 0, _count = 0, _environmentRevision = 0;
  bool _resizing = false;
  double _width = 0, _buildWaitMs = 0;
  bool _dark = false,
      _loading = true,
      _paused = false,
      _final = true,
      _smooth = true,
      _follow = true;
  bool _expanded = false, _favorite = false, _sensitive = false;
  String? _error;
  String _status = '准备中';
  MarklinePlaybackFrame? _frame;
  List<int> _runes = [];
  bool get _streaming =>
      widget.entry.id == 'stream' || widget.entry.id == 'profile';
  bool get _profile => widget.entry.id == 'profile';
  bool get _card => widget.entry.id == 'card';
  bool get _search => widget.entry.id == 'search';
  List<String> get _sources => widget.searchSource != null
      ? [widget.searchSource!]
      : (_card
            ? [widget.runtime.cardSource(_expanded)]
            : widget.runtime.sources(widget.entry.id));

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final width = math.max(1.0, MediaQuery.sizeOf(context).width - 32);
    final dark = Theme.of(context).brightness == Brightness.dark;
    if ((_width - width).abs() > .5 || _width == 0 || dark != _dark) {
      _width = width;
      _dark = dark;
      final revision = ++_environmentRevision;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted || revision != _environmentRevision) return;
        if (_streaming && _runes.isNotEmpty && (_stream != null || _resizing))
          _reflowStream();
        else
          _load();
      });
    }
  }

  void _stop() {
    _timer?.cancel();
    _timer = null;
    _clock.stop();
    _stream?.dispose();
    _stream = null;
  }

  void _clearDocuments() {
    for (final doc in _docs) {
      doc.dispose();
    }
    _docs.clear();
  }

  Future<void> _load() async {
    final token = ++_generation;
    _resizing = false;
    _stop();
    setState(() {
      _clearDocuments();
      _loading = true;
      _error = null;
      _frame = null;
      _session++;
    });
    if (_streaming) {
      setState(() {
        _loading = false;
        _status = '点击开始播放';
        _runes = [];
        _sent = 0;
        _requests = 0;
        _published = 0;
        _frames = 0;
        _buildWaitMs = 0;
      });
      return;
    }
    final built = <MarklineDocument>[];
    try {
      for (final source in _sources) {
        final doc = await widget.runtime.engine.build(
          source,
          config: widget.runtime.config(
            _width,
            dark: _dark,
            cardMode: _card,
            cardBuilder: (context, host) => _chrome(context, host).build(host),
            expanded: _expanded,
          ),
        );
        built.add(doc);
        if (!mounted || token != _generation) {
          for (final d in built) d.dispose();
          return;
        }
      }
      setState(() {
        _docs.addAll(built);
        _loading = false;
        _status = '就绪';
      });
    } catch (error) {
      for (final doc in built) doc.dispose();
      if (mounted && token == _generation)
        setState(() {
          _error = '$error';
          _loading = false;
          _status = '构建失败';
        });
    }
  }

  Future<void> _start() async {
    final loading = _load();
    final token = _generation;
    await loading;
    if (!mounted || token != _generation) return;
    try {
      final stream = await widget.runtime.engine.createStream(
        config: widget.runtime.config(_width, dark: _dark),
      );
      if (!mounted || token != _generation) {
        stream.dispose();
        return;
      }
      _stream = stream;
      _runes = _sources.single.runes.toList();
      setState(() {
        _sent = 0;
        _paused = false;
        _final = false;
        _follow = true;
        _status = '正在接收';
      });
      _clock.reset();
      _clock.start();
      _schedule(stream, token);
    } catch (error) {
      if (mounted && token == _generation) setState(() => _error = '$error');
    }
  }

  // Width/theme changes replay only the already received source, then resume
  // the same input cursor and playback view. No source-arrival time is added.
  Future<void> _reflowStream() async {
    final token = ++_generation;
    _resizing = true;
    _stop();
    try {
      final stream = await widget.runtime.engine.createStream(
        config: widget.runtime.config(_width, dark: _dark),
      );
      if (!mounted || token != _generation) {
        stream.dispose();
        return;
      }
      _stream = stream;
      stream.setBuildDemand(true);
      if (_sent > 0) {
        final update = await stream.append(
          String.fromCharCodes(_runes.sublist(0, _sent)),
        );
        _accept(update, token);
        if (!mounted || token != _generation) return;
      }
      if (_sent >= _runes.length) {
        final update = await stream.finish();
        if (mounted && token == _generation) _final = true;
        _accept(update, token);
      } else {
        if (!_paused) _clock.start();
        _schedule(stream, token);
      }
    } catch (error) {
      if (mounted && token == _generation) setState(() => _error = '$error');
    } finally {
      if (mounted && token == _generation) _resizing = false;
    }
  }

  void _schedule(MarklineStream stream, int token) {
    _timer = Timer.periodic(const Duration(milliseconds: 50), (_) {
      if (!mounted || token != _generation || _paused) return;
      final target = math.min(
        _runes.length,
        (_clock.elapsedMicroseconds * 240 / 1000000).floor(),
      );
      if (target <= _sent) return;
      final chunk = String.fromCharCodes(_runes.sublist(_sent, target));
      _sent = target;
      final start = Stopwatch()..start();
      _requests++;
      stream
          .append(chunk)
          .then((update) {
            _buildWaitMs += start.elapsedMicroseconds / 1000;
            _accept(update, token);
          })
          .catchError((Object error) {
            if (mounted && token == _generation)
              setState(() => _error = '$error');
          });
      if (_sent == _runes.length) {
        _timer?.cancel();
        _timer = null;
        stream
            .finish()
            .then((update) {
              if (mounted && token == _generation) _final = true;
              _accept(update, token);
            })
            .catchError((Object error) {
              if (mounted && token == _generation)
                setState(() => _error = '$error');
            });
      }
    });
  }

  void _accept(MarklineStreamUpdate update, int token) {
    final doc = update.document;
    if (!mounted || token != _generation) {
      doc?.dispose();
      return;
    }
    if (doc == null) {
      if (update.status == MarklineStreamRenderStatus.buildFailed)
        setState(() => _error = '当前修订构建失败');
      return;
    }
    setState(() {
      _clearDocuments();
      _docs.add(doc);
      _published++;
    });
    if (!_smooth) _followLatest();
  }

  void _followLatest() {
    if (!_follow) return;
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || !_follow || !_scroll.hasClients) return;
      _scroll.jumpTo(_scroll.position.maxScrollExtent);
    });
  }

  void _pause() {
    setState(() {
      _paused = !_paused;
      if (_paused)
        _clock.stop();
      else
        _clock.start();
    });
  }

  void _link(MarklineLink link) {
    showDialog<void>(
      context: context,
      builder: (context) => AlertDialog(
        title: const Text('链接'),
        content: SelectableText(link.url),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(context),
            child: const Text('关闭'),
          ),
        ],
      ),
    );
  }

  void _openSearch() => Navigator.of(context).push(
    MaterialPageRoute<void>(
      builder: (_) => DemoReaderPage(
        runtime: widget.runtime,
        entry: const DemoEntry('search', '正文搜索'),
        searchSource: _sources.join('\n\n'),
      ),
    ),
  );
  DemoChrome _chrome(
    BuildContext context,
    MarklineCustomElementHost info,
  ) => DemoChrome(
    top: Padding(
      padding: const EdgeInsets.fromLTRB(16, 16, 16, 12),
      child: SizedBox(
        height: 128,
        child: ListView.separated(
          scrollDirection: Axis.horizontal,
          itemCount: 3,
          separatorBuilder: (_, __) => const SizedBox(width: 10),
          itemBuilder: (_, index) => ClipRRect(
            borderRadius: BorderRadius.circular(8),
            child: Image.asset(
              'assets/demo/card_${['forest', 'river', 'mountain'][index]}.jpg',
              width: 208,
              height: 128,
              fit: BoxFit.cover,
              semanticLabel: ['森林', '溪流', '山野'][index],
            ),
          ),
        ),
      ),
    ),
    bottom: Padding(
      padding: const EdgeInsets.all(16),
      child: Row(
        children: [
          Expanded(
            child: TextButton(
              onPressed: () => setState(() => _favorite = !_favorite),
              child: Text(_favorite ? '已收藏' : '收藏'),
            ),
          ),
          const SizedBox(width: 8),
          Expanded(
            child: TextButton(
              onPressed: () {
                setState(() => _expanded = !_expanded);
                _load();
              },
              child: Text(_expanded ? '收起正文' : '展开正文'),
            ),
          ),
        ],
      ),
    ),
  );
  Widget _document(MarklineDocument document, int index) => MarklineView(
    key: ValueKey((_session, index)),
    document: document,
    foreground: _dark ? const Color(0xffe5e7eb) : const Color(0xff1f2937),
    imageProvider: widget.runtime.image,

    onLink: _link,
    onError: (error, _) {
      if (mounted) setState(() => _error = '$error');
    },
    searchQuery: _query.text,
    searchCaseSensitive: _sensitive,
    activeSearchMatch: _active,
    revealActiveSearchMatch: _search,
    onSearchResults: (matches) {
      if (mounted && _search)
        setState(() {
          _count = matches.length;
          if (_active >= _count) _active = 0;
        });
    },
    playbackEnabled: _streaming && _smooth,
    playbackPaused: _paused,
    playbackFinal: _final,
    playbackRate: 100,
    onBuildDemandChanged: _streaming
        ? (needed) => _stream?.setBuildDemand(needed)
        : null,
    onPlaybackChanged: (frame, height) {
      if (mounted) {
        setState(() {
          _frame = frame;
          _frames++;
        });
        _followLatest();
      }
    },
    onPlaybackComplete: () {
      if (mounted) setState(() => _status = '已完成');
    },
  );
  @override
  Widget build(BuildContext context) => Scaffold(
    appBar: AppBar(
      title: Text(widget.entry.title),
      actions: [
        if ({'extended', 'production', 'large'}.contains(widget.entry.id))
          IconButton(
            tooltip: '正文搜索',
            onPressed: _docs.isEmpty ? null : _openSearch,
            icon: const Icon(Icons.search),
          ),
        if (_streaming) ...[
          IconButton(
            tooltip: _profile ? '开始' : '播放',
            onPressed: _start,
            icon: const Icon(Icons.play_arrow),
          ),
          if (!_profile)
            IconButton(
              tooltip: _paused ? '继续' : '暂停',
              onPressed: _stream == null ? null : _pause,
              icon: Icon(_paused ? Icons.play_arrow : Icons.pause),
            ),
          IconButton(
            tooltip: _profile ? '释放' : '重置',
            onPressed: _load,
            icon: Icon(_profile ? Icons.clear : Icons.refresh),
          ),
        ],
      ],
    ),
    body: Column(
      children: [
        if (_search)
          Padding(
            padding: const EdgeInsets.all(8),
            child: Column(
              children: [
                TextField(
                  controller: _query,
                  decoration: const InputDecoration(
                    hintText: '搜索正文',
                    prefixIcon: Icon(Icons.search),
                  ),
                  onChanged: (_) => setState(() => _active = 0),
                ),
                Row(
                  children: [
                    Checkbox(
                      value: _sensitive,
                      onChanged: (value) => setState(() => _sensitive = value!),
                    ),
                    const Text('区分大小写'),
                    const Spacer(),
                    Text(_count == 0 ? '0/0' : '${_active + 1}/$_count'),
                    IconButton(
                      tooltip: '上一个',
                      onPressed: _count == 0
                          ? null
                          : () => setState(
                              () => _active = (_active - 1 + _count) % _count,
                            ),
                      icon: const Icon(Icons.arrow_upward),
                    ),
                    IconButton(
                      tooltip: '下一个',
                      onPressed: _count == 0
                          ? null
                          : () => setState(
                              () => _active = (_active + 1) % _count,
                            ),
                      icon: const Icon(Icons.arrow_downward),
                    ),
                  ],
                ),
              ],
            ),
          ),
        if (_streaming)
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                if (!_profile)
                  Row(
                    children: [
                      const Text('RenderNode 复用：开启'),
                      const Spacer(),
                      const Text('平滑播放'),
                      Switch(
                        value: _smooth,
                        onChanged: (value) => setState(() => _smooth = value),
                      ),
                    ],
                  ),
                Text(
                  '$_status · $_sent/${_runes.length} 字符 · 发布 $_published · 显示 ${_frame?.sourceEnd ?? 0}',
                  style: const TextStyle(fontFamily: 'monospace', fontSize: 12),
                ),
                if (_profile) ...[
                  Text(
                    '输入批次 $_requests · 播放回调 $_frames · 更新等待累计（含排队） ${_buildWaitMs.toStringAsFixed(1)} ms',
                    style: const TextStyle(fontSize: 12),
                  ),
                  const Text(
                    '解析/排版/发布分项与 CPU 绘制探针：当前绑定未暴露，不以零值代替。',
                    style: TextStyle(fontSize: 11),
                  ),
                ],
              ],
            ),
          ),
        if (_error != null)
          Padding(
            padding: const EdgeInsets.all(8),
            child: SelectableText(
              _error!,
              style: TextStyle(color: Theme.of(context).colorScheme.error),
            ),
          ),
        Expanded(
          child: _loading
              ? const Center(child: CircularProgressIndicator())
              : NotificationListener<ScrollNotification>(
                  onNotification: (event) {
                    if (event is ScrollStartNotification &&
                        event.dragDetails != null &&
                        _streaming)
                      setState(() => _follow = false);
                    return false;
                  },
                  child: ListView.builder(
                    controller: _scroll,
                    itemCount: _docs.length,
                    itemBuilder: (_, i) => Padding(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 16,
                        vertical: 12,
                      ),
                      child: _document(_docs[i], i),
                    ),
                  ),
                ),
        ),
      ],
    ),
    floatingActionButton: _streaming && !_follow
        ? FloatingActionButton.small(
            tooltip: '回到底部',
            onPressed: () {
              setState(() => _follow = true);
              _followLatest();
            },
            child: const Icon(Icons.arrow_downward),
          )
        : null,
  );
  @override
  void dispose() {
    _generation++;
    _stop();
    _clearDocuments();
    _scroll.dispose();
    _query.dispose();
    super.dispose();
  }
}
