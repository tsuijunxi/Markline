import 'dart:async';
// Keep compatibility with Flutter releases before Material moved packages.
// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'package:flutter/rendering.dart';
import 'package:markline/markline.dart';
import 'demo_data.dart';

/// Local comparison uses the same plain-text fixture and registered fonts.
/// Timings are host observations, not equivalents of native UIKit probes.
class DemoBenchmarkPage extends StatefulWidget {
  const DemoBenchmarkPage({super.key, required this.runtime});
  final DemoRuntime runtime;
  @override
  State<DemoBenchmarkPage> createState() => _BenchmarkState();
}

class _BenchmarkState extends State<DemoBenchmarkPage> {
  int _batch = 0, _generation = 0;
  bool _running = false, _native = true;
  String _source = '', _status = '选择文本后点击开始';
  MarklineDocument? _document;
  final List<String> _results = [];
  Completer<void>? _ready;
  Completer<double>? _paint;
  List<Map<String, dynamic>> get _batches =>
      ((widget.runtime.catalog['benchmark'] as Map)['batches'] as List)
          .cast<Map<String, dynamic>>();
  TextStyle get _style => TextStyle(
    fontFamily: widget.runtime.fontFamily,
    fontFamilyFallback: widget.runtime.fonts
        .skip(1)
        .map((f) => f.family)
        .toList(),
    fontSize: 16,
    height: 1.4,
  );

  Future<void> _run() async {
    if (_running) return;
    final token = ++_generation;
    setState(() {
      _running = true;
      _results.clear();
      _status = '正在测量';
    });
    try {
      await widget.runtime
          .registerFlutterFonts(); // Warm-up excluded from both measurements.
      if (!mounted || token != _generation) return;
      final width = MediaQuery.sizeOf(context).width - 32;
      final source = (_batches[_batch]['paragraphs'] as List)
          .cast<String>()
          .join('\n\n');
      // Alternate ordering across runs; this is a demo, not a statistical benchmark.
      final order = _native ? [false, true] : [true, false];
      for (final native in order) {
        final watch = Stopwatch()..start();
        MarklineDocument? document;
        if (native) {
          document = await widget.runtime.engine.build(
            source,
            config: widget.runtime.config(width),
          );
        } else {
          final painter = TextPainter(
            text: TextSpan(text: source, style: _style),
            textDirection: TextDirection.ltr,
          )..layout(maxWidth: width);
          painter.dispose();
        }
        final prepare = watch.elapsedMicroseconds / 1000;
        if (!mounted || token != _generation) {
          document?.dispose();
          return;
        }
        final old = _document;
        _ready = native ? Completer<void>() : null;
        _paint = Completer<double>();
        final refresh = Stopwatch()..start();
        setState(() {
          _document = document;
          _native = native;
          _source = source;
        });
        old?.dispose();
        if (_ready != null)
          await _ready!.future.timeout(const Duration(seconds: 40));
        final paint = await _paint!.future.timeout(const Duration(seconds: 40));
        await WidgetsBinding.instance.endOfFrame;
        if (!mounted || token != _generation) return;
        setState(
          () => _results.add(
            '${native ? 'Markline' : 'Flutter Text'}\n全文排版 ${prepare.toStringAsFixed(2)} ms · 可见 CPU 绘制 ${paint.toStringAsFixed(2)} ms\n挂载→帧结束代理 ${(refresh.elapsedMicroseconds / 1000).toStringAsFixed(2)} ms',
          ),
        );
      }
      setState(() => _status = '已完成（单次观察，建议重复多轮）');
    } catch (error) {
      if (mounted && token == _generation) setState(() => _status = '$error');
    } finally {
      if (mounted && token == _generation) setState(() => _running = false);
    }
  }

  @override
  Widget build(BuildContext context) => Scaffold(
    appBar: AppBar(title: const Text('文字性能对比（三个口径）')),
    body: Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              DropdownButton<int>(
                value: _batch,
                isExpanded: true,
                items: List.generate(
                  _batches.length,
                  (i) => DropdownMenuItem(
                    value: i,
                    child: Text(_batches[i]['title'] as String),
                  ),
                ),
                onChanged: _running
                    ? null
                    : (value) => setState(() => _batch = value!),
              ),
              FilledButton(
                onPressed: _running ? null : _run,
                child: const Text('开始对比'),
              ),
              Text(_status),
              const Text(
                '全文排版：Markline C++ build 与 Flutter TextPainter.layout；不含字体预热。CPU 绘制：可见子树 paint 的宿主耗时。帧结束仅为代理，非 GPU 完成或实际显示。UIKit / YYText 不适用于此平台。',
                style: TextStyle(fontSize: 11),
              ),
              for (final result in _results)
                Padding(
                  padding: const EdgeInsets.only(top: 8),
                  child: Text(result, style: const TextStyle(fontSize: 12)),
                ),
            ],
          ),
        ),
        Expanded(
          child: ClipRect(
            child: SingleChildScrollView(
              padding: const EdgeInsets.symmetric(horizontal: 16),
              child: _PaintProbe(
                onPaint: (ms) {
                  if (_paint != null &&
                      !_paint!.isCompleted &&
                      (!_native || (_ready?.isCompleted ?? false)))
                    _paint!.complete(ms);
                },
                child: _document != null && _native
                    ? MarklineView(
                        document: _document!,
                        onSearchResults: (_) {
                          if (_ready != null && !_ready!.isCompleted)
                            _ready!.complete();
                        },
                        onError: (error, _) {
                          if (_ready != null && !_ready!.isCompleted)
                            _ready!.completeError(error);
                        },
                      )
                    : Text(_source, style: _style),
              ),
            ),
          ),
        ),
      ],
    ),
  );
  @override
  void dispose() {
    _generation++;
    _document?.dispose();
    super.dispose();
  }
}

class _PaintProbe extends SingleChildRenderObjectWidget {
  const _PaintProbe({required this.onPaint, required super.child});
  final ValueChanged<double> onPaint;
  @override
  RenderObject createRenderObject(BuildContext context) => _Probe(onPaint);
  @override
  void updateRenderObject(BuildContext context, _Probe renderObject) {
    renderObject.onPaint = onPaint;
    renderObject.markNeedsPaint();
  }
}

class _Probe extends RenderProxyBox {
  _Probe(this.onPaint);
  ValueChanged<double> onPaint;
  @override
  void paint(PaintingContext context, Offset offset) {
    final watch = Stopwatch()..start();
    super.paint(context, offset);
    onPaint(watch.elapsedMicroseconds / 1000);
  }
}
