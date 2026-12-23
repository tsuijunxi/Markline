import 'package:flutter/foundation.dart';
import 'adapter_validation.dart';
// Keep compatibility with Flutter releases before Material moved packages.
// ignore: deprecated_member_use
import 'package:flutter/material.dart';
import 'demo_data.dart';
import 'demo_reader.dart';
import 'demo_chat.dart';
import 'demo_benchmark.dart';

class MarklineDemoApp extends StatelessWidget {
  const MarklineDemoApp({super.key});
  @override
  Widget build(BuildContext context) => MaterialApp(
    title: 'Markline Demo',
    theme: ThemeData(colorSchemeSeed: const Color(0xff2563eb)),
    darkTheme: ThemeData(
      brightness: Brightness.dark,
      colorSchemeSeed: const Color(0xff2563eb),
    ),
    home: const DemoHomePage(),
  );
}

class DemoHomePage extends StatefulWidget {
  const DemoHomePage({super.key});
  @override
  State<DemoHomePage> createState() => _HomeState();
}

class _HomeState extends State<DemoHomePage> {
  late final Future<DemoRuntime> _loading = DemoRuntime.load().then((runtime) {
    if (_disposed) {
      runtime.engine.dispose();
      throw StateError('Demo closed');
    }
    _runtime = runtime;
    return runtime;
  });
  DemoRuntime? _runtime;
  bool _disposed = false;
  @override
  Widget build(BuildContext context) => Scaffold(
    appBar: AppBar(
      title: const Text('Markline Demo (Flutter)'),
      actions: [
        if (kDebugMode)
          IconButton(
            tooltip: '适配检查',
            icon: const Icon(Icons.science_outlined),
            onPressed: () => Navigator.of(context).push(
              MaterialPageRoute<void>(
                builder: (_) => Scaffold(
                  appBar: AppBar(title: const Text('适配检查')),
                  body: const NativeMarkdownExample(),
                ),
              ),
            ),
          ),
      ],
    ),
    body: FutureBuilder<DemoRuntime>(
      future: _loading,
      builder: (context, snapshot) {
        if (snapshot.hasError)
          return Center(child: SelectableText('初始化失败：${snapshot.error}'));
        final runtime = snapshot.data;
        if (runtime == null)
          return const Center(child: CircularProgressIndicator());
        return ListView(
          children: runtime.entries
              .map(
                (entry) => ListTile(
                  key: ValueKey('demo-${entry.id}'),
                  title: Text(entry.title),
                  trailing: const Icon(Icons.chevron_right),
                  onTap: () => Navigator.of(context).push(
                    MaterialPageRoute<void>(
                      builder: (_) => switch (entry.id) {
                        'chat' => DemoChatPage(runtime: runtime),
                        'benchmark' => DemoBenchmarkPage(runtime: runtime),
                        _ => DemoReaderPage(runtime: runtime, entry: entry),
                      },
                    ),
                  ),
                ),
              )
              .toList(),
        );
      },
    ),
  );
  @override
  void dispose() {
    _disposed = true;
    _runtime?.engine.dispose();
    super.dispose();
  }
}
