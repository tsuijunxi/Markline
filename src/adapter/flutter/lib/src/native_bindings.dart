//
//  native_bindings.dart
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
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
  @Int32()
  external int alignment;
  external Pointer<Void> customElements;
  @UintPtr()
  external int customElementCount;
  @Uint32()
  external int foreground;
  @Uint32()
  external int background;
  @Uint32()
  external int appearanceMask;
  @Double()
  external double rasterScale;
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

final class _NativePaintCache extends Opaque {}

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
    if (version != 9) throw StateError('Unsupported Markline ABI: $version');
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
  // ABI 9 libraries built before incremental recording remain usable.
  late final hasPaintCache = library.providesSymbol(
    'markline_paint_cache_create',
  );
  late final createPaintCache = library
      .lookupFunction<
        Pointer<_NativePaintCache> Function(),
        Pointer<_NativePaintCache> Function()
      >('markline_paint_cache_create');
  late final releasePaintCache = library
      .lookupFunction<
        Void Function(Pointer<_NativePaintCache>),
        void Function(Pointer<_NativePaintCache>)
      >('markline_paint_cache_release');
  late final hasBlockBatch = library.providesSymbol(
    'markline_document_block_batch',
  );
  late final blockBatch = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<_NativeBlock>,
          Pointer<Uint32>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          int,
          Pointer<_NativeBlock>,
          Pointer<Uint32>,
        )
      >('markline_document_block_batch');
  late final reusableBlock = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<Uint32>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          int,
          Pointer<Uint32>,
        )
      >('markline_document_reusable_block');
  late final hasCarryBlocks = library.providesSymbol(
    'markline_paint_cache_carry_blocks',
  );
  late final carryBlocks = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativePaintCache>,
          Pointer<_NativePaintCache>,
          Pointer<Uint32>,
          UintPtr,
          Pointer<Pointer<Uint32>>,
          Pointer<UintPtr>,
        ),
        int Function(
          Pointer<_NativePaintCache>,
          Pointer<_NativePaintCache>,
          Pointer<Uint32>,
          int,
          Pointer<Pointer<Uint32>>,
          Pointer<UintPtr>,
        )
      >('markline_paint_cache_carry_blocks');
  late final cachedResource = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativePaintList>,
          UintPtr,
          Pointer<_NativeResource>,
          Pointer<Uint32>,
        ),
        int Function(
          Pointer<_NativePaintList>,
          int,
          Pointer<_NativeResource>,
          Pointer<Uint32>,
        )
      >('markline_paint_list_cached_resource');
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
  late final hasPaintPages =
      library.providesSymbol('markline_document_create_paint_pages') &&
      library.providesSymbol('markline_paint_pages_release');
  late final createPaintPages = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          Int32,
          Int32,
          Uint32,
          Pointer<_NativePaintCache>,
          Pointer<_NativePaintCache>,
          Pointer<Pointer<Void>>,
          Pointer<Pointer<Pointer<_NativePaintList>>>,
          Pointer<UintPtr>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeDocument>,
          int,
          int,
          int,
          Pointer<_NativePaintCache>,
          Pointer<_NativePaintCache>,
          Pointer<Pointer<Void>>,
          Pointer<Pointer<Pointer<_NativePaintList>>>,
          Pointer<UintPtr>,
        )
      >('markline_document_create_paint_pages');
  late final releasePaintPages = library
      .lookupFunction<
        Void Function(Pointer<Void>),
        void Function(Pointer<Void>)
      >('markline_paint_pages_release');
  late final createCachedPaintList = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Int32,
          Int32,
          Int32,
          Uint32,
          Pointer<_NativePaintCache>,
          Pointer<_NativePaintCache>,
          Pointer<Pointer<_NativePaintList>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          int,
          int,
          int,
          Pointer<_NativePaintCache>,
          Pointer<_NativePaintCache>,
          Pointer<Pointer<_NativePaintList>>,
        )
      >('markline_document_create_cached_paint_list');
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
  late final engineCreateSystem = library
      .lookupFunction<
        Int32 Function(Pointer<Pointer<_NativeEngine>>),
        int Function(Pointer<Pointer<_NativeEngine>>)
      >('markline_engine_create_system');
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
          Pointer<_NativeLayoutStyle>,
          Pointer<Uint8>,
          UintPtr,
          Pointer<Pointer<_NativeDocument>>,
        ),
        int Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<_NativeLayoutStyle>,
          Pointer<Uint8>,
          int,
          Pointer<Pointer<_NativeDocument>>,
        )
      >('markline_document_build_styled');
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
  // Publications can release Dart provider callbacks. A Dart finalizer runs on
  // the event loop; a native GC finalizer is a leaf callback and cannot reenter Dart.
  late final documentFinalizer = Finalizer<Pointer<Void>>(
    (pointer) => documentRelease(pointer.cast()),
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
  late final summary = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          UintPtr,
          Pointer<_NativeSummary>,
          Pointer<Uint8>,
          UintPtr,
          Pointer<UintPtr>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          Pointer<_NativeSummary>,
          Pointer<Uint8>,
          int,
          Pointer<UintPtr>,
        )
      >('markline_document_copy_summary');
  late final activate = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Double,
          Double,
          Int32,
          Int32,
          Pointer<Pointer<_NativeActivation>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          double,
          double,
          int,
          int,
          Pointer<Pointer<_NativeActivation>>,
        )
      >('markline_document_activate');
  late final activateReadingNode = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Int32,
          Pointer<Pointer<_NativeActivation>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          int,
          Pointer<Pointer<_NativeActivation>>,
        )
      >('markline_document_activate_reading_node');
  late final activationView = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeActivation>,
          Pointer<_NativeActivationView>,
        ),
        int Function(Pointer<_NativeActivation>, Pointer<_NativeActivationView>)
      >('markline_activation_view');
  late final completeActivation = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeActivation>,
          Int32,
          Pointer<_NativeActionDecision>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          Pointer<_NativeActivation>,
          int,
          Pointer<_NativeActionDecision>,
        )
      >('markline_document_complete_activation');
  late final activationRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeActivation>),
        void Function(Pointer<_NativeActivation>)
      >('markline_activation_release');
  late final activationFinalizer = NativeFinalizer(
    library.lookup<NativeFunction<Void Function(Pointer<Void>)>>(
      'markline_activation_release',
    ),
  );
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
  late final relayout = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeDocument>,
          Double,
          Pointer<Pointer<_NativeDocument>>,
        ),
        int Function(
          Pointer<_NativeDocument>,
          double,
          Pointer<Pointer<_NativeDocument>>,
        )
      >('markline_document_relayout');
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
  late final streamCreate = _createStreamBinding(
    'markline_stream_create_styled',
  );
  late final playbackStreamCreate =
      library.providesSymbol('markline_stream_create_playback')
      ? _createStreamBinding('markline_stream_create_playback')
      : streamCreate;
  _createStreamBinding(String symbol) =>
      library.lookupFunction<
        Int32 Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<_NativeLayoutStyle>,
          Pointer<Pointer<_NativeStream>>,
        ),
        int Function(
          Pointer<_NativeEngine>,
          Pointer<_NativeOptions>,
          Pointer<_NativeLayoutStyle>,
          Pointer<Pointer<_NativeStream>>,
        )
      >(symbol);
  late final streamUpdateCustomElements = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeStream>,
          Pointer<_ElementDefinition>,
          UintPtr,
          Pointer<_NativeUpdate>,
        ),
        int Function(
          Pointer<_NativeStream>,
          Pointer<_ElementDefinition>,
          int,
          Pointer<_NativeUpdate>,
        )
      >('markline_stream_update_custom_elements');
  late final streamConfigureScheduling = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeStream>, Int32, Uint32),
        int Function(Pointer<_NativeStream>, int, int)
      >('markline_stream_configure_scheduling');
  late final streamSubmit = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeStream>,
          Int32,
          Pointer<Uint8>,
          UintPtr,
          Pointer<Uint64>,
        ),
        int Function(
          Pointer<_NativeStream>,
          int,
          Pointer<Uint8>,
          int,
          Pointer<Uint64>,
        )
      >('markline_stream_submit');
  late final streamDecision = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeStream>, Pointer<Int32>, Pointer<Uint32>),
        int Function(Pointer<_NativeStream>, Pointer<Int32>, Pointer<Uint32>)
      >('markline_stream_next_build_decision');
  late final streamSetBuildDemand = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeStream>, Int32),
        int Function(Pointer<_NativeStream>, int)
      >('markline_stream_set_build_demand');
  late final streamRenderRevision = library
      .lookupFunction<
        Int32 Function(
          Pointer<_NativeStream>,
          Uint64,
          Pointer<_NativeUpdate>,
          Pointer<Int32>,
        ),
        int Function(
          Pointer<_NativeStream>,
          int,
          Pointer<_NativeUpdate>,
          Pointer<Int32>,
        )
      >('markline_stream_render_revision');
  late final streamIsPublishedRevision = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeStream>, Uint64, Pointer<Int32>),
        int Function(Pointer<_NativeStream>, int, Pointer<Int32>)
      >('markline_stream_is_published_revision');
  late final streamCancel = library
      .lookupFunction<
        Int32 Function(Pointer<_NativeStream>),
        int Function(Pointer<_NativeStream>)
      >('markline_stream_cancel');
  late final streamRelease = library
      .lookupFunction<
        Void Function(Pointer<_NativeStream>),
        void Function(Pointer<_NativeStream>)
      >('markline_stream_release');
  late final streamFinalizer = Finalizer<Pointer<Void>>(
    (pointer) => streamRelease(pointer.cast()),
  );
}

void _check(int status, String operation) {
  if (status != 0) throw MarklineException(status, operation);
}

T _withOptions<T>(
  _Bindings api,
  MarklineConfig config,
  T Function(Pointer<_NativeOptions>, Pointer<_NativeLayoutStyle>) action,
) {
  final options = calloc<_NativeOptions>();
  Pointer<_ElementDefinition> elements = nullptr;
  Pointer<_NativeLayoutStyle> style = nullptr;
  Pointer<Utf8> family = nullptr;
  try {
    api.optionsInit(options);
    options.ref
      ..foreground = config.foregroundColor?.toARGB32() ?? 0xff1f2937
      ..background = config.backgroundColor?.toARGB32() ?? 0
      ..appearanceMask =
          (config.foregroundColor == null ? 0 : 1) |
          (config.backgroundColor == null ? 0 : 2)
      ..rasterScale = config.rasterScale;
    if (config._nativeCustomElements.isNotEmpty)
      elements = calloc<_ElementDefinition>(
        config._nativeCustomElements.length,
      );
    for (var i = 0; i < config._nativeCustomElements.length; i++) {
      final definition = config._nativeCustomElements[i];
      final tag = definition.tag.toNativeUtf8();
      elements[i]
        ..kind = definition.kind
        ..structure = definition.structure
        ..flags = definition.flags
        ..handler = Pointer.fromAddress(definition.handler);
      elements[i].tag
        ..data = tag.cast()
        ..length = utf8.encode(definition.tag).length;
    }
    options.ref
      ..customElements = elements.cast()
      ..customElementCount = config._nativeCustomElements.length;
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
      ..enableMath = config.enableMath ? 1 : 0
      ..alignment = config.alignment.index;
    final configured = config.layoutStyle;
    if (configured != null) {
      style = calloc<_NativeLayoutStyle>();
      for (var i = 0; i < 6; i++)
        style.ref.headingFontScales[i] = configured.headingFontScales[i];
      style.ref
        ..headingSpacingBefore = configured.headingSpacingBefore
        ..headingSpacingAfter = configured.headingSpacingAfter
        ..paragraphSpacing = configured.paragraphSpacing
        ..codeFontScale = configured.codeFontScale
        ..codeLineNumbers = configured.codeLineNumbers ? 1 : 0
        ..codeLanguage = configured.codeLanguage ? 1 : 0
        ..codeCopyButton = configured.codeCopyButton ? 1 : 0
        ..codeWrapLines = configured.codeWrapLines ? 1 : 0;
      if (configured.tableBackgroundColor != null) {
        style.ref.colorMask |= 1 << 0;
        style.ref.colors[0] = configured.tableBackgroundColor!.toARGB32();
      }
      if (configured.tableHeaderBackgroundColor != null) {
        style.ref.colorMask |= 1 << 1;
        style.ref.colors[1] = configured.tableHeaderBackgroundColor!.toARGB32();
      }
      if (configured.tableBorderColor != null) {
        style.ref.colorMask |= 1 << 2;
        style.ref.colors[2] = configured.tableBorderColor!.toARGB32();
      }
      if (configured.quoteRuleColor != null) {
        style.ref.colorMask |= 1 << 3;
        style.ref.colors[3] = configured.quoteRuleColor!.toARGB32();
      }
      if (configured.quoteForegroundColor != null) {
        style.ref.colorMask |= 1 << 4;
        style.ref.colors[4] = configured.quoteForegroundColor!.toARGB32();
      }
      if (configured.codeBackgroundColor != null) {
        style.ref.colorMask |= 1 << 5;
        style.ref.colors[5] = configured.codeBackgroundColor!.toARGB32();
      }
      if (configured.linkColor != null) {
        style.ref.colorMask |= 1 << 6;
        style.ref.colors[6] = configured.linkColor!.toARGB32();
      }
      if (configured.underlineColor != null) {
        style.ref.colorMask |= 1 << 7;
        style.ref.colors[7] = configured.underlineColor!.toARGB32();
      }
      if (configured.strikeThroughColor != null) {
        style.ref.colorMask |= 1 << 8;
        style.ref.colors[8] = configured.strikeThroughColor!.toARGB32();
      }
      if (configured.codeLineNumberColor != null) {
        style.ref.colorMask |= 1 << 9;
        style.ref.colors[9] = configured.codeLineNumberColor!.toARGB32();
      }
      if (configured.codePlainColor != null) {
        style.ref.syntaxColorMask |= 1 << 0;
        style.ref.syntaxColors[0] = configured.codePlainColor!.toARGB32();
      }
      if (configured.codeKeywordColor != null) {
        style.ref.syntaxColorMask |= 1 << 1;
        style.ref.syntaxColors[1] = configured.codeKeywordColor!.toARGB32();
      }
      if (configured.codeStringColor != null) {
        style.ref.syntaxColorMask |= 1 << 2;
        style.ref.syntaxColors[2] = configured.codeStringColor!.toARGB32();
      }
      if (configured.codeCommentColor != null) {
        style.ref.syntaxColorMask |= 1 << 3;
        style.ref.syntaxColors[3] = configured.codeCommentColor!.toARGB32();
      }
      if (configured.codeNumberColor != null) {
        style.ref.syntaxColorMask |= 1 << 4;
        style.ref.syntaxColors[4] = configured.codeNumberColor!.toARGB32();
      }
      if (configured.codeOperatorColor != null) {
        style.ref.syntaxColorMask |= 1 << 5;
        style.ref.syntaxColors[5] = configured.codeOperatorColor!.toARGB32();
      }
      if (configured.codeTypeColor != null) {
        style.ref.syntaxColorMask |= 1 << 6;
        style.ref.syntaxColors[6] = configured.codeTypeColor!.toARGB32();
      }
      if (configured.codeFunctionColor != null) {
        style.ref.syntaxColorMask |= 1 << 7;
        style.ref.syntaxColors[7] = configured.codeFunctionColor!.toARGB32();
      }
      if (configured.codePropertyColor != null) {
        style.ref.syntaxColorMask |= 1 << 8;
        style.ref.syntaxColors[8] = configured.codePropertyColor!.toARGB32();
      }
      if (configured.codePreprocessorColor != null) {
        style.ref.syntaxColorMask |= 1 << 9;
        style.ref.syntaxColors[9] = configured.codePreprocessorColor!
            .toARGB32();
      }
      style.ref.tableBorderWidth = configured.tableBorderWidth;
      style.ref.quoteRuleWidth = configured.quoteRuleWidth;
      style.ref.listLeftPadding = configured.listLeftPadding;
      style.ref.underlineWidth = configured.underlineWidth;
      style.ref.underlineBottomPaddingFactor =
          configured.underlineBottomPaddingFactor;
      style.ref.strikeThroughWidth = configured.strikeThroughWidth;
      style.ref.tableCellInsets
        ..top = configured.tableCellInsets.top
        ..left = configured.tableCellInsets.left
        ..bottom = configured.tableCellInsets.bottom
        ..right = configured.tableCellInsets.right;
      style.ref.quoteContentInsets
        ..top = configured.quoteContentInsets.top
        ..left = configured.quoteContentInsets.left
        ..bottom = configured.quoteContentInsets.bottom
        ..right = configured.quoteContentInsets.right;
      style.ref.codeContentInsets
        ..top = configured.codeContentInsets.top
        ..left = configured.codeContentInsets.left
        ..bottom = configured.codeContentInsets.bottom
        ..right = configured.codeContentInsets.right;
    }
    return action(options, style);
  } finally {
    if (elements != nullptr) {
      for (var i = 0; i < config._nativeCustomElements.length; i++)
        calloc.free(elements[i].tag.data);
      calloc.free(elements);
    }
    calloc.free(family);
    calloc.free(options);
    calloc.free(style);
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

int _createSystemNative(String path) {
  final api = _Bindings.open(path);
  final result = calloc<Pointer<_NativeEngine>>();
  try {
    _check(api.engineCreateSystem(result), 'engineCreateSystem');
    return result.value.address;
  } finally {
    calloc.free(result);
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
      (options, style) => _withUtf8(source, (bytes, length) {
        _check(
          api.build(
            Pointer.fromAddress(engine),
            options,
            style,
            bytes,
            length,
            result,
          ),
          'build',
        );
        return result.value.address;
      }),
    );
  } finally {
    calloc.free(result);
  }
}

int _rebuildDocumentNative(String path, int address, double? width) {
  final api = _Bindings.open(path);
  final result = calloc<Pointer<_NativeDocument>>();
  try {
    _check(
      width == null
          ? api.rebuildResources(Pointer.fromAddress(address), result)
          : api.relayout(Pointer.fromAddress(address), width, result),
      width == null ? 'rebuildResources' : 'relayoutToWidth',
    );
    return result.value.address;
  } finally {
    calloc.free(result);
  }
}

Future<int> _rebuildDocumentWorker(String path, int address, [double? width]) =>
    Isolate.run(() => _rebuildDocumentNative(path, address, width));

int _createStreamNative(
  String path,
  int engine,
  MarklineConfig config,
  bool preparesPlayback,
) {
  final api = _Bindings.open(path);
  final result = calloc<Pointer<_NativeStream>>();
  try {
    return _withOptions(api, config, (options, style) {
      _check(
        (preparesPlayback ? api.playbackStreamCreate : api.streamCreate)(
          Pointer.fromAddress(engine),
          options,
          style,
          result,
        ),
        'streamCreate',
      );
      return result.value.address;
    });
  } finally {
    calloc.free(result);
  }
}

(int, bool, int) _updateCustomElementsNative(
  String path,
  int stream,
  MarklineConfig config,
) {
  final api = _Bindings.open(path);
  final result = calloc<_NativeUpdate>();
  try {
    _withOptions(api, config, (options, style) {
      _check(
        api.streamUpdateCustomElements(
          Pointer.fromAddress(stream),
          options.ref.customElements.cast(),
          options.ref.customElementCount,
          result,
        ),
        'streamUpdateCustomElements',
      );
    });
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
) => _withCustomElementHandlers(
  path,
  config,
  (prepared) => _buildPreparedWorker(path, engine, prepared, source),
);
Future<int> _buildPreparedWorker(
  String path,
  int engine,
  MarklineConfig config,
  String source,
) => Isolate.run(() => _buildNative(path, engine, config, source));
Future<int> _streamWorker(
  String path,
  int engine,
  MarklineConfig config,
  bool preparesPlayback,
) => _withCustomElementHandlers(
  path,
  config,
  (prepared) => _streamPreparedWorker(path, engine, prepared, preparesPlayback),
);
Future<int> _streamPreparedWorker(
  String path,
  int engine,
  MarklineConfig config,
  bool preparesPlayback,
) => Isolate.run(
  () => _createStreamNative(path, engine, config, preparesPlayback),
);
Future<(int, bool, int)> _updateCustomElementsWorker(
  String path,
  int stream,
  List<MarklineCustomElementRegistration> definitions,
) => _withCustomElementHandlers(
  path,
  MarklineConfig(width: 1, customElements: definitions),
  (prepared) => _updateCustomElementsPreparedWorker(path, stream, prepared),
);
Future<(int, bool, int)> _updateCustomElementsPreparedWorker(
  String path,
  int stream,
  MarklineConfig prepared,
) => Isolate.run(() => _updateCustomElementsNative(path, stream, prepared));

int _submitStreamNative(String path, int stream, int kind, String source) {
  final api = _Bindings.open(path);
  final revision = calloc<Uint64>();
  try {
    _withUtf8(source, (bytes, length) {
      _check(
        api.streamSubmit(
          Pointer.fromAddress(stream),
          kind,
          bytes,
          length,
          revision,
        ),
        'streamSubmit',
      );
    });
    return revision.value;
  } finally {
    calloc.free(revision);
  }
}

(int, bool, int, int) _renderStreamNative(
  String path,
  int stream,
  int revision,
) {
  final api = _Bindings.open(path);
  final result = calloc<_NativeUpdate>();
  final status = calloc<Int32>();
  try {
    _check(
      api.streamRenderRevision(
        Pointer.fromAddress(stream),
        revision,
        result,
        status,
      ),
      'streamRenderRevision',
    );
    return (
      result.ref.revision,
      result.ref.finalUpdate != 0,
      result.ref.document.address,
      status.value,
    );
  } finally {
    calloc.free(result);
    calloc.free(status);
  }
}

(int, int) _streamDecisionNative(_Bindings api, Pointer<_NativeStream> stream) {
  final kind = calloc<Int32>();
  final delay = calloc<Uint32>();
  try {
    _check(api.streamDecision(stream, kind, delay), 'streamDecision');
    return (kind.value, delay.value);
  } finally {
    calloc.free(kind);
    calloc.free(delay);
  }
}

bool _streamPublishedNative(
  _Bindings api,
  Pointer<_NativeStream> stream,
  int revision,
) {
  final published = calloc<Int32>();
  try {
    _check(
      api.streamIsPublishedRevision(stream, revision, published),
      'streamIsPublishedRevision',
    );
    return published.value != 0;
  } finally {
    calloc.free(published);
  }
}

// One reusable isolate per calling isolate, with no queue. Each request is
// a synchronous FFI operation captured by a top-level wrapper using only
// strings, numbers and booleans. Ownership stays with the awaiting caller.
final _publicationWorker = _PublicationWorker();

enum _WorkerSignal { idle, exited }

final class _PublicationWorker {
  SendPort? _requests;
  RawReceivePort? _replies;
  Completer<Object>? _pending;

  static void _serve((SendPort, Object Function()) start) {
    final (replies, first) = start;
    final requests = RawReceivePort();
    Timer? idle;
    void execute(Object Function() task) {
      idle?.cancel();
      try {
        replies.send(task());
      } catch (error, stack) {
        replies.send((error, stack));
      }
      idle = Timer(const Duration(seconds: 1), () {
        // No task can run between closing this port and announcing idle.
        requests.close();
        replies.send(_WorkerSignal.idle);
      });
    }

    requests.handler = execute;
    replies.send(requests.sendPort);
    execute(first);
  }

  void _close() {
    _replies?.close();
    _replies = null;
    _requests = null;
  }

  void _receive(dynamic message) {
    if (message is SendPort) {
      _requests = message;
      return;
    }
    // onExit sends null. Only an explicit idle notification permits retry:
    // an abnormal exit may have already modified the native stream.
    if (message == null || message == _WorkerSignal.idle) _close();
    final reply = _pending;
    if (reply != null && !reply.isCompleted) {
      reply.complete(message ?? _WorkerSignal.exited);
    }
  }

  Future<T> run<T extends Object>(T Function() task) async {
    // Allow input to advance while layout or painting is in flight. Never
    // make concurrent streams or a cancellation barrier wait in a queue.
    if (_pending != null) return Isolate.run(task);
    final reply = _pending = Completer<Object>();
    try {
      if (_requests == null) {
        final port = _replies = RawReceivePort(_receive);
        try {
          await Isolate.spawn(
            _serve,
            (port.sendPort, task),
            onExit: port.sendPort,
            debugName: 'MarklinePublication',
          );
        } catch (_) {
          _close();
          rethrow;
        }
      } else {
        _requests!.send(task);
      }
      final value = await reply.future;
      if (value == _WorkerSignal.idle) return await Isolate.run(task);
      if (value == _WorkerSignal.exited) {
        throw StateError('Markline publication worker exited');
      }
      if (value case (final Object error, final StackTrace stack)) {
        Error.throwWithStackTrace(error, stack);
      }
      return value as T;
    } finally {
      _pending = null;
    }
  }
}

Future<int> _submitStreamWorker(
  String path,
  int stream,
  int kind,
  String source,
) => _publicationWorker.run(
  () => _submitStreamNative(path, stream, kind, source),
);
Future<(int, bool, int, int)> _renderStreamWorker(
  String path,
  int stream,
  int revision,
) => _publicationWorker.run(() => _renderStreamNative(path, stream, revision));
