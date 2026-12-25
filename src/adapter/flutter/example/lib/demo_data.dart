import 'custom_elements.dart';
import 'dart:convert';
import 'dart:io';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:markline/markline.dart';

class DemoEntry {
  const DemoEntry(this.id, this.title);
  final String id, title;
}

/// Demo data is exported from the native iOS resources by sync_portable_demos.py.
class DemoRuntime {
  DemoRuntime(this.catalog, this.engine, this.fonts);
  final Map<String, dynamic> catalog;
  final MarklineEngine engine;
  final List<MarklineFontAsset> fonts;
  Future<void>? _registeredFonts;

  String get fontFamily => fonts.isEmpty ? 'System' : fonts.first.family;

  static Future<DemoRuntime> load({bool bundledFonts = false}) async {
    final catalog =
        jsonDecode(await rootBundle.loadString('assets/demo/catalog.json'))
            as Map<String, dynamic>;
    final fonts = <MarklineFontAsset>[];
    final useSystem =
        !bundledFonts &&
        (Platform.isIOS || Platform.isAndroid || Platform.isMacOS);
    if (!useSystem) {
      final manifest =
          jsonDecode(
                await rootBundle.loadString('assets/demo/fonts/fonts.json'),
              )
              as List;
      for (final record in manifest.cast<Map<String, dynamic>>()) {
        final bytes = await rootBundle.load(
          'assets/demo/fonts/${record['file']}',
        );
        fonts.add(
          MarklineFontAsset(
            record['family'] as String,
            Uint8List.sublistView(bytes),
            faceIndex: record['faceIndex'] as int? ?? 0,
            style: record['style'] as int? ?? 0,
          ),
        );
      }
    }
    const path = String.fromEnvironment('MARKLINE_LIBRARY');
    final libraryPath = path.isEmpty ? null : path;
    final engine = useSystem
        ? await MarklineEngine.createSystemFonts(libraryPath: libraryPath)
        : await MarklineEngine.create(fonts: fonts, libraryPath: libraryPath);
    final licenses = await Future.wait(
      [
        'NOTICE.txt',
        'OFL-1.1.txt',
        'APACHE-2.0.txt',
      ].map((name) => rootBundle.loadString('assets/demo/fonts/$name')),
    );
    LicenseRegistry.addLicense(() async* {
      yield LicenseEntryWithLineBreaks([
        'Markline Demo fonts',
      ], licenses.join('\n\n'));
    });
    return DemoRuntime(catalog, engine, fonts);
  }

  List<DemoEntry> get entries => (catalog['entries'] as List)
      .map(
        (entry) => DemoEntry(entry['id'] as String, entry['title'] as String),
      )
      .toList();
  List<String> sources(String id) => switch (id) {
    'extended' || 'production' => (catalog[id] as List).cast<String>(),
    'large' || 'stream' || 'profile' => [catalog[id] as String],
    _ => [],
  };
  List<Map<String, dynamic>> get turns =>
      ((catalog['chat'] as Map)['turns'] as List).cast<Map<String, dynamic>>();
  int get chatInterval => (catalog['chat'] as Map)['intervalMillis'] as int;
  List<int> get chatChunks =>
      ((catalog['chat'] as Map)['chunkSizes'] as List).cast<int>();
  String cardSource(bool expanded) {
    final card = catalog['card'] as Map;
    return (card['template'] as String).replaceAll(
      '{{extra}}',
      expanded ? card['extra'] as String : '',
    );
  }

  MarklineCustomElementRegistration card(
    bool expanded,
    MarklineCustomElementViewFactory factory,
  ) {
    final source = cardSource(expanded);
    const opening = '<markdown id="description">';
    final start = source.indexOf(opening) + opening.length;
    final end = source.indexOf('</markdown>', start);
    return demoCardElement(
      source.substring(start, end),
      'description',
      const MarklineInsets(top: 156, left: 16, bottom: 76, right: 16),
      factory,
    );
  }

  MarklineConfig config(
    double width, {
    bool dark = false,
    bool cardMode = false,
    bool expanded = false,
    MarklineCustomElementViewFactory? cardBuilder,
  }) => MarklineConfig(
    width: width,
    fontFamily: fontFamily,
    fontSize: 16,
    foregroundColor: dark ? const Color(0xffe5e7eb) : const Color(0xff1f2937),
    customElements: [
      demoBadgeElement(
        'stream-badge',
        const MarklineCustomElementSize(104, 18, 6),
        badge,
      ),
      demoBadgeElement(
        'chat-status',
        const MarklineCustomElementSize(90, 18, 6),
        badge,
      ),
      if (cardMode) card(expanded, cardBuilder!),
    ],
    layoutStyle: MarklineLayoutStyle(
      codeLanguage: true,
      codeCopyButton: true,
      codeBackgroundColor: dark
          ? const Color(0xff202733)
          : const Color(0xfff3f4f6),
      codePlainColor: dark ? const Color(0xffe5e7eb) : const Color(0xff1f2937),
      tableBackgroundColor: dark
          ? const Color(0xff111827)
          : const Color(0xffffffff),
      tableHeaderBackgroundColor: dark
          ? const Color(0xff273142)
          : const Color(0xfff3f4f6),
      quoteForegroundColor: dark
          ? const Color(0xffaab4c4)
          : const Color(0xff64748b),
    ),
  );
  ImageProvider<Object> image(MarklineImage info) {
    for (final row
        in (catalog['cardImages'] as List).cast<Map<String, dynamic>>()) {
      if (row['source'] == info.url)
        return AssetImage('assets/demo/card_${row['name']}.jpg');
    }
    final uri = Uri.parse(info.url);
    if (uri.scheme.isEmpty) return AssetImage(info.url);
    if (uri.scheme == 'http' || uri.scheme == 'https') {
      return NetworkImage(info.url);
    }
    throw UnsupportedError('Supply an image provider for ${uri.scheme} images');
  }

  Widget badge(BuildContext context, MarklineCustomElementHost view) =>
      DecoratedBox(
        decoration: BoxDecoration(
          color: const Color(0xffd9f3e8),
          borderRadius: BorderRadius.circular(4),
        ),
        child: Center(
          child: Text(
            view.request.attributes['content'] ?? '原生状态标签',
            style: const TextStyle(fontSize: 13, color: Color(0xff14634d)),
          ),
        ),
      );
  Future<void> registerFlutterFonts() => _registeredFonts ??= () async {
    for (final font in fonts) {
      final loader = FontLoader(font.family)
        ..addFont(Future.value(ByteData.sublistView(font.data)));
      await loader.load();
    }
  }();
}
