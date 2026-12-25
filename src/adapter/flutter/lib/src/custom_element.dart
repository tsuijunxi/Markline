part of '../markline.dart';

final class _NativeAttributeView extends Struct {
  external Pointer<Uint8> name;
  @UintPtr()
  external int nameLength;
  external Pointer<Uint8> value;
  @UintPtr()
  external int valueLength;
}

final class _ElementUtf8 extends Struct {
  external Pointer<Uint8> data;
  @UintPtr()
  external int length;
}

final class _ElementSize extends Struct {
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double depth;
}

final class _ElementRect extends Struct {
  @Double()
  external double x;
  @Double()
  external double y;
  @Double()
  external double width;
  @Double()
  external double height;
}

final class _ElementInput extends Struct {
  @Int32()
  external int kind;
  @Int32()
  external int structure;
  external _ElementUtf8 tag;
  external _ElementUtf8 body;
  external _ElementUtf8 identifier;
  external Pointer<_NativeAttributeView> attributes;
  @UintPtr()
  external int attributeCount;
  @Int32()
  external int sourceStart;
  @Int32()
  external int sourceEnd;
  @Int32()
  external int displayMath;
}

final class _ElementContext extends Struct {
  @Double()
  external double minWidth;
  @Double()
  external double maxWidth;
  @Double()
  external double minHeight;
  @Double()
  external double maxHeight;
  external _ElementUtf8 fontFamily;
  @Double()
  external double fontSize;
  @Double()
  external double rasterScale;
  @Int32()
  external int fontStyle;
  @Uint32()
  external int foreground;
  @Uint32()
  external int background;
  @Int32()
  external int canMeasure;
}

final class _ElementEventView extends Struct {
  @Int32()
  external int operation;
  external _ElementInput input;
  external _ElementContext context;
  @Uint64()
  external int measureId;
  @Int32()
  external int measureStatus;
  @Double()
  external double measureWidth;
  @Double()
  external double measureHeight;
  @Uint64()
  external int token;
}

final class _ElementResult extends Struct {
  @Int32()
  external int handled;
  @Int32()
  external int status;
  @Int32()
  external int presentation;
  external _ElementUtf8 markdownIdentifier;
  external _ElementUtf8 markdownSource;
  external _ElementSize size;
  external _ElementRect markdownRect;
  external _ElementUtf8 accessibilityText;
  @Uint64()
  external int token;
  @Uint64()
  external int revision;
  external Pointer<Uint8> png;
  @UintPtr()
  external int pngSize;
}

final class _ElementDefinition extends Struct {
  @Int32()
  external int kind;
  @Int32()
  external int structure;
  external _ElementUtf8 tag;
  @Uint32()
  external int flags;
  external Pointer<Void> handler;
}

final class _ElementHost extends Struct {
  external _ElementInput input;
  external _ElementRect rect;
  external _ElementRect markdownRect;
  external _ElementSize size;
  @Double()
  external double baseline;
  @Uint64()
  external int token;
  @Uint64()
  external int revision;
  external _ElementUtf8 block;
}

enum MarklineCustomElementKind { tag, image, latex }

enum MarklineCustomElementStructure { inline, block, markdownContainer }

enum MarklineCustomElementStatus {
  ready,
  pending,
  unsupported,
  failed,
  cancelled,
}

final class MarklineCustomElementRequest {
  MarklineCustomElementRequest._(_ElementInput input)
    : kind = MarklineCustomElementKind.values[input.kind],
      structure = MarklineCustomElementStructure.values[input.structure],
      tag = _elementText(input.tag),
      body = _elementText(input.body),
      identifier = _elementText(input.identifier),
      sourceStart = input.sourceStart,
      sourceEnd = input.sourceEnd,
      displayMath = input.displayMath != 0,
      attributes = Map.unmodifiable({
        for (var i = 0; i < input.attributeCount; i++)
          _readSpan(
            input.attributes[i].name,
            input.attributes[i].nameLength,
          ): _readSpan(
            input.attributes[i].value,
            input.attributes[i].valueLength,
          ),
      });
  final MarklineCustomElementKind kind;
  final MarklineCustomElementStructure structure;
  final String tag, body, identifier;
  final int sourceStart, sourceEnd;
  final bool displayMath;
  final Map<String, String> attributes;
}

final class MarklineCustomElementDeclaration {
  const MarklineCustomElementDeclaration({
    this.handled = true,
    this.markdownIdentifier = '',
    this.markdownSource = '',
  });
  const MarklineCustomElementDeclaration.notHandled()
    : handled = false,
      markdownIdentifier = '',
      markdownSource = '';
  final bool handled;
  final String markdownIdentifier, markdownSource;
}

final class MarklineCustomElementSize {
  const MarklineCustomElementSize(this.width, this.height, [this.depth = 0]);
  final double width, height, depth;
}

/// Measurement is valid only until prepare completes. Await it without blocking
/// the runtime thread: nested providers may need the same Dart isolate.
final class MarklineCustomElementContext {
  MarklineCustomElementContext._(_ElementContext c, this._measure)
    : minWidth = c.minWidth,
      maxWidth = c.maxWidth,
      minHeight = c.minHeight,
      maxHeight = c.maxHeight,
      fontFamily = _elementText(c.fontFamily),
      fontSize = c.fontSize,
      fontStyle = c.fontStyle,
      rasterScale = c.rasterScale,
      foreground = ui.Color(c.foreground),
      background = ui.Color(c.background);
  final double minWidth, maxWidth, minHeight, maxHeight, fontSize, rasterScale;
  final String fontFamily;
  final int fontStyle;
  final ui.Color foreground, background;
  final Future<double> Function(double)? _measure;
  bool _active = true;
  Future<double> measureMarkdown(double width) {
    if (!_active || _measure == null)
      throw StateError('Markdown measurement is unavailable or expired');
    return _measure(width);
  }
}

typedef MarklineCustomElementViewFactory =
    widgets.Widget Function(
      widgets.BuildContext context,
      MarklineCustomElementHost element,
    );

/// A frozen product. PNG bytes are copied at construction. View factories run
/// lazily on the UI isolate, after the native layout publication is available.
final class MarklinePreparedCustomElement {
  MarklinePreparedCustomElement.drawable({
    required this.size,
    required Uint8List png,
    this.markdownRect = ui.Rect.zero,
    this.accessibilityText = '',
    this.revision = 0,
  }) : _png = Uint8List.fromList(png),
       viewFactory = null;
  const MarklinePreparedCustomElement.hostedView({
    required this.size,
    required this.viewFactory,
    this.markdownRect = ui.Rect.zero,
    this.accessibilityText = '',
    this.revision = 0,
  }) : _png = null;
  final MarklineCustomElementSize size;
  final ui.Rect markdownRect;
  final String accessibilityText;
  final int revision;
  final Uint8List? _png;
  final MarklineCustomElementViewFactory? viewFactory;
}

final class MarklineCustomElementPreparation {
  const MarklineCustomElementPreparation(this.status, [this.element]);
  const MarklineCustomElementPreparation.ready(
    MarklinePreparedCustomElement product,
  ) : status = MarklineCustomElementStatus.ready,
      element = product;
  final MarklineCustomElementStatus status;
  final MarklinePreparedCustomElement? element;
}

final class MarklineCustomElementProvider {
  const MarklineCustomElementProvider({required this.prepare, this.declare});
  final FutureOr<MarklineCustomElementDeclaration> Function(
    MarklineCustomElementRequest,
  )?
  declare;
  final FutureOr<MarklineCustomElementPreparation> Function(
    MarklineCustomElementRequest,
    MarklineCustomElementContext,
  )
  prepare;
}

final class MarklineCustomElementRegistration {
  const MarklineCustomElementRegistration.tag(
    this.tag,
    this.provider, {
    this.structure = MarklineCustomElementStructure.inline,
  }) : kind = MarklineCustomElementKind.tag;
  const MarklineCustomElementRegistration.image(this.provider)
    : kind = MarklineCustomElementKind.image,
      tag = '',
      structure = MarklineCustomElementStructure.inline;
  const MarklineCustomElementRegistration.latex(this.provider)
    : kind = MarklineCustomElementKind.latex,
      tag = '',
      structure = MarklineCustomElementStructure.inline;
  final MarklineCustomElementKind kind;
  final MarklineCustomElementStructure structure;
  final String tag;
  final MarklineCustomElementProvider provider;
}

final class _ElementRegistrationData {
  const _ElementRegistrationData(
    this.kind,
    this.structure,
    this.tag,
    this.flags,
    this.handler,
  );
  final int kind, structure, flags, handler;
  final String tag;
}

/// Detached placement; size is the frozen preparation size, rect is the
/// published geometry. A container's body belongs to Markline, not the factory.
final class MarklineCustomElementHost {
  MarklineCustomElementHost._(_ElementHost value)
    : request = MarklineCustomElementRequest._(value.input),
      rect = _elementRect(value.rect),
      markdownRect = _elementRect(value.markdownRect),
      size = MarklineCustomElementSize(
        value.size.width,
        value.size.height,
        value.size.depth,
      ),
      baseline = value.baseline,
      revision = value.revision,
      _token = value.token,
      blockIdentifier = _elementText(value.block);
  final MarklineCustomElementRequest request;
  final ui.Rect rect, markdownRect;
  final MarklineCustomElementSize size;
  final double baseline;
  final int revision, _token;
  final String blockIdentifier;
}

String _elementText(_ElementUtf8 span) => _readSpan(span.data, span.length);
ui.Rect _elementRect(_ElementRect rect) =>
    ui.Rect.fromLTWH(rect.x, rect.y, rect.width, rect.height);
typedef _ElementDispatch = Void Function(Pointer<Void>, Pointer<Void>);

// Keep mount identity separate from position and native product tokens. Do not
// retain the preparation context: its measurement callback expires after prepare.
final class _ElementMount {
  _ElementMount(
    this.provider,
    this.factory,
    MarklineCustomElementRequest request,
    MarklineCustomElementContext context,
    MarklinePreparedCustomElement product,
  ) : attributes = request.attributes,
      values = [
        request.kind,
        request.structure,
        request.tag,
        request.identifier,
        request.body,
        request.displayMath,
        product.revision,
        product.size.width,
        product.size.height,
        product.size.depth,
        product.markdownRect,
        context.minWidth,
        context.maxWidth,
        context.minHeight,
        context.maxHeight,
        context.fontFamily,
        context.fontSize,
        context.fontStyle,
        context.rasterScale,
        context.foreground,
        context.background,
      ];
  final MarklineCustomElementProvider provider;
  final MarklineCustomElementViewFactory factory;
  final Map<String, String> attributes;
  final List<Object> values;

  @override
  bool operator ==(Object other) =>
      other is _ElementMount &&
      identical(provider, other.provider) &&
      foundation.mapEquals(attributes, other.attributes) &&
      foundation.listEquals(values, other.values);

  @override
  int get hashCode =>
      Object.hash(identityHashCode(provider), Object.hashAll(values));
}

final _elementFactories = <int, _ElementMount>{};
int _nextElementToken = 1;

final class _ElementBindings {
  _ElementBindings(DynamicLibrary library) {
    create = library
        .lookupFunction<
          Int32 Function(
            Pointer<NativeFunction<_ElementDispatch>>,
            Pointer<Void>,
            Pointer<Pointer<Void>>,
          ),
          int Function(
            Pointer<NativeFunction<_ElementDispatch>>,
            Pointer<Void>,
            Pointer<Pointer<Void>>,
          )
        >('markline_custom_element_handler_create');
    release = library
        .lookupFunction<
          Void Function(Pointer<Void>),
          void Function(Pointer<Void>)
        >('markline_custom_element_handler_release');
    view = library
        .lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<_ElementEventView>),
          int Function(Pointer<Void>, Pointer<_ElementEventView>)
        >('markline_custom_element_event_view');
    complete = library
        .lookupFunction<
          Int32 Function(Pointer<Void>, Int32, Pointer<_ElementResult>),
          int Function(Pointer<Void>, int, Pointer<_ElementResult>)
        >('markline_custom_element_complete');
    releaseEvent = library
        .lookupFunction<
          Void Function(Pointer<Void>),
          void Function(Pointer<Void>)
        >('markline_custom_element_event_release');
    measure = library
        .lookupFunction<
          Int32 Function(Pointer<Void>, Uint64, Double),
          int Function(Pointer<Void>, int, double)
        >('markline_custom_element_measure_markdown');
    hostCount = library
        .lookupFunction<
          Int32 Function(Pointer<_NativeDocument>, Pointer<UintPtr>),
          int Function(Pointer<_NativeDocument>, Pointer<UintPtr>)
        >('markline_document_custom_element_host_count');
    host = library
        .lookupFunction<
          Int32 Function(
            Pointer<_NativeDocument>,
            UintPtr,
            Pointer<_ElementHost>,
          ),
          int Function(Pointer<_NativeDocument>, int, Pointer<_ElementHost>)
        >('markline_document_custom_element_host');
  }
  late final int Function(
    Pointer<NativeFunction<_ElementDispatch>>,
    Pointer<Void>,
    Pointer<Pointer<Void>>,
  )
  create;
  late final void Function(Pointer<Void>) release, releaseEvent;
  late final int Function(Pointer<Void>, Pointer<_ElementEventView>) view;
  late final int Function(Pointer<Void>, int, Pointer<_ElementResult>) complete;
  late final int Function(Pointer<Void>, int, double) measure;
  late final int Function(Pointer<_NativeDocument>, Pointer<UintPtr>) hostCount;
  late final int Function(Pointer<_NativeDocument>, int, Pointer<_ElementHost>)
  host;
}

Future<T> _withCustomElementHandlers<T>(
  String path,
  MarklineConfig config,
  Future<T> Function(MarklineConfig) action,
) async {
  if (config.customElements.isEmpty) return action(config);
  if (config.customElements.length > 4096)
    throw ArgumentError('Too many custom elements');
  final api = _ElementBindings(_Bindings.open(path).library);
  final handlers = <Pointer<Void>>[];
  final definitions = <_ElementRegistrationData>[];
  try {
    for (final registration in List.of(config.customElements)) {
      final provider = registration.provider;
      final pending = <(int, int), Completer<double>>{};
      var nextMeasure = 1;
      late NativeCallable<_ElementDispatch> listener;
      Future<void> dispatch(Pointer<Void> _, Pointer<Void> event) async {
        if (event == nullptr) {
          listener.close();
          return;
        }
        final input = calloc<_ElementEventView>();
        int operation = -1;
        try {
          _check(api.view(event, input), 'customElementEvent');
          final native = input.ref;
          operation = native.operation;
          if (operation == 3) {
            _elementFactories.remove(native.token);
            api.releaseEvent(event);
            return;
          }
          if (operation == 2) {
            // One host provider may prepare many publications concurrently.
            final id = native.measureId;
            final rootKey = pending.keys
                .where((key) => key.$2 == id)
                .firstOrNull;
            final result = rootKey == null ? null : pending.remove(rootKey);
            if (result != null) {
              if (native.measureStatus == 0)
                result.complete(native.measureHeight);
              else
                result.completeError(
                  MarklineException(native.measureStatus, 'measureMarkdown'),
                );
            }
            api.releaseEvent(event);
            return;
          }
          final request = MarklineCustomElementRequest._(native.input);
          final result = calloc<_ElementResult>();
          final buffers = <Pointer<Uint8>>[];
          void text(_ElementUtf8 span, String value) {
            final bytes = utf8.encode(value);
            final data = calloc<Uint8>(bytes.length + 1);
            data.asTypedList(bytes.length).setAll(0, bytes);
            buffers.add(data);
            span.data = data;
            span.length = bytes.length;
          }

          try {
            result.ref.handled = 1;
            if (operation == 0) {
              final declaration = await provider.declare!(request);
              result.ref.handled = declaration.handled ? 1 : 0;
              text(
                result.ref.markdownIdentifier,
                declaration.markdownIdentifier,
              );
              text(result.ref.markdownSource, declaration.markdownSource);
            } else {
              final context = MarklineCustomElementContext._(
                native.context,
                native.context.canMeasure == 0
                    ? null
                    : (width) {
                        final id = nextMeasure++;
                        final completer = Completer<double>();
                        final key = (event.address, id);
                        pending[key] = completer;
                        final status = api.measure(event, id, width);
                        if (status != 0) {
                          pending.remove(key);
                          completer.completeError(
                            MarklineException(status, 'measureMarkdown'),
                          );
                        }
                        return completer.future;
                      },
              );
              MarklineCustomElementPreparation preparation;
              try {
                preparation = await provider.prepare(request, context);
              } finally {
                context._active = false;
              }
              result.ref.status = preparation.status.index;
              final product = preparation.element;
              if (product != null) {
                result.ref.size
                  ..width = product.size.width
                  ..height = product.size.height
                  ..depth = product.size.depth;
                final rect = product.markdownRect;
                result.ref.markdownRect
                  ..x = rect.left
                  ..y = rect.top
                  ..width = rect.width
                  ..height = rect.height;
                result.ref.revision = product.revision;
                text(result.ref.accessibilityText, product.accessibilityText);
                if (product._png case final png?) {
                  final data = calloc<Uint8>(png.length);
                  data.asTypedList(png.length).setAll(0, png);
                  buffers.add(data);
                  result.ref
                    ..presentation = 0
                    ..png = data
                    ..pngSize = png.length;
                } else {
                  final token = _nextElementToken++;
                  _elementFactories[token] = _ElementMount(
                    provider,
                    product.viewFactory!,
                    request,
                    context,
                    product,
                  );
                  result.ref
                    ..presentation = 1
                    ..token = token;
                }
              }
            }
            api.complete(event, 0, result);
          } finally {
            for (final buffer in buffers) calloc.free(buffer);
            calloc.free(result);
          }
        } catch (_) {
          if (operation == 0 || operation == 1)
            api.complete(event, 7, nullptr);
          else if (operation < 0)
            api.releaseEvent(event);
        } finally {
          calloc.free(input);
        }
      }

      listener = NativeCallable<_ElementDispatch>.listener((
        Pointer<Void> user,
        Pointer<Void> event,
      ) {
        unawaited(dispatch(user, event));
      });
      final output = calloc<Pointer<Void>>();
      try {
        final status = api.create(listener.nativeFunction, nullptr, output);
        if (status != 0) {
          listener.close();
          _check(status, 'customElementHandler');
        }
        handlers.add(output.value);
        definitions.add(
          _ElementRegistrationData(
            registration.kind.index,
            registration.structure.index,
            registration.tag,
            provider.declare == null ? 0 : 1,
            output.value.address,
          ),
        );
      } finally {
        calloc.free(output);
      }
    }
    return await action(_copyConfigElements(config, definitions));
  } finally {
    for (final handler in handlers) api.release(handler);
  }
}

MarklineConfig _copyConfigElements(
  MarklineConfig c,
  List<_ElementRegistrationData> definitions,
) => MarklineConfig._prepared(c, definitions);

List<MarklineCustomElementHost> _copyCustomElements(
  _Bindings api,
  Pointer<_NativeDocument> document,
) {
  final bindings = _ElementBindings(api.library),
      count = calloc<UintPtr>(),
      value = calloc<_ElementHost>();
  try {
    _check(bindings.hostCount(document, count), 'customElementHosts');
    return List.unmodifiable([
      for (var i = 0; i < count.value; i++)
        (() {
          _check(bindings.host(document, i, value), 'customElementHost');
          return MarklineCustomElementHost._(value.ref);
        })(),
    ]);
  } finally {
    calloc.free(value);
    calloc.free(count);
  }
}

class _ElementChromeClip extends widgets.CustomClipper<ui.Path> {
  const _ElementChromeClip(this.body);
  final ui.Rect body;
  @override
  ui.Path getClip(ui.Size size) => ui.Path()
    ..fillType = ui.PathFillType.evenOdd
    ..addRect(ui.Offset.zero & size)
    ..addRect(body);
  @override
  bool shouldReclip(_ElementChromeClip old) => body != old.body;
}

widgets.Widget _positionCustomElement(
  widgets.BuildContext context,
  MarklineCustomElementHost element,
  ui.Offset origin,
  MarklinePlaybackFrame? frame,
) {
  final mount = _elementFactories[element._token];
  if (mount == null) throw StateError('CustomElement factory has expired');
  widgets.Widget child = mount.factory(context, element);
  if (!element.markdownRect.isEmpty)
    child = widgets.ClipPath(
      clipper: _ElementChromeClip(element.markdownRect),
      child: child,
    );
  return widgets.Positioned(
    key: widgets.ValueKey(mount),
    left: element.rect.left - origin.dx,
    top: element.rect.top - origin.dy,
    width: element.rect.width,
    height: element.rect.height,
    child: _revealMask(
      frame,
      element.rect.topLeft,
      widgets.ClipRect(child: child),
    ),
  );
}
