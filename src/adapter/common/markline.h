//
//  markline.h
//  Markline
//
//  Created on 12/19/2026.
//

#ifndef MARKLINE_C_API_H
#define MARKLINE_C_API_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define MARKLINE_API __declspec(dllexport)
#else
#define MARKLINE_API __attribute__((visibility("default"), used))
#endif
#ifdef __cplusplus
extern "C" {
#endif

typedef struct MarklineEngine MarklineEngine;
typedef struct MarklineDocument MarklineDocument;
typedef struct MarklineStream MarklineStream;
typedef struct MarklinePaintList MarklinePaintList;
typedef struct MarklineSearchResults MarklineSearchResults;
typedef struct MarklineSelection MarklineSelection;
typedef struct MarklinePlaybackFrame MarklinePlaybackFrame;

typedef enum MarklineStatus {
    MARKLINE_OK = 0,
    MARKLINE_INVALID_ARGUMENT = 1,
    MARKLINE_INVALID_FONT = 2,
    MARKLINE_BUILD_FAILED = 3,
    MARKLINE_CLOSED = 4,
    MARKLINE_OUT_OF_MEMORY = 5,
    MARKLINE_BUFFER_TOO_SMALL = 6,
    MARKLINE_INTERNAL_ERROR = 7
} MarklineStatus;

typedef struct MarklineFontSource {
    const char* family; /* UTF-8, zero terminated; borrowed during engine_create. */
    const uint8_t* data;
    size_t size;
    uint32_t face_index;
    int32_t style; /* Plain=1 (or 0), bold=2, italic=4; bits may be combined. */
} MarklineFontSource;

typedef struct MarklineOptions {
    double width;
    double font_size;
    double line_height_multiple;
    const char* font_family; /* NULL selects the first registered family. */
    int32_t font_style;
    int32_t right_to_left;
    int32_t enable_math;
} MarklineOptions;

typedef struct MarklineDocumentSize { double width; double height; } MarklineDocumentSize;
typedef struct MarklineStreamUpdate {
    uint64_t revision;
    int32_t final_update;
    MarklineDocument* document; /* Caller owns this reference when non-NULL. */
} MarklineStreamUpdate;

/* Published painting data. Colors use 0xAARRGGBB. All array/string views below
 * are immutable and borrowed until the owning list/document is released. */
typedef enum MarklinePaintKind { MARKLINE_PAINT_RECT = 0, MARKLINE_PAINT_PATH = 1, MARKLINE_PAINT_PNG = 2 } MarklinePaintKind;
typedef struct MarklinePathCommand {
    double x1, y1, x2, y2, x3, y3;
    uint32_t verb; /* Move=0, line=1, quadratic=2, cubic=3, close=4. */
} MarklinePathCommand;
typedef struct MarklinePaintItem {
    double x, y, width, height; /* Logical ink bounds; also rect/image destination. */
    double origin_x, origin_y;
    double scale_x, scale_y, skew_x;
    double radius_x, radius_y, stroke_width;
    uint32_t kind, argb, resource_index;
} MarklinePaintItem;
typedef struct MarklinePaintResourceView {
    const MarklinePathCommand* commands;
    size_t command_count;
    const uint8_t* png;
    size_t png_size;
} MarklinePaintResourceView;
typedef struct MarklineBlockView {
    double x, y, width, height, content_width, content_height;
    double pinned_leading_width, header_height, offset_x, offset_y;
    const char* identifier;
    size_t identifier_length;
    const char* code_language;
    size_t code_language_length;
    const char* code_text;
    size_t code_text_length;
    int32_t kind; /* Code=1, table=2. */
    int32_t shows_code_language, shows_code_copy_button, horizontally_scrollable;
} MarklineBlockView;

/* Reading nodes use the existing published accessibility geometry. String spans
 * remain valid until the owning document is released. Role values follow
 * AccessibilityRole: text=4, link=5, image=6, task=7, code=8, heading=15. */
typedef struct MarklineAccessibilityNodeView {
    double x, y, width, height;
    const char* label;
    size_t label_length;
    const char* block_identifier;
    size_t block_identifier_length;
    int32_t identifier, role, heading_level, checked;
    const char* url;
    size_t url_length;
} MarklineAccessibilityNodeView;

/* Image positions come from the published layout, including hosted tables.
 * URL/label/block spans are borrowed until the document is released. Source
 * offsets use UTF-8 bytes and provide stable identity during append streaming. */
typedef struct MarklineImageView {
    double x, y, width, height;
    const char* url;
    size_t url_length;
    const char* label;
    size_t label_length;
    const char* block_identifier;
    size_t block_identifier_length;
    int32_t source_start, source_end;
} MarklineImageView;

/* Query geometry uses logical document/content coordinates. Source ranges are
 * UTF-8 byte offsets in the original Markdown, never host UTF-16 indices. */
typedef struct MarklineHeadingView {
    double x, y, width, height;
    const char* identifier;
    size_t identifier_length;
    const char* title;
    size_t title_length;
    int32_t level, source_start, source_end;
} MarklineHeadingView;
typedef struct MarklineSearchMatchView {
    const char* text;
    size_t text_length, fragment_count;
    int32_t source_start, source_end;
} MarklineSearchMatchView;
typedef struct MarklineTextFragmentView {
    double x, y, width, height;
    const char* block_identifier;
    size_t block_identifier_length;
    int32_t source_start, source_end;
} MarklineTextFragmentView;

/* Selection owns a detached native snapshot; all spans remain borrowed until
 * selection_release. Positions and fragments use the same logical content
 * coordinates as paint/search. A hosted block's origin/scroll conversion belongs
 * to the host. Source offsets are UTF-8; region offsets identify custom slots. */
typedef enum MarklineSelectionMode {
    MARKLINE_SELECT_GRAPHEME = 0, MARKLINE_SELECT_WORD = 1, MARKLINE_SELECT_ALL = 2
} MarklineSelectionMode;
typedef struct MarklineSelectionPositionView {
    double x, y, width, height;
    const char* block_identifier;
    size_t block_identifier_length;
    const char* source_region_identifier;
    size_t source_region_identifier_length;
    int32_t source_offset, region_offset, affinity, right_to_left;
} MarklineSelectionPositionView;
typedef struct MarklineSelectionView {
    const char* text;
    size_t text_length, fragment_count;
    int32_t source_start, source_end, valid, backward;
    MarklineSelectionPositionView start, end;
} MarklineSelectionView;

/* Native playback values use the same glyph/row geometry as iOS and Android.
 * Clip rectangles stay in unscrolled document content coordinates. An active
 * hosted row's chrome is independent of glyph clips. Strings/arrays are borrowed
 * until frame_release; the frame itself can outlive its document. */
typedef struct MarklineRect { double x, y, width, height; } MarklineRect;
typedef struct MarklinePlaybackViewport {
    size_t block_index;
    double offset_x; /* Hosted body's horizontal scroll offset, excluding gutter. */
} MarklinePlaybackViewport;
typedef struct MarklinePlaybackFrameView {
    double progress, total, next_progress, content_height, row_top;
    int32_t source_end, complete; /* source_end is a UTF-8 byte boundary. */
    const MarklineRect* clips;
    size_t clip_count;
    const MarklineRect* chrome_clips;
    size_t chrome_clip_count;
    const char* active_block_identifier;
    size_t active_block_identifier_length;
    const char* text;
    size_t text_length;
} MarklinePlaybackFrameView;

/* All exported operations contain C++ exceptions. No callback into a UI runtime
 * occurs during building. Call synchronous builds from a worker/isolate.
 * Engines are immutable. A stream serializes its own operations; releasing an
 * engine/stream must not overlap calls using that handle. Documents are retained
 * independently and remain valid after their engine/stream is released. */
MARKLINE_API uint32_t markline_abi_version(void);
MARKLINE_API void markline_options_init(MarklineOptions* options);
MARKLINE_API MarklineStatus markline_engine_create(const MarklineFontSource* fonts, size_t count, MarklineEngine** engine);
MARKLINE_API void markline_engine_release(MarklineEngine* engine);

/* Source is a UTF-8 byte span, not a UTF-16 index or zero-terminated string.
 * Embedded zero bytes are passed to the engine with their explicit length. */
MARKLINE_API MarklineStatus markline_document_build(const MarklineEngine* engine, const MarklineOptions* options,
    const uint8_t* source, size_t length, MarklineDocument** document);
MARKLINE_API MarklineDocument* markline_document_retain(MarklineDocument* document);
MARKLINE_API void markline_document_release(MarklineDocument* document);
MARKLINE_API MarklineStatus markline_document_size(const MarklineDocument* document, MarklineDocumentSize* size);
/* Copies UTF-8 text. source_text=0 selects rendered text; 1 selects original
 * Markdown. required includes the trailing zero. NULL/0 queries required size.
 * An insufficient buffer is left unchanged. */
MARKLINE_API MarklineStatus markline_document_copy_text(const MarklineDocument* document, int32_t source_text,
    char* buffer, size_t capacity, size_t* required);

/* Builds resources on the caller's worker thread, with no UI callbacks or text
 * reshaping. block_index=-1 selects the main plan; >=0 selects a hosted block.
 * Pinned selects that block's fixed gutter. layer=0 draws complete commands,
 * 1 draws the native background layer, 2 draws the foreground layer.
 * Main-plan queries require layer=0. A paint list owns its arrays and can
 * outlive its document. Unsupported paints fail instead of dropping content. */
MARKLINE_API MarklineStatus markline_document_create_paint_list(const MarklineDocument* document,
    int32_t block_index, int32_t pinned, int32_t layer, uint32_t foreground_argb, MarklinePaintList** list);
MARKLINE_API MarklinePaintList* markline_paint_list_retain(MarklinePaintList* list);
MARKLINE_API void markline_paint_list_release(MarklinePaintList* list);
MARKLINE_API MarklineStatus markline_paint_list_items(const MarklinePaintList* list,
    const MarklinePaintItem** items, size_t* count, size_t* resource_count);
MARKLINE_API MarklineStatus markline_paint_list_resource(const MarklinePaintList* list,
    size_t index, MarklinePaintResourceView* resource);
MARKLINE_API MarklineStatus markline_document_block_count(const MarklineDocument* document, size_t* count);
MARKLINE_API MarklineStatus markline_document_block(const MarklineDocument* document, size_t index, MarklineBlockView* block);

/* The first query prepares a cached snapshot and should run on a worker.
 * Later count/node queries borrow that same immutable snapshot. Empty labels
 * denote structural nodes; do not announce them as duplicate body text. */
MARKLINE_API MarklineStatus markline_document_accessibility_count(const MarklineDocument* document, size_t* count);
MARKLINE_API MarklineStatus markline_document_accessibility_node(const MarklineDocument* document,
    size_t index, MarklineAccessibilityNodeView* node);

/* Exact native interaction hit testing in document/content coordinates. Returns
 * the accessibility array index of a link, or -1 for a miss. Hosted scrolling
 * must add its content offset before querying. No document mutation occurs. */
MARKLINE_API MarklineStatus markline_document_hit_link(const MarklineDocument* document,
    double x, double y, int32_t* node_index);

/* Heading views borrow a cached immutable vector owned by the document.
 * First preparation, like search, belongs on a worker. */
MARKLINE_API MarklineStatus markline_document_heading_count(const MarklineDocument* document, size_t* count);
MARKLINE_API MarklineStatus markline_document_heading(const MarklineDocument* document, size_t index, MarklineHeadingView* heading);
/* Literal visible-text search. Empty query or limit=0 returns no matches.
 * case_sensitive=0 uses the core's Unicode case folding. Results own text and
 * geometry independently of their document; release exactly once when done.
 * All result views are borrowed until results_release, including block IDs. */
MARKLINE_API MarklineStatus markline_document_find_text(const MarklineDocument* document,
    const uint8_t* query, size_t length, int32_t case_sensitive, size_t limit, MarklineSearchResults** results);
/* First selection may prepare word/geometry indices: invoke on a worker.
 * clamp_to_content=1 is for an established drag, not an initial hit.
 * SELECT_ALL ignores the finite anchor/focus values. Empty hits succeed with
 * view.valid=0. Resolution never modifies shared gesture/controller state. */
MARKLINE_API MarklineStatus markline_document_select(const MarklineDocument* document,
    double anchor_x, double anchor_y, double focus_x, double focus_y,
    int32_t mode, int32_t clamp_to_content, MarklineSelection** selection);
MARKLINE_API MarklineStatus markline_selection_view(const MarklineSelection* selection, MarklineSelectionView* view);
MARKLINE_API MarklineStatus markline_selection_fragment(const MarklineSelection* selection, size_t index, MarklineTextFragmentView* fragment);
MARKLINE_API void markline_selection_release(MarklineSelection* selection);

MARKLINE_API void markline_search_results_release(MarklineSearchResults* results);
MARKLINE_API MarklineStatus markline_search_results_count(const MarklineSearchResults* results, size_t* count);
MARKLINE_API MarklineStatus markline_search_result(const MarklineSearchResults* results, size_t index, MarklineSearchMatchView* match);
MARKLINE_API MarklineStatus markline_search_result_fragment(const MarklineSearchResults* results,
    size_t index, size_t fragment_index, MarklineTextFragmentView* fragment);

MARKLINE_API MarklineStatus markline_document_image_count(const MarklineDocument* document, size_t* count);
MARKLINE_API MarklineStatus markline_document_image(const MarklineDocument* document, size_t index, MarklineImageView* image);
/* Reports decoded pixel dimensions for an image in this publication. Uses the
 * same bounded native resource registry as iOS/Android. changed=1 means this
 * publication needs relayout, even when a newer cache entry already existed.
 * Does not mutate this document; rebuild_resources returns a separate document. */
MARKLINE_API MarklineStatus markline_document_publish_image_size(const MarklineDocument* document,
    size_t index, double width, double height, int32_t* changed);
/* Worker operation. Preserves original source, build parameters and the active
 * streaming presentation boundary while relaying resource sizes to layout. */
MARKLINE_API MarklineStatus markline_document_rebuild_resources(const MarklineDocument* document, MarklineDocument** rebuilt);

/* Prepare the immutable core playback index on a worker before frame/advance
 * queries on the UI thread. No reshaping occurs for later progress queries.
 * The host owns the elapsed-time clock, rate, pause state and repaint policy. */
MARKLINE_API MarklineStatus markline_document_prepare_playback(const MarklineDocument* document);
/* progress accepts finite values or infinity (clamped by the core), not NaN.
 * resume_source=-1 disables source-based resume; >=0 prevents retyping a visible
 * prefix after an appended publication. include_text=0 skips prefix allocation. */
MARKLINE_API MarklineStatus markline_document_playback_frame(const MarklineDocument* document,
    double progress, int32_t resume_source, int32_t include_text, MarklinePlaybackFrame** frame);
MARKLINE_API MarklineStatus markline_playback_frame_view(const MarklinePlaybackFrame* frame, MarklinePlaybackFrameView* view);
MARKLINE_API void markline_playback_frame_release(MarklinePlaybackFrame* frame);
/* Spend rate * elapsed_seconds units. Invisible horizontal tails advance for
 * free through the core's existing viewport algorithm, including user offsets.
 * Budget and offsets must be finite and nonnegative. */
MARKLINE_API MarklineStatus markline_document_advance_playback(const MarklineDocument* document,
    double progress, double budget, const MarklinePlaybackViewport* viewports, size_t count, double* advanced);
MARKLINE_API MarklineStatus markline_document_source_extends(const MarklineDocument* document,
    const MarklineDocument* previous, int32_t* extends);

MARKLINE_API MarklineStatus markline_stream_create(const MarklineEngine* engine, const MarklineOptions* options, MarklineStream** stream);
MARKLINE_API MarklineStatus markline_stream_append(MarklineStream* stream, const uint8_t* chunk, size_t length, MarklineStreamUpdate* update);
MARKLINE_API MarklineStatus markline_stream_replace(MarklineStream* stream, const uint8_t* source, size_t length, MarklineStreamUpdate* update);
MARKLINE_API MarklineStatus markline_stream_finish(MarklineStream* stream, MarklineStreamUpdate* update);
MARKLINE_API void markline_stream_release(MarklineStream* stream);

#ifdef __cplusplus
}
#endif
#endif
