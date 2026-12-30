#include "CustomElementNapi.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace markline_harmony {
namespace {
void check(napi_status status) {
    if (status != napi_ok)
        throw std::runtime_error("CustomElement Native API failed");
}
void require(bool valid, const char* message) {
    if (!valid)
        throw std::invalid_argument(message);
}
napi_value object(napi_env env) {
    napi_value v;
    check(napi_create_object(env, &v));
    return v;
}
napi_value number(napi_env env, double value) {
    napi_value v;
    check(napi_create_double(env, value, &v));
    return v;
}
napi_value undefined(napi_env env) {
    napi_value v;
    check(napi_get_undefined(env, &v));
    return v;
}
napi_value text(napi_env env, const char* data, size_t size) {
    napi_value v;
    check(napi_create_string_utf8(env, data ? data : "", size, &v));
    return v;
}
void set(napi_env env, napi_value value, const char* key, napi_value field) {
    check(napi_set_named_property(env, value, key, field));
}
bool has(napi_env env, napi_value value, const char* key) {
    bool yes;
    check(napi_has_named_property(env, value, key, &yes));
    if (!yes)
        return false;
    napi_value field;
    check(napi_get_named_property(env, value, key, &field));
    napi_valuetype type;
    check(napi_typeof(env, field, &type));
    return type != napi_undefined;
}
napi_value get(napi_env env, napi_value value, const char* key) {
    napi_value v;
    check(napi_get_named_property(env, value, key, &v));
    return v;
}
double numeric(napi_env env, napi_value value) {
    double v;
    check(napi_get_value_double(env, value, &v));
    require(std::isfinite(v), "CustomElement number must be finite");
    return v;
}
uint64_t token(napi_env env, napi_value value) {
    double v = numeric(env, value);
    require(v >= 0 && v <= 9007199254740991.0 && std::floor(v) == v, "Invalid CustomElement token");
    return static_cast<uint64_t>(v);
}
std::string string(napi_env env, napi_value value, size_t limit = 16 * 1024 * 1024) {
    size_t size;
    check(napi_get_value_string_utf8(env, value, nullptr, 0, &size));
    require(size <= limit, "CustomElement string too long");
    std::vector<char> data(size + 1);
    check(napi_get_value_string_utf8(env, value, data.data(), data.size(), &size));
    return {data.data(), size};
}
napi_value span(napi_env env, MarklineCustomElementUtf8 s) {
    return text(env, s.data, s.length);
}
void clearException(napi_env env) {
    bool pending = false;
    if (napi_is_exception_pending(env, &pending) == napi_ok && pending) {
        napi_value error;
        napi_get_and_clear_last_exception(env, &error);
    }
}
template <class Action>
napi_value guarded(napi_env env, Action action) {
    try {
        return action();
    } catch (const std::exception& e) {
        napi_throw_error(env, nullptr, e.what());
        return nullptr;
    }
}
const napi_type_tag eventTag = {0xc57210e4b2334ed6ull, 0xa2bd48069fd71f33ull};
struct EventHandle {
    MarklineCustomElementEvent* event;
    explicit EventHandle(MarklineCustomElementEvent* event) : event(event) {}
    ~EventHandle() {
        markline_custom_element_event_release(event);
    }
};
EventHandle& eventHandle(napi_env env, napi_value value) {
    bool valid = false;
    check(napi_check_object_type_tag(env, value, &eventTag, &valid));
    require(valid, "Invalid CustomElement event handle");
    void* data = nullptr;
    check(napi_unwrap(env, value, &data));
    require(data, "Missing CustomElement event handle");
    auto& handle = *static_cast<EventHandle*>(data);
    require(handle.event, "CustomElement event already completed");
    return handle;
}
napi_value wrapEvent(napi_env env, MarklineCustomElementEvent* event) {
    auto value = object(env);
    auto handle = std::unique_ptr<EventHandle>(new EventHandle(nullptr));
    check(napi_type_tag_object(env, value, &eventTag));
    check(napi_wrap(
        env, value, handle.get(), [](napi_env, void* data, void*) { delete static_cast<EventHandle*>(data); }, nullptr,
        nullptr));
    handle->event = event;
    handle.release();
    return value;
}
napi_value rect(napi_env env, MarklineCustomElementRect r) {
    auto v = object(env);
    set(env, v, "x", number(env, r.x));
    set(env, v, "y", number(env, r.y));
    set(env, v, "width", number(env, r.width));
    set(env, v, "height", number(env, r.height));
    return v;
}
napi_value size(napi_env env, MarklineCustomElementSize s) {
    auto v = object(env);
    set(env, v, "width", number(env, s.width));
    set(env, v, "height", number(env, s.height));
    set(env, v, "depth", number(env, s.depth));
    return v;
}
napi_value request(napi_env env, const MarklineCustomElementInput& input) {
    auto value = object(env);
    set(env, value, "kind", number(env, input.kind));
    set(env, value, "structure", number(env, input.structure));
    set(env, value, "tag", span(env, input.tag));
    set(env, value, "body", span(env, input.body));
    set(env, value, "identifier", span(env, input.identifier));
    set(env, value, "sourceStart", number(env, input.source_start));
    set(env, value, "sourceEnd", number(env, input.source_end));
    napi_value math;
    check(napi_get_boolean(env, input.display_math != 0, &math));
    set(env, value, "displayMath", math);
    auto attributes = object(env);
    for (size_t i = 0; i < input.attribute_count; ++i) {
        const auto& a = input.attributes[i];
        check(napi_set_property(env, attributes, text(env, a.name, a.name_length), text(env, a.value, a.value_length)));
    }
    set(env, value, "attributes", attributes);
    return value;
}
struct Callback {
    napi_threadsafe_function function = nullptr;
};
void call(napi_env env, napi_value function, void*, void* data) {
    auto* event = static_cast<MarklineCustomElementEvent*>(data);
    if (!env || !function) {
        markline_custom_element_event_release(event);
        return;
    }
    bool root = false, wrapped = false;
    EventHandle* holder = nullptr;
    try {
        MarklineCustomElementEventView view{};
        require(markline_custom_element_event_view(event, &view) == MARKLINE_OK, "Invalid CustomElement event");
        root = view.operation <= MARKLINE_CUSTOM_ELEMENT_PREPARE;
        auto value = object(env);
        set(env, value, "operation", number(env, view.operation));
        set(env, value, "request", request(env, view.input));
        const auto& c = view.context;
        auto context = object(env);
        set(env, context, "minWidth", number(env, c.min_width));
        set(env, context, "maxWidth", number(env, c.max_width));
        set(env, context, "minHeight", number(env, c.min_height));
        set(env, context, "maxHeight", number(env, c.max_height));
        set(env, context, "fontFamily", span(env, c.font_family));
        set(env, context, "fontSize", number(env, c.font_size));
        set(env, context, "fontStyle", number(env, c.font_style));
        set(env, context, "rasterScale", number(env, c.raster_scale));
        set(env, context, "foreground", number(env, c.foreground_argb));
        set(env, context, "background", number(env, c.background_argb));
        set(env, context, "canMeasure", number(env, c.can_measure_markdown));
        set(env, value, "context", context);
        set(env, value, "measureId", number(env, view.measure_id));
        set(env, value, "measureStatus", number(env, view.measure_status));
        set(env, value, "measureHeight", number(env, view.measure_height));
        set(env, value, "productToken", number(env, view.product_token));
        napi_value handle = undefined(env);
        if (root) {
            handle = wrapEvent(env, event);
            wrapped = true;
            void* raw = nullptr;
            check(napi_unwrap(env, handle, &raw));
            holder = static_cast<EventHandle*>(raw);
        }
        napi_value args[] = {handle, value}, result;
        check(napi_call_function(env, undefined(env), function, 2, args, &result));
        if (!root)
            markline_custom_element_event_release(event);
    } catch (...) {
        clearException(env);
        if (wrapped) {
            if (holder && holder->event) {
                markline_custom_element_event_release(holder->event);
                holder->event = nullptr;
            }
        } else
            markline_custom_element_event_release(event);
    }
}
void dispatch(void* data, MarklineCustomElementEvent* event) {
    auto* callback = static_cast<Callback*>(data);
    if (!event) {
        napi_release_threadsafe_function(callback->function, napi_tsfn_release);
        return;
    }
    if (napi_call_threadsafe_function(callback->function, event, napi_tsfn_nonblocking) != napi_ok)
        markline_custom_element_event_release(event);
}
std::shared_ptr<MarklineCustomElementHandler> handler(napi_env env, napi_value function) {
    napi_valuetype type;
    check(napi_typeof(env, function, &type));
    require(type == napi_function, "CustomElement dispatch must be a function");
    auto callback = std::unique_ptr<Callback>(new Callback);
    check(napi_create_threadsafe_function(
        env, function, nullptr, text(env, "Markline CustomElement", 22), 0, 1, callback.get(),
        [](napi_env, void* data, void*) { delete static_cast<Callback*>(data); }, nullptr, call, &callback->function));
    auto* owner = callback.release();
    MarklineCustomElementHandler* native = nullptr;
    try {
        check(napi_unref_threadsafe_function(env, owner->function));
        require(markline_custom_element_handler_create(dispatch, owner, &native) == MARKLINE_OK,
                "Cannot create CustomElement handler");
    } catch (...) {
        napi_release_threadsafe_function(owner->function, napi_tsfn_release);
        throw;
    }
    return {native, markline_custom_element_handler_release};
}
MarklineCustomElementUtf8 borrowed(const std::string& text) {
    return {text.data(), text.size()};
}
}  // namespace

std::vector<CustomElementInput> readCustomElements(napi_env env, napi_value values) {
    uint32_t count = 0;
    check(napi_get_array_length(env, values, &count));
    require(count <= 4096, "Too many CustomElements");
    std::vector<CustomElementInput> result;
    result.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        napi_value v;
        check(napi_get_element(env, values, i, &v));
        CustomElementInput input;
        const auto kind = token(env, get(env, v, "kind")), structure = token(env, get(env, v, "structure"));
        require(kind <= 2 && structure <= 2, "Invalid CustomElement kind or structure");
        input.kind = kind;
        input.structure = structure;
        input.tag = string(env, get(env, v, "tag"), 128);
        const auto flags = token(env, get(env, v, "flags"));
        require(flags <= 3 ||
                    (kind == MARKLINE_CUSTOM_ELEMENT_LATEX && structure == MARKLINE_CUSTOM_ELEMENT_INLINE &&
                     (flags == MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX ||
                      flags == (MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX | MARKLINE_CUSTOM_ELEMENT_HAS_DECLARATION))) ||
                    (kind == MARKLINE_CUSTOM_ELEMENT_IMAGE && structure == MARKLINE_CUSTOM_ELEMENT_INLINE &&
                               (flags == MARKLINE_CUSTOM_ELEMENT_CACHE_IMAGE ||
                                flags == (MARKLINE_CUSTOM_ELEMENT_CACHE_IMAGE | MARKLINE_CUSTOM_ELEMENT_HAS_DECLARATION))),
                "Invalid CustomElement flags");
        input.flags = flags;
        input.handler = handler(env, get(env, v, "dispatch"));
        result.push_back(std::move(input));
    }
    return result;
}
std::vector<MarklineCustomElementDefinition> elementDefinitions(const std::vector<CustomElementInput>& elements) {
    std::vector<MarklineCustomElementDefinition> result;
    result.reserve(elements.size());
    for (const auto& input : elements)
        result.push_back({input.kind, input.structure, borrowed(input.tag), input.flags, input.handler.get()});
    return result;
}
napi_value completeCustomElement(napi_env env, napi_callback_info info) {
    return guarded(env, [&] {
        size_t argc = 3;
        napi_value args[3];
        check(napi_get_cb_info(env, info, &argc, args, nullptr, nullptr));
        require(argc >= 2, "CustomElement completion requires handle/status");
        auto& handle = eventHandle(env, args[0]);
        const auto status = static_cast<MarklineStatus>(numeric(env, args[1]));
        MarklineCustomElementResult result{};
        std::string identifier, source, accessibility;
        try {
            if (status == MARKLINE_OK) {
                require(argc == 3, "Missing CustomElement completion result");
                auto value = args[2];
                if (has(env, value, "productToken"))
                    result.product_token = token(env, get(env, value, "productToken"));
                result.handled = has(env, value, "handled") ? numeric(env, get(env, value, "handled")) : 1;
                if (has(env, value, "markdownIdentifier"))
                    identifier = string(env, get(env, value, "markdownIdentifier"), 4096);
                if (has(env, value, "markdownSource"))
                    source = string(env, get(env, value, "markdownSource"));
                result.markdown_identifier = borrowed(identifier);
                result.markdown_source = borrowed(source);
                if (has(env, value, "status"))
                    result.status = numeric(env, get(env, value, "status"));
                if (has(env, value, "presentation"))
                    result.presentation = numeric(env, get(env, value, "presentation"));
                if (has(env, value, "size")) {
                    auto s = get(env, value, "size");
                    result.size = {numeric(env, get(env, s, "width")), numeric(env, get(env, s, "height")),
                                   has(env, s, "depth") ? numeric(env, get(env, s, "depth")) : 0};
                }
                if (has(env, value, "markdownRect")) {
                    auto r = get(env, value, "markdownRect");
                    result.markdown_rect = {numeric(env, get(env, r, "x")), numeric(env, get(env, r, "y")),
                                            numeric(env, get(env, r, "width")), numeric(env, get(env, r, "height"))};
                }
                if (has(env, value, "accessibilityText"))
                    accessibility = string(env, get(env, value, "accessibilityText"), 1024 * 1024);
                result.accessibility_text = borrowed(accessibility);
                if (has(env, value, "productToken"))
                    result.product_token = token(env, get(env, value, "productToken"));
                if (has(env, value, "revision"))
                    result.revision = token(env, get(env, value, "revision"));
                if (has(env, value, "png")) {
                    bool buffer = false;
                    auto png = get(env, value, "png");
                    check(napi_is_arraybuffer(env, png, &buffer));
                    require(buffer, "CustomElement PNG must be an ArrayBuffer");
                    void* bytes = nullptr;
                    check(napi_get_arraybuffer_info(env, png, &bytes, &result.png_size));
                    result.png = static_cast<const uint8_t*>(bytes);
                }
            }
        } catch (...) {
            auto* event = handle.event;
            handle.event = nullptr;
            // A token already handed to native code must still receive its release
            // notification when another field in the product fails validation.
            MarklineCustomElementResult failed{};
            failed.status = MARKLINE_CUSTOM_ELEMENT_FAILED;
            failed.product_token = result.product_token;
            markline_custom_element_complete(event, result.product_token ? MARKLINE_OK : MARKLINE_INTERNAL_ERROR,
                                             result.product_token ? &failed : nullptr);
            throw;
        }
        auto* event = handle.event;
        handle.event = nullptr;
        const auto accepted =
            markline_custom_element_complete(event, status, status == MARKLINE_OK ? &result : nullptr);
        require(accepted == MARKLINE_OK, "Invalid CustomElement completion product");
        return undefined(env);
    });
}
napi_value measureCustomElement(napi_env env, napi_callback_info info) {
    return guarded(env, [&] {
        size_t argc = 3;
        napi_value args[3];
        check(napi_get_cb_info(env, info, &argc, args, nullptr, nullptr));
        require(argc == 3, "Markdown measurement requires handle/id/width");
        auto& handle = eventHandle(env, args[0]);
        require(markline_custom_element_measure_markdown(handle.event, token(env, args[1]), numeric(env, args[2])) ==
                    MARKLINE_OK,
                "Invalid or expired Markdown measurement");
        return undefined(env);
    });
}
namespace {
bool sameText(MarklineCustomElementUtf8 a, MarklineCustomElementUtf8 b) {
    return a.length == b.length && (!a.length || a.data == b.data || std::memcmp(a.data, b.data, a.length) == 0);
}
bool sameRect(MarklineCustomElementRect a, MarklineCustomElementRect b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}
// Only share immutable formula projections within the view. A reused product
// can move or acquire a different source range when the stream is edited.
bool sameFormula(const MarklineCustomElementHostView& a, const MarklineCustomElementHostView& b) {
    const auto& x = a.input;
    const auto& y = b.input;
    return a.product_token && a.product_token == b.product_token && a.revision == b.revision &&
           !a.block_identifier.length && !b.block_identifier.length && sameRect(a.rect, b.rect) &&
           a.baseline == b.baseline && sameRect(a.markdown_rect, b.markdown_rect) &&
           a.prepared_size.width == b.prepared_size.width && a.prepared_size.height == b.prepared_size.height &&
           a.prepared_size.depth == b.prepared_size.depth && x.kind == MARKLINE_CUSTOM_ELEMENT_LATEX &&
           x.kind == y.kind && x.structure == y.structure && x.display_math == y.display_math &&
           !x.attribute_count && !y.attribute_count && x.source_start == y.source_start && x.source_end == y.source_end &&
           sameText(x.identifier, y.identifier) && sameText(x.tag, y.tag) && sameText(x.body, y.body);
}
}  // namespace

napi_value customElementHosts(napi_env env, const MarklineDocument* document,
                              const MarklineDocument* previous, napi_value mainHosts) {
    size_t count = 0;
    require(markline_document_custom_element_host_count(document, &count) == MARKLINE_OK, "Missing document");
    napi_value result;
    // A previous array containing only main hosts is index-aligned only
    // when there were no block hosts. Never retain JS references in C++.
    size_t reusable = 0;
    if (previous) {
        uint32_t length = 0;
        check(napi_get_array_length(env, mainHosts, &length));
        if (markline_document_custom_element_host_count(previous, &reusable) != MARKLINE_OK || length != reusable)
            reusable = 0;
    }
    check(napi_create_array_with_length(env, count, &result));
    for (size_t i = 0; i < count; ++i) {
        MarklineCustomElementHostView host{};
        require(markline_document_custom_element_host(document, i, &host) == MARKLINE_OK,
                "Invalid CustomElement placement");
        if (i < reusable && host.input.kind == MARKLINE_CUSTOM_ELEMENT_LATEX) {
            MarklineCustomElementHostView prior{};
            if (markline_document_custom_element_host(previous, i, &prior) == MARKLINE_OK && sameFormula(host, prior)) {
                napi_value cached;
                check(napi_get_element(env, mainHosts, i, &cached));
                check(napi_set_element(env, result, i, cached));
                continue;
            }
        }
        auto value = object(env);
        set(env, value, "request", request(env, host.input));
        set(env, value, "rect", rect(env, host.rect));
        set(env, value, "markdownRect", rect(env, host.markdown_rect));
        set(env, value, "size", size(env, host.prepared_size));
        set(env, value, "baseline", number(env, host.baseline));
        set(env, value, "productToken", number(env, host.product_token));
        set(env, value, "revision", number(env, host.revision));
        set(env, value, "blockIdentifier", span(env, host.block_identifier));
        check(napi_set_element(env, result, i, value));
    }
    return result;
}
}  // namespace markline_harmony
