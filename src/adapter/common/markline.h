//
//  markline.h
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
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
typedef struct MarklineActivation MarklineActivation;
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

/* Matches the shared core; justified expansion has the same native limitations. */
typedef enum MarklineAlignment {
    MARKLINE_ALIGN_NATURAL = 0, MARKLINE_ALIGN_LEFT = 1, MARKLINE_ALIGN_RIGHT = 2,
    MARKLINE_ALIGN_CENTER = 3, MARKLINE_ALIGN_JUSTIFIED = 4
} MarklineAlignment;

typedef struct MarklineAttributeView {
    const char* name; size_t name_length;
    const char* value; size_t value_length;
} MarklineAttributeView;

/* A measurement handler is retained by copied definitions and all rebuilds.
 * Dispatch may run on any build/release thread. A non-NULL request must be
 * completed exactly once (synchronously or on the host runtime's owning thread).
 * Its fields remain borrowed until complete. A NULL request is the final release
 * notification: no further dispatch can occur; release host callback resources.
 * Do not synchronously reenter a build or wait for a build inside dispatch. */
typedef struct MarklineCustomMeasureHandler MarklineCustomMeasureHandler;
typedef struct MarklineCustomMeasureRequest {
    double min_width, max_width, min_height, max_height; /* <=0 maximum: unconstrained. */
    const char* font_family; size_t font_family_length;
    double font_size; int32_t font_style;
    const MarklineAttributeView* attributes; size_t attribute_count;
} MarklineCustomMeasureRequest;
typedef struct MarklineCustomViewSize { double width, height, depth; } MarklineCustomViewSize;
typedef void (*MarklineCustomMeasureDispatch)(void* user_data, MarklineCustomMeasureRequest* request);
MARKLINE_API MarklineStatus markline_custom_measure_handler_create(MarklineCustomMeasureDispatch dispatch, void* user_data, MarklineCustomMeasureHandler** handler);
MARKLINE_API void markline_custom_measure_handler_release(MarklineCustomMeasureHandler* handler);
/* Failure must also complete, unblocking the build. Invalid dimensions fail the
 * build; they never become a partially laid-out visible attachment. */
MARKLINE_API MarklineStatus markline_custom_measure_complete(MarklineCustomMeasureRequest* request, MarklineStatus status, const MarklineCustomViewSize* size);

/* Native-equivalent attachment in logical units. Height/depth are above/below
 * baseline. When measure is non-NULL it takes precedence over fixed dimensions.
 * Input strings are copied and the measurement handler is retained. ABI 8. */
typedef struct MarklineCustomViewDefinition {
    const char* tag;
    const char* key; /* Optional id. NULL/empty matches only a tag without id. */
    double width, height, depth;
    MarklineCustomMeasureHandler* measure;
} MarklineCustomViewDefinition;
typedef struct MarklineCustomViewView {
    double x, y, width, height, baseline; /* height includes baseline depth. */
    const char* identifier; size_t identifier_length;
    const char* tag; size_t tag_length;
    const char* key; size_t key_length;
    const char* block_identifier; size_t block_identifier_length;
    const MarklineAttributeView* attributes; size_t attribute_count;
    int32_t source_start, source_end;
} MarklineCustomViewView;
MARKLINE_API MarklineStatus markline_document_custom_view_count(const MarklineDocument* document, size_t* count);
/* Geometry/strings/attributes are frozen per publication and borrowed until release. */
MARKLINE_API MarklineStatus markline_document_custom_view(const MarklineDocument* document, size_t index, MarklineCustomViewView* view);

typedef struct MarklineOptions {
    double width;
    double font_size;
    double line_height_multiple;
    const char* font_family; /* NULL selects the first registered family. */
    int32_t font_style;
    int32_t right_to_left;
    int32_t enable_math;
    int32_t alignment; /* MarklineAlignment; defaults to natural. */
    const MarklineCustomViewDefinition* custom_views;
    size_t custom_view_count; /* Borrowed only during a build/create call. ABI 7. */
} MarklineOptions;

/* Activation kinds: none=0, link=1, image=2, task=3. Strings/path are
 * borrowed until activation_release, independently of the source document. */
typedef struct MarklineActivationView {
    uint64_t sequence, generation;
    double x, y;
    int32_t target, parent, kind, origin, source_start, source_end;
    const char* url; size_t url_length;
    const char* label; size_t label_length;
    const char* task_mark; size_t task_mark_length;
    const int32_t* path; size_t path_count;
} MarklineActivationView;
typedef struct MarklineActionDecision {
    int32_t status; /* Ready=0, prevented=1, handled=2, unsupported=3, stale=4, invalid=5. */
    int32_t kind; /* Same activation kinds above. */
    int32_t should_execute;
} MarklineActionDecision;
/* target=-1 hits the supplied document/content point; >=0 addresses a target
 * (e.g. accessibility activation). origin: touch=0, accessibility=1, programmatic=2.
 * No hit returns OK with a NULL activation. Completion proposes an action only;
 * the host performs navigation/image opening/source edits. disposition:
 * continue=0, preventDefault=1, handled=2. Check against the CURRENT document. */
MARKLINE_API MarklineStatus markline_document_activate(const MarklineDocument* document,
    double x, double y, int32_t target, int32_t origin, MarklineActivation** activation);
/* Activate a published accessibility node by its reading identifier, without
 * guessing a point inside its possibly multiline/merged bounding rectangle.
 * Missing/nonactionable nodes produce no activation; negative ids are invalid. ABI 8 additive. */
MARKLINE_API MarklineStatus markline_document_activate_reading_node(const MarklineDocument* document,
    int32_t identifier, MarklineActivation** activation);
MARKLINE_API MarklineStatus markline_activation_view(const MarklineActivation* activation, MarklineActivationView* view);
MARKLINE_API MarklineStatus markline_document_complete_activation(const MarklineDocument* document,
    const MarklineActivation* activation, int32_t disposition, MarklineActionDecision* decision);
MARKLINE_API void markline_activation_release(MarklineActivation* activation);

typedef struct MarklineSummaryInfo {
    double content_height;
    size_t line_count; /* Total visual bands in the full document. */
    int32_t truncated;
} MarklineSummaryInfo;

/* Initialize before changing fields. Metrics are finite and nonnegative;
 * font scales must be positive. This is a per-build snapshot, never global. */
typedef struct MarklineInsets { double top, left, bottom, right; } MarklineInsets;
/* Declarative business-owned content. tag/id matches an allowed HTML card.
 * The engine does not extract Markdown from its opaque body. Insets reserve
 * host chrome around one real Markdown child. All input strings are copied. */
typedef struct MarklineContainerDefinition {
    const char* tag; const char* key; const char* region;
    const uint8_t* markdown; size_t markdown_length;
    MarklineInsets chrome_insets;
} MarklineContainerDefinition;
typedef struct MarklineContainerView {
    double x, y, width, height;
    double body_x, body_y, body_width, body_height; /* relative to the card */
    const char* tag; size_t tag_length;
    const char* key; size_t key_length;
    const char* region; size_t region_length;
    int32_t source_start, source_end;
} MarklineContainerView;
MARKLINE_API MarklineStatus markline_document_container_count(const MarklineDocument* document, size_t* count);
/* Borrowed strings survive until document_release. Hosts MUST mount chrome and
 * exclude the body rectangle from its painting, hit-testing and semantics. */
MARKLINE_API MarklineStatus markline_document_container(const MarklineDocument* document, size_t index, MarklineContainerView* view);

typedef struct MarklineLayoutStyle {
    double heading_font_scales[6];
    double heading_spacing_before, heading_spacing_after, paragraph_spacing, code_font_scale;
    int32_t code_line_numbers, code_language, code_copy_button, code_wrap_lines;
    double table_border_width;
    double quote_rule_width;
    double list_left_padding;
    double underline_width;
    double underline_bottom_padding_factor;
    double strike_through_width;
    MarklineInsets table_cell_insets;
    MarklineInsets quote_content_insets;
    MarklineInsets code_content_insets;
    /* Presence bits distinguish an omitted override from transparent ARGB=0.
     * colors: table bg/header/border, quote rule/text, code bg, link,
     * underline, strike-through, code line number. Syntax: plain, keyword,
     * string, comment, number, operator, type, function, property, preprocessor. */
    uint32_t color_mask, colors[10];
    uint32_t syntax_color_mask, syntax_colors[10];

} MarklineLayoutStyle;
MARKLINE_API MarklineStatus markline_document_build_containers(const MarklineEngine* engine,
    const MarklineOptions* options, const MarklineLayoutStyle* style,
    const MarklineContainerDefinition* containers, size_t count,
    const uint8_t* source, size_t length, MarklineDocument** document);
MARKLINE_API MarklineStatus markline_stream_create_containers(const MarklineEngine* engine,
    const MarklineOptions* options, const MarklineLayoutStyle* style,
    const MarklineContainerDefinition* containers, size_t count, MarklineStream** stream);
MARKLINE_API void markline_layout_style_init(MarklineLayoutStyle* style);
MARKLINE_API MarklineStatus markline_document_build_styled(const MarklineEngine* engine,
    const MarklineOptions* options, const MarklineLayoutStyle* style,
    const uint8_t* source, size_t length, MarklineDocument** document);
MARKLINE_API MarklineStatus markline_stream_create_styled(const MarklineEngine* engine,
    const MarklineOptions* options, const MarklineLayoutStyle* style, MarklineStream** stream);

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
 * Engines are immutable. Stream builds serialize, while scheduled ingestion and
 * controls may run during a build. Releasing an engine/stream must not overlap calls using that handle. Documents are retained
 * independently and remain valid after their engine/stream is released. */
MARKLINE_API uint32_t markline_abi_version(void);
MARKLINE_API void markline_options_init(MarklineOptions* options);
/* Device fonts on Apple/Android; other hosts return MARKLINE_INVALID_FONT.
 * Engine/documents retain font data. No platform view or UI thread required. */
MARKLINE_API MarklineStatus markline_engine_create_system(MarklineEngine** engine);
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
/* Worker query. line_limit=0 means unlimited. required includes the UTF-8 NUL.
 * NULL buffer with zero capacity queries size; metadata is returned either way.
 * Geometry and text come from the same immutable publication as selection. */
MARKLINE_API MarklineStatus markline_document_copy_summary(const MarklineDocument* document,
    size_t line_limit, MarklineSummaryInfo* info, char* buffer, size_t capacity, size_t* required);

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
/* Worker operation. Returns a separately owned publication at width [1, 32768].
 * Preserves source, captured style, container declarations, font options and the
 * streaming presentation boundary. Existing publications are never mutated. */
MARKLINE_API MarklineStatus markline_document_relayout(const MarklineDocument* document, double width, MarklineDocument** rebuilt);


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
// Replaces all declarations and republishes the current source as a new revision.
// Copies inputs before returning. On failure declarations/baseline remain intact;
// a failed build may consume a revision, but does not change the source or close the stream.
MARKLINE_API MarklineStatus markline_stream_update_containers(MarklineStream* stream,
    const MarklineContainerDefinition* containers, size_t count, MarklineStreamUpdate* update);
MARKLINE_API MarklineStatus markline_stream_finish(MarklineStream* stream, MarklineStreamUpdate* update);
/* Scheduled hosts ingest on their ordered input queue and render on one worker.
 * These reuse StreamRenderSession's policy; no worker waits for demand. Configure
 * before the first input. Policy: adaptive=0, coalesced=1, playback-buffered=2.
 * Do not interleave legacy append/replace/finish with scheduled submit/render. */
MARKLINE_API MarklineStatus markline_stream_configure_scheduling(MarklineStream* stream, int32_t policy, uint32_t interval_milliseconds);
/* kind: append=0, replace=1, finish=2. Receives input even while demand is false.
 * No parsing/layout occurs. Successful finish closes input but remains renderable. */
MARKLINE_API MarklineStatus markline_stream_submit(MarklineStream* stream, int32_t kind,
    const uint8_t* bytes, size_t length, uint64_t* revision);
/* decision: idle=0, ready=1, wait=2, demand-blocked=3. A wait supplies delay_ms. */
MARKLINE_API MarklineStatus markline_stream_next_build_decision(const MarklineStream* stream, int32_t* decision, uint32_t* delay_ms);
MARKLINE_API MarklineStatus markline_stream_set_build_demand(MarklineStream* stream, int32_t needed);
/* Worker operation. MarklineStatus reports API errors; render_status reports
 * published=0, stale=1, build-failed=2, closed=3, invalid-request=4. Nonpublished
 * results own no document. First content, replace and finish bypass demand gates.
 * The host checks next_build_decision before starting; rendering never sleeps. */
MARKLINE_API MarklineStatus markline_stream_render_revision(MarklineStream* stream, uint64_t revision,
    MarklineStreamUpdate* update, int32_t* render_status);
/* Check again on the UI runtime before delivering an async render result.
 * Replacement, cancellation or a newer publication can obsolete a worker result. */
MARKLINE_API MarklineStatus markline_stream_is_published_revision(const MarklineStream* stream, uint64_t revision, int32_t* published);
/* Invalidates pending/in-flight work; previously returned documents stay owned. */
MARKLINE_API MarklineStatus markline_stream_cancel(MarklineStream* stream);

MARKLINE_API void markline_stream_release(MarklineStream* stream);

#ifdef __cplusplus
}
#endif
#endif
