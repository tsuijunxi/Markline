import 'package:flutter/widgets.dart';
import 'demo_home.dart';
import 'adapter_validation.dart';

void main() => runApp(
  const String.fromEnvironment('MARKLINE_DEMO_ROUTE') == '/adapter-checks'
      ? WidgetsApp(
          color: const Color(0xffffffff),
          builder: (context, child) => DefaultTextStyle(
            style: const TextStyle(color: Color(0xff1f2937), fontSize: 16),
            child: child ?? const SizedBox.shrink(),
          ),
          onGenerateRoute: (settings) => PageRouteBuilder<void>(
            settings: settings,
            pageBuilder: (_, animation, secondaryAnimation) =>
                const NativeMarkdownExample(),
          ),
        )
      : const MarklineDemoApp(),
);
