import 'dart:async';
import 'dart:math' as math;
// Keep compatibility with Flutter releases before Material moved packages.
// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:markline/markline.dart';
import 'demo_data.dart';

class DemoChatPage extends StatefulWidget {
  const DemoChatPage({super.key, required this.runtime});
  final DemoRuntime runtime;
  @override
  State<DemoChatPage> createState() => _ChatState();
}

class _Message {
  _Message(this.id, this.question, this.answer);
  final int id;
  final String question, answer;
  final selection = MarklineSelectionController();
  Future<void>? finishing;
  MarklineStream? stream;
  MarklineDocument? document;
  String source = '', status = '正在准备回答…';
  int offset = 0, chunk = 0, generation = 0;
  bool inputDone = false,
      disposed = false,
      autoQueued = false,
      stopRequested = false;
  void dispose() {
    disposed = true;
    generation++;
    stream?.dispose();
    stream = null;
    document?.dispose();
    document = null;
    selection.dispose();
  }
}

class _ChatState extends State<DemoChatPage> {
  final _messages = <_Message>[];
  final _input = TextEditingController();
  final _scroll = ScrollController();
  Timer? _timer, _autoTimer;
  int _session = 0;
  double _layoutWidth = 0;
  bool _layoutDark = false, _resizing = false;
  _Message? _active;
  int _turn = 0, _nextId = 0;
  bool _follow = true, _auto = false, _sending = false;
  double get _width => _layoutWidth;
  bool get _dark => _layoutDark;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final width = math.max(1.0, MediaQuery.sizeOf(context).width - 56);
    final dark = Theme.of(context).brightness == Brightness.dark;
    final changed =
        _layoutWidth > 0 &&
        ((_layoutWidth - width).abs() > .5 || dark != _layoutDark);
    _layoutWidth = width;
    _layoutDark = dark;
    if (changed) {
      final session = ++_session;
      _timer?.cancel();
      _timer = null;
      _resizing = true;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (mounted && session == _session) _reflow(session);
      });
    }
  }

  Future<void> _reflow(int session) async {
    try {
      for (final message in List<_Message>.of(_messages)) {
        if (!mounted || session != _session || message.disposed) return;
        if (message == _active && !message.inputDone) {
          await _start(message, resume: true);
        } else {
          final token = ++message.generation;
          final document = await widget.runtime.engine.build(
            message.source,
            config: widget.runtime.config(_width, dark: _dark),
          );
          if (!mounted ||
              session != _session ||
              message.disposed ||
              token != message.generation) {
            document.dispose();
            continue;
          }
          final old = message.document;
          setState(() => message.document = document);
          old?.dispose();
        }
      }
    } catch (error) {
      if (mounted && session == _session && _active != null)
        setState(() => _active!.status = '$error');
    } finally {
      if (mounted && session == _session) setState(() => _resizing = false);
    }
  }

  void _followLatest() {
    if (!_follow) return;
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted && _follow && _scroll.hasClients)
        _scroll.jumpTo(_scroll.position.maxScrollExtent);
    });
  }

  void _publish(_Message message, MarklineStreamUpdate update, int token) {
    final document = update.document;
    if (!mounted || message.disposed || message.generation != token) {
      document?.dispose();
      return;
    }
    if (document == null) {
      if (update.status == MarklineStreamRenderStatus.buildFailed)
        setState(() => message.status = '当前修订构建失败');
      return;
    }
    final old = message.document;
    setState(() => message.document = document);
    old?.dispose();
  }

  Future<void> _finishActive() async {
    _timer?.cancel();
    _timer = null;
    final message = _active;
    if (message != null && !message.inputDone) {
      message.stopRequested = true;
      if (message.stream == null) return;
      await _finishMessage(message, message.generation, stopped: true);
    }
  }

  Future<void> _finishMessage(
    _Message message,
    int token, {
    bool stopped = false,
  }) {
    // Stop and end-of-input can coincide. Submit exactly one finish barrier.
    return message.finishing ??= () async {
      final stream = message.stream;
      if (stream == null) return;
      if (message.source.isEmpty) {
        stream.dispose();
        message.stream = null;
        if (mounted && !message.disposed && token == message.generation) {
          setState(() {
            message.inputDone = true;
            message.status = stopped ? '已停止接收' : '接收完成';
          });
        }
        return;
      }
      try {
        final update = await stream.finish();
        if (!mounted || message.disposed || token != message.generation) {
          update.document?.dispose();
          return;
        }
        // A received suffix is final only once the final publication is ready.
        setState(() {
          message.inputDone = true;
          message.status = stopped ? '已停止接收' : '接收完成';
        });
        _publish(message, update, token);
      } catch (error) {
        if (mounted && !message.disposed && token == message.generation)
          setState(() => message.status = '$error');
      }
    }();
  }

  Future<void> _send() async {
    if (_sending || _resizing) return;
    final session = _session;
    _sending = true;
    try {
      await _finishActive();
      if (!mounted || session != _session) return;
      final turn = widget.runtime.turns[_turn++ % widget.runtime.turns.length];
      final question = _input.text.trim().isEmpty
          ? turn['question'] as String
          : _input.text.trim();
      _input.clear();
      final message = _Message(++_nextId, question, turn['answer'] as String);
      setState(() {
        _messages.add(message);
        _active = message;
        _follow = true;
      });
      _followLatest();
      await _start(message);
    } catch (error) {
      if (mounted && _active != null)
        setState(() => _active!.status = '$error');
    } finally {
      _sending = false;
    }
  }

  Future<void> _start(_Message message, {bool resume = false}) async {
    final session = _session;
    final token = ++message.generation;
    message.finishing = null;
    message.stream?.dispose();
    message.stream = null;
    final stream = await widget.runtime.engine.createStream(
      config: widget.runtime.config(_width, dark: _dark),
    );
    if (!mounted ||
        session != _session ||
        message.disposed ||
        token != message.generation) {
      stream.dispose();
      return;
    }
    message.stream = stream;
    if (!resume) {
      message.source = '';
      message.offset = 0;
      message.chunk = 0;
    }
    message.inputDone = false;
    final characters = message.answer.characters
        .toList(); // Never split a composed user-visible character.
    if (resume && message.source.isNotEmpty) {
      stream.setBuildDemand(true);
      final update = await stream.append(message.source);
      _publish(message, update, token);
      if (!mounted ||
          session != _session ||
          message.disposed ||
          token != message.generation)
        return;
    }
    setState(() => message.status = '正在回答');
    if (message.stopRequested) {
      await _finishMessage(message, token, stopped: true);
      return;
    }
    if (message.offset >= characters.length) {
      await _finishMessage(message, token);
      return;
    }
    _timer = Timer.periodic(
      Duration(milliseconds: widget.runtime.chatInterval),
      (_) {
        if (!mounted ||
            message.disposed ||
            message != _active ||
            token != message.generation)
          return;
        final sizes = widget.runtime.chatChunks;
        final count = sizes[message.chunk++ % sizes.length];
        final end = math.min(characters.length, message.offset + count);
        final chunk = characters.sublist(message.offset, end).join();
        message.offset = end;
        message.source += chunk;
        stream
            .append(chunk)
            .then((update) => _publish(message, update, token))
            .catchError((Object error) {
              if (mounted && !message.disposed)
                setState(() => message.status = '$error');
            });
        if (end == characters.length) {
          _timer?.cancel();
          _timer = null;
          _finishMessage(message, token);
        }
      },
    );
  }

  void _clear() {
    _session++;
    _resizing = false;
    _autoTimer?.cancel();
    _timer?.cancel();
    _timer = null;
    for (final message in _messages) message.dispose();
    setState(() {
      _messages.clear();
      _active = null;
      _turn = 0;
      _auto = false;
    });
  }

  void _completed(_Message message) {
    if (!mounted || message.disposed || !message.inputDone) return;
    if (message.status != '已完成') setState(() => message.status = '已完成');
    if (_auto && message == _active && !message.autoQueued) {
      message.autoQueued = true;
      if (_turn < widget.runtime.turns.length) {
        _autoTimer?.cancel();
        _autoTimer = Timer(const Duration(milliseconds: 100), () {
          if (!mounted || !_auto || message != _active || message.disposed)
            return;
          if (_sending || _resizing) {
            message.autoQueued = false;
            _completed(message);
          } else {
            _send();
          }
        });
      } else
        setState(() => _auto = false);
    }
  }

  @override
  Widget build(BuildContext context) => Scaffold(
    appBar: AppBar(
      title: const Text('QA 聊天'),
      actions: [
        TextButton(
          onPressed: () {
            setState(() => _auto = !_auto);
            if (_auto) _send();
          },
          child: Text(_auto ? '停止自动' : '自动测试'),
        ),
        IconButton(
          tooltip: '清空',
          onPressed: _clear,
          icon: const Icon(Icons.delete_outline),
        ),
      ],
    ),
    body: Column(
      children: [
        const Padding(
          padding: EdgeInsets.all(8),
          child: Text(
            '本地 QA 样例 · 留空发送可依次查看预设回答',
            style: TextStyle(fontSize: 12),
          ),
        ),
        Expanded(
          child: NotificationListener<ScrollNotification>(
            onNotification: (event) {
              if (event is ScrollStartNotification &&
                  event.dragDetails != null &&
                  event.metrics.axis == Axis.vertical)
                setState(() => _follow = false);
              return false;
            },
            child: ListView.builder(
              controller: _scroll,
              itemCount: _messages.length,
              itemBuilder: (_, index) {
                final message = _messages[index];
                return Padding(
                  key: ValueKey(message.id),
                  padding: const EdgeInsets.symmetric(
                    horizontal: 16,
                    vertical: 8,
                  ),
                  child: Column(
                    children: [
                      Align(
                        alignment: Alignment.centerRight,
                        child: Container(
                          constraints: BoxConstraints(maxWidth: _width * .85),
                          padding: const EdgeInsets.all(12),
                          decoration: BoxDecoration(
                            color: const Color(0xff2e64d4),
                            borderRadius: BorderRadius.circular(12),
                          ),
                          child: Text(
                            message.question,
                            style: const TextStyle(color: Colors.white),
                          ),
                        ),
                      ),
                      const SizedBox(height: 12),
                      Container(
                        width: double.infinity,
                        padding: const EdgeInsets.all(12),
                        decoration: BoxDecoration(
                          color: Theme.of(
                            context,
                          ).colorScheme.surfaceContainerLow,
                          borderRadius: BorderRadius.circular(12),
                        ),
                        child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          children: [
                            Row(
                              children: [
                                Expanded(
                                  child: Text(
                                    'Markline · ${message.status}',
                                    style: const TextStyle(fontSize: 12),
                                  ),
                                ),
                                IconButton(
                                  tooltip: '复制回答',
                                  onPressed: message.source.isEmpty
                                      ? null
                                      : () => Clipboard.setData(
                                          ClipboardData(text: message.source),
                                        ),
                                  icon: const Icon(Icons.copy, size: 18),
                                ),
                                if (message == _active && !message.inputDone)
                                  TextButton(
                                    onPressed: _resizing
                                        ? null
                                        : () {
                                            _auto = false;
                                            _finishActive();
                                          },
                                    child: const Text('停止'),
                                  ),
                              ],
                            ),
                            if (message.document == null)
                              Text(message.inputDone ? '暂无内容' : '正在准备回答…')
                            else
                              MarklineView(
                                key: ValueKey(message.id),
                                document: message.document!,
                                selectionController: message.selection,
                                foreground: _dark
                                    ? const Color(0xffe5e7eb)
                                    : const Color(0xff1f2937),
                                imageProvider: widget.runtime.image,
                                customViewBuilder: widget.runtime.badge,
                                playbackEnabled: true,
                                playbackFinal: message.inputDone,
                                playbackRate: 100,
                                onBuildDemandChanged: (needed) =>
                                    message.stream?.setBuildDemand(needed),
                                onPlaybackChanged: (_, __) => _followLatest(),
                                onPlaybackComplete: () => _completed(message),
                                onSelectionChanged: (selection) {
                                  if (selection != null && mounted)
                                    setState(() => _follow = false);
                                },
                                onLink: (link) => showDialog<void>(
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
                                ),
                                onError: (error, _) {
                                  if (mounted && !message.disposed)
                                    setState(() => message.status = '$error');
                                },
                              ),
                          ],
                        ),
                      ),
                    ],
                  ),
                );
              },
            ),
          ),
        ),
        if (!_follow)
          TextButton.icon(
            onPressed: () {
              for (final message in _messages)
                message.selection.clearSelection();
              setState(() => _follow = true);
              _followLatest();
            },
            icon: const Icon(Icons.arrow_downward),
            label: const Text('回到底部'),
          ),
        SafeArea(
          top: false,
          child: Padding(
            padding: const EdgeInsets.all(8),
            child: Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _input,
                    decoration: const InputDecoration(
                      hintText: '输入问题，留空使用示例问题',
                    ),
                    onSubmitted: (_) => _send(),
                  ),
                ),
                const SizedBox(width: 8),
                FilledButton(
                  onPressed: _resizing ? null : _send,
                  child: const Text('发送'),
                ),
              ],
            ),
          ),
        ),
      ],
    ),
  );
  @override
  void dispose() {
    _session++;
    _autoTimer?.cancel();
    _timer?.cancel();
    for (final message in _messages) message.dispose();
    _scroll.dispose();
    _input.dispose();
    super.dispose();
  }
}
