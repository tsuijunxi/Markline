//
//  native_bindings.dart
//  Markline
//
//  Created on 12/19/2026.
//

part of '../markline.dart';

final class _NativeEngine extends Opaque {}

final class _NativeDocument extends Opaque {}

final class _NativeStream extends Opaque {}

final class _NativeFont extends Struct {
  external Pointer<Utf8> family;
  external Pointer<Uint8> data;
  @UintPtr()
  external int size;
  @Uint32()
  external int faceIndex;
  @Int32()
  external int style;
}

final class _NativeOptions extends Struct {
  @Double()
  external double width;
  @Double()
  external double fontSize;
  @Double()
  external double lineHeightMultiple;
  external Pointer<Utf8> fontFamily;
  @Int32()
  external int fontStyle;
  @Int32()
  external int rightToLeft;
  @Int32()
  external int enableMath;
}

final class _NativeSize extends Struct {
  @Double()
  external double width;
  @Double()
  external double height;
}

final class _NativeUpdate extends Struct {
  @Uint64()
  external int revision;
  @Int32()
  external int finalUpdate;
  external Pointer<_NativeDocument> document;
}

final class _NativePaintList extends Opaque {}

final class _NativePathCommand extends Struct {
  @Double()
  external double x1;
  @Double()
  external double y1;
  @Double()
  external double x2;
  @Double()
  external double y2;
  @Double()
  external double x3;
  @Double()
  external double y3;
  @Uint32()
  external int verb;
}

final class _NativePaintItem extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double originX;
  @Double()
  external double originY;
  @Double()
  external double scaleX;
  @Double()
  external double scaleY;
  @Double()
  external double skewX;
  @Double()
  external double radiusX;
  @Double()
  external double radiusY;
  @Double()
  external double strokeWidth;
  @Uint32()
  external int kind;
  @Uint32()
  external int argb;
  @Uint32()
  external int resourceIndex;
}

final class _NativeResource extends Struct {
  external Pointer<_NativePathCommand> commands;
  @UintPtr()
  external int commandCount;
  external Pointer<Uint8> png;
  @UintPtr()
  external int pngSize;
}

final class _NativeBlock extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double contentWidth;
  @Double()
  external double contentHeight;
  @Double()
  external double pinnedLeadingWidth;
  @Double()
  external double headerHeight;
  @Double()
  external double offsetX;
  @Double()
  external double offsetY;
  external Pointer<Uint8> identifier;
  @UintPtr()
  external int identifierLength;
  external Pointer<Uint8> codeLanguage;
  @UintPtr()
  external int codeLanguageLength;
  external Pointer<Uint8> codeText;
  @UintPtr()
  external int codeTextLength;
  @Int32()
  external int kind;
  @Int32()
  external int showsCodeLanguage;
  @Int32()
  external int showsCodeCopyButton;
  @Int32()
  external int horizontallyScrollable;
}

final class _NativeAccessibilityNode extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  external Pointer<Uint8> label;
  @UintPtr()
  external int labelLength;
  external Pointer<Uint8> blockIdentifier;
  @UintPtr()
  external int blockIdentifierLength;
  @Int32()
  external int identifier;
  @Int32()
  external int role;
  @Int32()
  external int headingLevel;
  @Int32()
  external int checked;
  external Pointer<Uint8> url;
  @UintPtr()
  external int urlLength;
}

final class _NativeImage extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
  external Pointer<Uint8> url;
  @UintPtr()
  external int urlLength;
  external Pointer<Uint8> label;
  @UintPtr()
  external int labelLength;
  external Pointer<Uint8> blockIdentifier;
  @UintPtr()
  external int blockIdentifierLength;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
}

// Keep all ABI declarations here. No object hash codes or global Dart handle map.
final class _Bindings {
  _Bindings._(this.path)
    : library = path == '@process'
          ? DynamicLibrary.process()
          : DynamicLibrary.open(path) {
    final version = library.lookupFunction<Uint32 Function(), int Function()>(
      'markline_abi_version',
    )();
    if (version != 5) throw StateError('Unsupported Markline ABI: $version');
  }

  static final _loaded = <String, _Bindings>{};
  static _Bindings open(String? path) {
    final resolved =
        path ??
        (Platform.isIOS
            ? '@process'
            : Platform.isWindows
            ? 'markline_ffi.dll'
            : Platform.isMacOS
            ? 'libmarkline_ffi.dylib'
            : 'libmarkline_ffi.so');
    return _loaded.putIfAbsent(resolved, () => _Bindings._(resolved));
  }

  late final preparePlayback = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeDocument>),
        int Function(Pointer<_NativeDocument>)
      >('markline_document_prepare_playback');
  late final playbackFrame = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Double,
          Int32,
          Int32,
          Pointer<Pointer<_NativePlaybackFrame>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          double,
          int,
          int,
          Pointer<Pointer<_NativePlaybackFrame>>,
        )
      >('markline_document_playback_frame');
  late final playbackFrameView = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativePlaybackFrame>,
          Pointer<_NativePlaybackFrameView>,
        ),
        int Function(
          Pointer<_NativePlaybackFrame>,
          Pointer<_NativePlaybackFrameView>,
        )
      >('markline_playback_frame_view');
  late final releasePlaybackFrame = library
      .lookupFunction<
        Void Function(Pointer<_NativePlaybackFrame>),
        void Function(Pointer<_NativePlaybackFrame>)
      >('markline_playback_frame_release');
  late final advancePlayback = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Double,
          Double,
          Pointer<_NativePlaybackViewport>,
          UintPtr,
          Pointer<Double>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          double,
          double,
          Pointer<_NativePlaybackViewport>,
          int,
          Pointer<Double>,
        )
      >('markline_document_advance_playback');
  late final sourceExtends = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          Pointer<Int32>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          Pointer<Int32>,
        )
      >('markline_document_source_extends');
  late final createPaintList = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Int32,
          Int32,
          Int32,
          Uint32,
          Pointer<Pointer<_NativePaintList>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          int,
          int,
          int,
          Pointer<Pointer<_NativePaintList>>,
        )
      >('markline_document_create_paint_list');
  late final paintListRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativePaintList>),
        void Function(Pointer<_NativePaintList>)
      >('markline_paint_list_release');
  late final paintListItems = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativePaintList>,
          Pointer<Pointer<_NativePaintItem>>,
          Pointer<UintPtr>,
          Pointer<UintPtr>,
        ),
        int Function(
          Pointer<_NativePaintList>,
          Pointer<Pointer<_NativePaintItem>>,
          Pointer<UintPtr>,
          Pointer<UintPtr>,
        )
      >('markline_paint_list_items');
  late final paintListResource = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativePaintList>,
          UintPtr,
          Pointer<_NativeResource>,
        ),
        int Function(Pointer<_NativePaintList>, int, Pointer<_NativeResource>)
      >('markline_paint_list_resource');
  late final blockCount = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeDocument>, Pointer<UintPtr>),
        int Function(Pointer<_NativeDocument>, Pointer<UintPtr>)
      >('markline_document_block_count');
  late final block = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<_NativeBlock>,
        ),
        int Function(Pointer<_NativeDocument>, int, Pointer<_NativeBlock>)
      >('markline_document_block');

  final String path;
  final DynamicLibrary library;
  late final engineCreate = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeFont>,
          UintPtr,
          Pointer<Pointer<_NativeEngine>>,
        ),
        int Function(Pointer<_NativeFont>, int, Pointer<Pointer<_NativeEngine>>)
      >('markline_engine_create');
  late final engineRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeEngine>),
        void Function(Pointer<_NativeEngine>)
      >('markline_engine_release');
  late final engineFinalizer = NativeFinalizer(
    library.lookup<NativeFunction<Void Function(Pointer<Void>)>>(
      'markline_engine_release',
    ),
  );
  late final optionsInit = library
      .lookupFunction<
        Void Function(Pointer<_NativeOptions>),
        void Function(Pointer<_NativeOptions>)
      >('markline_options_init');
  late final build = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<Uint8>,
          UintPtr,
          Pointer<Pointer<_NativeDocument>>,
        ),
        int Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<Uint8>,
          int,
          Pointer<Pointer<_NativeDocument>>,
        )
      >('markline_document_build');
  late final documentRetain = library
      .lookupFunction<
        Pointer<_NativeDocument> Function(Pointer<_NativeDocument>),
        Pointer<_NativeDocument> Function(Pointer<_NativeDocument>)
      >('markline_document_retain');
  late final documentRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeDocument>),
        void Function(Pointer<_NativeDocument>)
      >('markline_document_release');
  late final documentFinalizer = NativeFinalizer(
    library.lookup<NativeFunction<Void Function(Pointer<Void>)>>(
      'markline_document_release',
    ),
  );
  late final documentSize = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeDocument>, Pointer<_NativeSize>),
        int Function(Pointer<_NativeDocument>, Pointer<_NativeSize>)
      >('markline_document_size');
  late final accessibilityCount = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeDocument>, Pointer<UintPtr>),
        int Function(Pointer<_NativeDocument>, Pointer<UintPtr>)
      >('markline_document_accessibility_count');
  late final accessibilityNode = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<_NativeAccessibilityNode>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          Pointer<_NativeAccessibilityNode>,
        )
      >('markline_document_accessibility_node');
  late final hitLink = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Double,
          Double,
          Pointer<Int32>,
        ),
        int Function(Pointer<_NativeDocument>, double, double, Pointer<Int32>)
      >('markline_document_hit_link');
  late final headingCount = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeDocument>, Pointer<UintPtr>),
        int Function(Pointer<_NativeDocument>, Pointer<UintPtr>)
      >('markline_document_heading_count');
  late final heading = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<_NativeHeading>,
        ),
        int Function(Pointer<_NativeDocument>, int, Pointer<_NativeHeading>)
      >('markline_document_heading');
  late final findText = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<Uint8>,
          UintPtr,
          Int32,
          UintPtr,
          Pointer<Pointer<_NativeSearchResults>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<Uint8>,
          int,
          int,
          int,
          Pointer<Pointer<_NativeSearchResults>>,
        )
      >('markline_document_find_text');
  late final searchRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeSearchResults>),
        void Function(Pointer<_NativeSearchResults>)
      >('markline_search_results_release');
  late final searchCount = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeSearchResults>, Pointer<UintPtr>),
        int Function(Pointer<_NativeSearchResults>, Pointer<UintPtr>)
      >('markline_search_results_count');
  late final searchMatch = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeSearchResults>,
          UintPtr,
          Pointer<_NativeSearchMatch>,
        ),
        int Function(
          Pointer<_NativeSearchResults>,
          int,
          Pointer<_NativeSearchMatch>,
        )
      >('markline_search_result');
  late final searchFragment = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeSearchResults>,
          UintPtr,
          UintPtr,
          Pointer<_NativeTextFragment>,
        ),
        int Function(
          Pointer<_NativeSearchResults>,
          int,
          int,
          Pointer<_NativeTextFragment>,
        )
      >('markline_search_result_fragment');
  late final imageCount = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeDocument>, Pointer<UintPtr>),
        int Function(Pointer<_NativeDocument>, Pointer<UintPtr>)
      >('markline_document_image_count');
  late final image = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<_NativeImage>,
        ),
        int Function(Pointer<_NativeDocument>, int, Pointer<_NativeImage>)
      >('markline_document_image');
  late final publishImageSize = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          UintPtr,
          Double,
          Double,
          Pointer<Int32>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          double,
          double,
          Pointer<Int32>,
        )
      >('markline_document_publish_image_size');
  late final rebuildResources = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<Pointer<_NativeDocument>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<Pointer<_NativeDocument>>,
        )
      >('markline_document_rebuild_resources');
  late final select = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Double,
          Double,
          Double,
          Double,
          Int32,
          Int32,
          Pointer<Pointer<_NativeSelection>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          double,
          double,
          double,
          double,
          int,
          int,
          Pointer<Pointer<_NativeSelection>>,
        )
      >('markline_document_select');
  late final selectionView = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeSelection>,
          Pointer<_NativeSelectionView>,
        ),
        int Function(Pointer<_NativeSelection>, Pointer<_NativeSelectionView>)
      >('markline_selection_view');
  late final selectionFragment = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeSelection>,
          UintPtr,
          Pointer<_NativeTextFragment>,
        ),
        int Function(
          Pointer<_NativeSelection>,
          int,
          Pointer<_NativeTextFragment>,
        )
      >('markline_selection_fragment');
  late final selectionRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeSelection>),
        void Function(Pointer<_NativeSelection>)
      >('markline_selection_release');

  late final copyText = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Int32,
          Pointer<Uint8>,
          UintPtr,
          Pointer<UintPtr>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          Pointer<Uint8>,
          int,
          Pointer<UintPtr>,
        )
      >('markline_document_copy_text');
  late final streamCreate = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<Pointer<_NativeStream>>,
        ),
        int Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<Pointer<_NativeStream>>,
        )
      >('markline_stream_create');
  late final streamAppend = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeStream>,
          Pointer<Uint8>,
          UintPtr,
          Pointer<_NativeUpdate>,
        ),
        int Function(
          Pointer<_NativeStream>,
          Pointer<Uint8>,
          int,
          Pointer<_NativeUpdate>,
        )
      >('markline_stream_append');
  late final streamReplace = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeStream>,
          Pointer<Uint8>,
          UintPtr,
          Pointer<_NativeUpdate>,
        ),
        int Function(
          Pointer<_NativeStream>,
          Pointer<Uint8>,
          int,
          Pointer<_NativeUpdate>,
        )
      >('markline_stream_replace');
  late final streamFinish = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeStream>, Pointer<_NativeUpdate>),
        int Function(Pointer<_NativeStream>, Pointer<_NativeUpdate>)
      >('markline_stream_finish');
  late final streamRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeStream>),
        void Function(Pointer<_NativeStream>)
      >('markline_stream_release');
  late final streamFinalizer = NativeFinalizer(
    library.lookup<NativeFunction<Void Function(Pointer<Void>)>>(
      'markline_stream_release',
    ),
  );
}

void _check(int status, String operation) {
  if (status != 0) throw MarklineException(status, operation);
}

T _withOptions<T>(
  _Bindings api,
  MarklineConfig config,
  T Function(Pointer<_NativeOptions>) action,
) {
  final options = calloc<_NativeOptions>();
  Pointer<Utf8> family = nullptr;
  try {
    api.optionsInit(options);
    if (config.fontFamily != null) {
      if (config.fontFamily!.contains('\u0000')) {
        throw ArgumentError.value(config.fontFamily, 'fontFamily');
      }
      family = config.fontFamily!.toNativeUtf8();
    }
    options.ref
      ..width = config.width
      ..fontSize = config.fontSize
      ..lineHeightMultiple = config.lineHeightMultiple
      ..fontFamily = family
      ..fontStyle = config.fontStyle
      ..rightToLeft = config.rightToLeft ? 1 : 0
      ..enableMath = config.enableMath ? 1 : 0;
    return action(options);
  } finally {
    calloc.free(family);
    calloc.free(options);
  }
}

T _withUtf8<T>(String source, T Function(Pointer<Uint8>, int) action) {
  final bytes = utf8.encode(source);
  final data = calloc<Uint8>(bytes.length + 1);
  try {
    data.asTypedList(bytes.length).setAll(0, bytes);
    return action(data, bytes.length);
  } finally {
    calloc.free(data);
  }
}

int _createNative(String path, List<MarklineFontAsset> fonts) {
  final api = _Bindings.open(path);
  final sources = calloc<_NativeFont>(fonts.length);
  final result = calloc<Pointer<_NativeEngine>>();
  try {
    for (var i = 0; i < fonts.length; i++) {
      final font = fonts[i];
      if (font.family.isEmpty || font.family.contains('\u0000')) {
        throw ArgumentError.value(font.family, 'family');
      }
      sources[i]
        ..family = font.family.toNativeUtf8()
        ..data = calloc<Uint8>(font.data.length + 1)
        ..size = font.data.length
        ..faceIndex = font.faceIndex
        ..style = font.style;
      sources[i].data.asTypedList(font.data.length).setAll(0, font.data);
    }
    _check(api.engineCreate(sources, fonts.length, result), 'engineCreate');
    return result.value.address;
  } finally {
    for (var i = 0; i < fonts.length; i++) {
      calloc.free(sources[i].family);
      calloc.free(sources[i].data);
    }
    calloc.free(sources);
    calloc.free(result);
  }
}

int _buildNative(
  String path,
  int engine,
  MarklineConfig config,
  String source,
) {
  final api = _Bindings.open(path);
  final result = calloc<Pointer<_NativeDocument>>();
  try {
    return _withOptions(
      api,
      config,
      (options) => _withUtf8(source, (data, length) {
        _check(
          api.build(Pointer.fromAddress(engine), options, data, length, result),
          'build',
        );
        return result.value.address;
      }),
    );
  } finally {
    calloc.free(result);
  }
}

int _rebuildResourcesNative(String path, int address) {
  final api = _Bindings.open(path);
  final result = calloc<Pointer<_NativeDocument>>();
  try {
    _check(
      api.rebuildResources(Pointer.fromAddress(address), result),
      'rebuildResources',
    );
    return result.value.address;
  } finally {
    calloc.free(result);
  }
}

Future<int> _rebuildResourcesWorker(String path, int address) =>
    Isolate.run(() => _rebuildResourcesNative(path, address));

int _createStreamNative(String path, int engine, MarklineConfig config) {
  final api = _Bindings.open(path);
  final result = calloc<Pointer<_NativeStream>>();
  try {
    return _withOptions(api, config, (options) {
      _check(
        api.streamCreate(Pointer.fromAddress(engine), options, result),
        'streamCreate',
      );
      return result.value.address;
    });
  } finally {
    calloc.free(result);
  }
}

(int, bool, int) _updateNative(
  String path,
  int stream,
  int kind,
  String source,
) {
  final api = _Bindings.open(path);
  final result = calloc<_NativeUpdate>();
  try {
    if (kind == 2) {
      _check(
        api.streamFinish(Pointer.fromAddress(stream), result),
        'streamFinish',
      );
    } else {
      _withUtf8(source, (bytes, length) {
        final status = kind == 0
            ? api.streamAppend(
                Pointer.fromAddress(stream),
                bytes,
                length,
                result,
              )
            : api.streamReplace(
                Pointer.fromAddress(stream),
                bytes,
                length,
                result,
              );
        _check(status, kind == 0 ? 'streamAppend' : 'streamReplace');
      });
    }
    return (
      result.ref.revision,
      result.ref.finalUpdate != 0,
      result.ref.document.address,
    );
  } finally {
    calloc.free(result);
  }
}

// Keep worker closures separate from resource-owning objects. Only source/config
// values and an explicitly retained native address cross the isolate boundary.
Future<int> _createWorker(String path, List<MarklineFontAsset> fonts) =>
    Isolate.run(() => _createNative(path, fonts));
Future<int> _buildWorker(
  String path,
  int engine,
  MarklineConfig config,
  String source,
) => Isolate.run(() => _buildNative(path, engine, config, source));
Future<int> _streamWorker(String path, int engine, MarklineConfig config) =>
    Isolate.run(() => _createStreamNative(path, engine, config));
Future<(int, bool, int)> _updateWorker(
  String path,
  int stream,
  int kind,
  String source,
) => Isolate.run(() => _updateNative(path, stream, kind, source));
