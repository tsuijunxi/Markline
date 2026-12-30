#pragma once

#include "markline.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MarklineCustomElementHandler MarklineCustomElementHandler;
typedef struct MarklineCustomElementEvent MarklineCustomElementEvent;

typedef enum MarklineCustomElementKind {
    MARKLINE_CUSTOM_ELEMENT_TAG = 0,
    MARKLINE_CUSTOM_ELEMENT_IMAGE = 1,
    MARKLINE_CUSTOM_ELEMENT_LATEX = 2
} MarklineCustomElementKind;

typedef enum MarklineCustomElementStructure {
    MARKLINE_CUSTOM_ELEMENT_INLINE = 0,
    MARKLINE_CUSTOM_ELEMENT_BLOCK = 1,
    MARKLINE_CUSTOM_ELEMENT_MARKDOWN_CONTAINER = 2
} MarklineCustomElementStructure;

typedef enum MarklineCustomElementStatus {
    MARKLINE_CUSTOM_ELEMENT_READY = 0,
    MARKLINE_CUSTOM_ELEMENT_PENDING = 1,
    MARKLINE_CUSTOM_ELEMENT_UNSUPPORTED = 2,
    MARKLINE_CUSTOM_ELEMENT_FAILED = 3,
    MARKLINE_CUSTOM_ELEMENT_CANCELLED = 4
} MarklineCustomElementStatus;

typedef enum MarklineCustomElementOperation {
    MARKLINE_CUSTOM_ELEMENT_DECLARE = 0,
    MARKLINE_CUSTOM_ELEMENT_PREPARE = 1,
    MARKLINE_CUSTOM_ELEMENT_MARKDOWN_MEASURED = 2,
    MARKLINE_CUSTOM_ELEMENT_RELEASE_PRODUCT = 3
} MarklineCustomElementOperation;

typedef struct MarklineCustomElementUtf8 {
    const char* data;
    size_t length;
} MarklineCustomElementUtf8;
typedef struct MarklineCustomElementSize {
    double width, height, depth;
} MarklineCustomElementSize;
typedef struct MarklineCustomElementRect {
    double x, y, width, height;
} MarklineCustomElementRect;

/* Strings and attributes are borrowed until this event is consumed. The SDK
 * owns the underlying input snapshot, including embedded NUL bytes. */
typedef struct MarklineCustomElementInput {
    int32_t kind, structure;
    MarklineCustomElementUtf8 tag, body, identifier;
    const MarklineAttributeView* attributes;
    size_t attribute_count;
    int32_t source_start, source_end, display_math;
} MarklineCustomElementInput;

typedef struct MarklineCustomElementContext {
    double min_width, max_width, min_height, max_height;
    MarklineCustomElementUtf8 font_family;
    double font_size, raster_scale;
    int32_t font_style;
    uint32_t foreground_argb, background_argb;
    int32_t can_measure_markdown;
} MarklineCustomElementContext;

typedef struct MarklineCustomElementEventView {
    int32_t operation;
    MarklineCustomElementInput input;
    MarklineCustomElementContext context;
    uint64_t measure_id;
    int32_t measure_status; /* MarklineStatus */
    double measure_width, measure_height;
    uint64_t product_token;
} MarklineCustomElementEventView;

/* DECLARE reads handled/markdown fields. Only handled=0 delegates to a built-in.
 * PREPARE reads the remaining fields. Drawable presentation=0 is an owned PNG;
 * hosted presentation=1 refers to a deferred host factory by nonzero token.
 * Data is copied during complete, so buffers can be released on return.
 * Height/depth are logical units above/below the baseline. A nonzero product
 * token transfers ownership even if subsequent validation rejects the result. */
typedef struct MarklineCustomElementResult {
    int32_t handled, status, presentation;
    MarklineCustomElementUtf8 markdown_identifier, markdown_source;
    MarklineCustomElementSize size;
    MarklineCustomElementRect markdown_rect;
    MarklineCustomElementUtf8 accessibility_text;
    uint64_t product_token, revision;
    const uint8_t* png;
    size_t png_size;
} MarklineCustomElementResult;

enum {
    MARKLINE_CUSTOM_ELEMENT_HAS_DECLARATION = 1,
    MARKLINE_CUSTOM_ELEMENT_CONCURRENT = 2,
    /* Serialized inline image providers only. Reuse immutable ready hosted
     * products for equal requests and layout inputs within this registration.
     * Replace the registration to invalidate external preparation state. */
    MARKLINE_CUSTOM_ELEMENT_CACHE_IMAGE = 4,
    /* Serialized LaTeX providers only. Live hosted products with identical
     * request and layout inputs can share a lease, never a mounted view. */
    MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX = 8
};

/* Register one provider per kind/tag. Tags are normalized once. Registration
 * arrays are borrowed only during a build/create call; handlers are retained
 * by document/session snapshots. Image/LaTeX registrations use Inline here;
 * actual formula display mode is carried by each input request. */
typedef struct MarklineCustomElementDefinition {
    int32_t kind, structure;
    MarklineCustomElementUtf8 tag;
    uint32_t flags;
    MarklineCustomElementHandler* handler;
} MarklineCustomElementDefinition;

/* Dispatch may run on any build/release thread. Never create UI in declare or
 * prepare. A NULL event is the final handler release notification. Each event
 * must be consumed exactly once: declare/prepare with complete; measured and
 * release-product notifications with event_release. Final handler release is
 * delayed until outstanding notifications have also been consumed. Callbacks
 * must not throw across this C boundary. */
typedef void (*MarklineCustomElementDispatch)(void* user_data, MarklineCustomElementEvent* event);
MARKLINE_API MarklineStatus markline_custom_element_handler_create(MarklineCustomElementDispatch dispatch,
                                                                   void* user_data,
                                                                   MarklineCustomElementHandler** handler);
MARKLINE_API void markline_custom_element_handler_release(MarklineCustomElementHandler* handler);
MARKLINE_API MarklineStatus markline_custom_element_event_view(const MarklineCustomElementEvent* event,
                                                               MarklineCustomElementEventView* view);
MARKLINE_API MarklineStatus markline_custom_element_complete(MarklineCustomElementEvent* event, MarklineStatus status,
                                                             const MarklineCustomElementResult* result);
MARKLINE_API void markline_custom_element_event_release(MarklineCustomElementEvent* event);

/* Frozen host placement. Input strings remain borrowed until document release.
 * prepared_size is passed to the deferred factory; rect/baseline position the
 * mounted view. Exclude markdown_rect from chrome painting and hit testing. */
typedef struct MarklineCustomElementHostView {
    MarklineCustomElementInput input;
    MarklineCustomElementRect rect, markdown_rect;
    MarklineCustomElementSize prepared_size;
    double baseline;
    uint64_t product_token, revision;
    MarklineCustomElementUtf8 block_identifier;
} MarklineCustomElementHostView;
MARKLINE_API MarklineStatus markline_document_custom_element_host_count(const MarklineDocument* document,
                                                                        size_t* count);
MARKLINE_API MarklineStatus markline_document_custom_element_host(const MarklineDocument* document, size_t index,
                                                                  MarklineCustomElementHostView* view);

/* Enqueues measurement on the owning C++ build thread. Dispatch later receives
 * MARKDOWN_MEASURED with this id. Host runtimes should await it asynchronously:
 * blocking their callback thread would prevent nested elements from preparing.
 * Only valid during a container's PREPARE; at most 64 measurements may be pending. */
MARKLINE_API MarklineStatus markline_custom_element_measure_markdown(MarklineCustomElementEvent* prepare, uint64_t id,
                                                                     double width);

#ifdef __cplusplus
}
#endif
