//
//  MarklineNapi.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Shared Native API subset; MARKLINE_NODE_HOST_TEST only enables host regressions.
#ifdef MARKLINE_NODE_HOST_TEST
#include <node_api.h>
#else
#include <napi/native_api.h>
#endif
#include "markline.h"
#include "PortableRenderAccess.h"
#include "CustomElementNapi.h"
#ifndef MARKLINE_NODE_HOST_TEST
#include "HarmonyGraphics.h"
#include "HarmonyRenderNode.h"
#include <arkui/native_node_napi.h>
#endif
#include <atomic>
#include <cstring>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace {
void check(napi_status status) { if (status != napi_ok) throw std::runtime_error("Native API operation failed"); }
void require(bool condition, const char* message) { if (!condition) throw std::invalid_argument(message); }
void nativeCheck(MarklineStatus status) {
    if (status != MARKLINE_OK) throw std::runtime_error("Markline status " + std::to_string(status));
}
napi_value string(napi_env env, const char* data, size_t size) {
    napi_value result; check(napi_create_string_utf8(env, data ? data : "", size, &result)); return result;
}
std::string string(napi_env env, napi_value value) {
    size_t size; check(napi_get_value_string_utf8(env, value, nullptr, 0, &size));
    std::vector<char> data(size + 1); check(napi_get_value_string_utf8(env, value, data.data(), data.size(), &size));
    return std::string(data.data(), size);
}
napi_value property(napi_env env, napi_value value, const char* name) {
    napi_value result; check(napi_get_named_property(env, value, name, &result)); return result;
}
bool has(napi_env env, napi_value value, const char* name) {
    bool result; check(napi_has_named_property(env, value, name, &result));
    if (!result) return false;
    // ArkTS wrappers preserve optional fields as explicit undefined properties.
    // Treat these like omitted fields; explicit null and wrong types still fail.
    napi_valuetype type; check(napi_typeof(env, property(env, value, name), &type));
    return type != napi_undefined;
}
void set(napi_env env, napi_value object, const char* name, napi_value value) { check(napi_set_named_property(env, object, name, value)); }
napi_value number(napi_env env, double value) { napi_value out; check(napi_create_double(env, value, &out)); return out; }
double number(napi_env env, napi_value value) { double out; check(napi_get_value_double(env, value, &out)); return out; }
bool boolean(napi_env env, napi_value value) { bool out; check(napi_get_value_bool(env, value, &out)); return out; }
napi_value boolean(napi_env env, bool value) { napi_value out; check(napi_get_boolean(env, value, &out)); return out; }
napi_value object(napi_env env) { napi_value out; check(napi_create_object(env, &out)); return out; }
napi_value undefined(napi_env env) { napi_value out; check(napi_get_undefined(env, &out)); return out; }
std::vector<napi_value> arguments(napi_env env, napi_callback_info info, size_t expected) {
    std::vector<napi_value> args(expected); size_t size = expected;
    check(napi_get_cb_info(env, info, &size, args.data(), nullptr, nullptr));
    require(size == expected, "Incorrect argument count"); return args;
}
template<class F> napi_value guarded(napi_env env, F action) {
    try { return action(); } catch (const std::exception& error) {
        bool pending = false; napi_is_exception_pending(env, &pending);
        if (!pending) napi_throw_error(env, nullptr, error.what());
        return nullptr;
    } catch (...) { napi_throw_error(env, nullptr, "Unknown native error"); return nullptr; }
}

#ifndef MARKLINE_NODE_HOST_TEST
struct NativeNodeOwner {
    napi_env env = nullptr;
    napi_ref content = nullptr;
    std::unique_ptr<md::HarmonyRenderNode> node;
    ~NativeNodeOwner() {
        node.reset();
        if (content) napi_delete_reference(env, content);
    }
};
#endif
struct Resource;
using Owner = std::shared_ptr<Resource>;
struct PaintBatch {
    Owner document;
    uint32_t foreground = 0;
    bool playback = false;
    size_t reused = 0;
    // Previous indices only. Never retain a JS value or an older batch on a worker.
    std::vector<uint32_t> readingSources;
    size_t previousReadingCount = 0;
    std::vector<Owner> layers;
    std::vector<uint8_t> reusedBlocks;
};
enum class Kind { PaintBatch, Engine, Document, Stream, Paint, Search, Selection, Activation
#ifndef MARKLINE_NODE_HOST_TEST
    , NativePaint, NativeNode
#endif
};
struct Resource {
    Resource(Kind kind, void* pointer) : kind(kind), pointer(pointer) {}
    ~Resource() {
        switch (kind) {
            case Kind::PaintBatch: delete static_cast<PaintBatch*>(pointer); break;
            case Kind::Engine: markline_engine_release(static_cast<MarklineEngine*>(pointer)); break;
            case Kind::Document: markline_document_release(static_cast<MarklineDocument*>(pointer)); break;
            case Kind::Stream: markline_stream_release(static_cast<MarklineStream*>(pointer)); break;
            case Kind::Paint: markline_paint_list_release(static_cast<MarklinePaintList*>(pointer)); break;
            case Kind::Search: markline_search_results_release(static_cast<MarklineSearchResults*>(pointer)); break;
            case Kind::Activation: markline_activation_release(static_cast<MarklineActivation*>(pointer)); break;
            case Kind::Selection: markline_selection_release(static_cast<MarklineSelection*>(pointer)); break;
#ifndef MARKLINE_NODE_HOST_TEST
            case Kind::NativePaint: delete static_cast<md::HarmonyGraphics*>(pointer); break;
            case Kind::NativeNode: delete static_cast<NativeNodeOwner*>(pointer); break;
#endif
        }
    }
    Kind kind;
    void* pointer;
    std::atomic<bool> busy{false};
};
Owner adopt(Kind kind, void* pointer) {
    Resource guard(kind, pointer);
    auto owner = std::make_shared<Resource>(kind, pointer);
    guard.pointer = nullptr;
    return owner;
}
template<class T> T integer(napi_env env, napi_value value) {
    const double input = number(env, value);
    require(std::isfinite(input) && std::floor(input) == input &&
        input >= static_cast<double>(std::numeric_limits<T>::lowest()) &&
        input <= static_cast<double>(std::numeric_limits<T>::max()), "Integer argument is out of range");
    return static_cast<T>(input);
}
const napi_type_tag resourceTag{0x4d61726b6c696e65ULL, 0x506f727461626c65ULL};
Owner* unwrap(napi_env env, napi_value value) {
    bool tagged = false; check(napi_check_object_type_tag(env, value, &resourceTag, &tagged));
    require(tagged, "Expected a Markline resource");
    void* data; check(napi_unwrap(env, value, &data)); require(data, "Missing Markline resource");
    return static_cast<Owner*>(data);
}
Owner get(napi_env env, napi_value value, Kind kind) {
    const auto owner = *unwrap(env, value);
    require(owner && owner->kind == kind, "Disposed resource or wrong resource kind"); return owner;
}
napi_value wrap(napi_env env, Owner resource) {
    auto value = object(env); std::unique_ptr<Owner> owner(new Owner(std::move(resource)));
    check(napi_type_tag_object(env, value, &resourceTag));
    check(napi_wrap(env, value, owner.get(), [](napi_env, void* data, void*) { delete static_cast<Owner*>(data); }, nullptr, nullptr));
    owner.release(); return value;
}
enum class Operation { PaintBatch, NativePaint, CreateEngine, Build, CreateStream, Append, Replace, Finish, UpdateCustomElements, Paint, RebuildResources, Relayout, Headings, Search, PreparePlayback, Selection, Summary, RenderRevision };
struct Job {
    Operation operation;
    napi_async_work work = nullptr;
    napi_deferred deferred = nullptr;
    Owner input, result, previous;
    bool playback = false;
    std::unordered_set<std::string> hidden;
    std::vector<md::HarfBuzzFontBlob> fonts;
    std::vector<markline_harmony::CustomElementInput> customElements;
    MarklineOptions options{};
    MarklineLayoutStyle style{};
    bool hasStyle = false;
    std::string family, source, error;
    uint64_t revision = 0;
    int32_t renderStatus = 0;
    bool finalUpdate = false, holdsStream = false;
    int32_t block = -1, pinned = 0, layer = 0;
    uint32_t foreground = 0xff1f2937;
    size_t limit = 1000;
    bool caseSensitive = true;
    double anchorX = 0, anchorY = 0, focusX = 0, focusY = 0;
    int32_t selectionMode = MARKLINE_SELECT_WORD, clampSelection = 0;
    std::vector<MarklineHeadingView> headings;
    MarklineSummaryInfo summary{};
    std::vector<char> summaryText;
    ~Job() { if (holdsStream && input) input->busy.store(false); }
};
// A job borrows only the immediately preceding snapshot. Reusing a layer shares
// the immutable recording, never a chain of snapshots or global message state.
Owner prepareLayer(MarklineDocument* document, int32_t block, bool pinned, uint32_t foreground, int32_t layer) {
#ifdef MARKLINE_NODE_HOST_TEST
    MarklinePaintList* list = nullptr;
    nativeCheck(markline_document_create_paint_list(document, block, pinned, layer, foreground, &list));
    return adopt(Kind::Paint, list);
#else
    auto publication = md::portableRenderPublication(document, block, pinned, layer);
    std::unique_ptr<md::HarmonyGraphics> graphics(new md::HarmonyGraphics(std::move(publication), foreground));
    if (!graphics->prepare().publishable) throw std::runtime_error("Native drawing publication rejected");
    return adopt(Kind::NativePaint, graphics.release());
#endif
}

bool sameBlock(const MarklineBlockView& a, const MarklineBlockView& b) {
    return a.identifier_length && a.identifier_length == b.identifier_length &&
        std::memcmp(a.identifier, b.identifier, a.identifier_length) == 0 && a.kind == b.kind &&
        a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height &&
        a.content_width == b.content_width && a.content_height == b.content_height &&
        a.pinned_leading_width == b.pinned_leading_width && a.header_height == b.header_height;
}

bool reusablePlan(MarklineDocument* current, MarklineDocument* previous, int32_t index, bool pinned) {
    // Compare the complete plan before splitting it into playback layers. A
    // resource-backed command may change pixels without changing geometry.
    const auto a = md::portableRenderPublication(current, index, pinned, 0);
    const auto b = md::portableRenderPublication(previous, index, pinned, 0);
    if (a.fonts != b.fonts || a.plan->commands.size() != b.plan->commands.size() ||
        a.plan->layoutWidth != b.plan->layoutWidth || a.plan->fontName != b.plan->fontName ||
        a.plan->fontSize != b.plan->fontSize || !a.plan->validationForPaint().ready()) return false;
    for (size_t i = 0; i < a.plan->commands.size(); ++i) {
        const auto& x = a.plan->commands.publishedAt(i);
        const auto& y = b.plan->commands.publishedAt(i);
        if (x.type != y.type || x.payload.platformView || y.payload.platformView ||
            x.payload.resourceSizing || y.payload.resourceSizing ||
            x.type == md::FrameRenderCommandType::DrawCustomView) return false;
    }
    const auto damage = a.plan->damageFrom(*b.plan);
    return damage.width == 0 && damage.height == 0;
}

bool sameReadingNode(const MarklineAccessibilityNodeView& a, const MarklineAccessibilityNodeView& b) {
    const auto same = [](const char* x, size_t nx, const char* y, size_t ny) {
        return nx == ny && (nx == 0 || std::memcmp(x, y, nx) == 0);
    };
    return a.identifier == b.identifier && a.role == b.role && a.heading_level == b.heading_level &&
        a.checked == b.checked && a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height &&
        same(a.label, a.label_length, b.label, b.label_length) &&
        same(a.url, a.url_length, b.url, b.url_length) &&
        same(a.block_identifier, a.block_identifier_length, b.block_identifier, b.block_identifier_length);
}

// The append-only document check belongs to the caller. A stable identifier can
// still move or change its meaning, for example when the final link closes.
void prepareReadingReuse(PaintBatch& batch, MarklineDocument* document, size_t count, MarklineDocument* old) {
    if (!old || !count || count >= UINT32_MAX) return;
    size_t priorCount = 0;
    nativeCheck(markline_document_accessibility_count(old, &priorCount));
    if (!priorCount || priorCount >= UINT32_MAX) return;
    std::unordered_map<int32_t, uint32_t> indices;
    indices.reserve(priorCount);
    for (uint32_t i = 0; i < priorCount; ++i) {
        MarklineAccessibilityNodeView n{};
        nativeCheck(markline_document_accessibility_node(old, i, &n));
        if (!indices.emplace(n.identifier, i).second) return;
    }
    std::unordered_set<int32_t> seen;
    seen.reserve(count);
    std::vector<uint32_t> sources(count, UINT32_MAX);
    for (size_t i = 0; i < count; ++i) {
        MarklineAccessibilityNodeView n{}, prior{};
        nativeCheck(markline_document_accessibility_node(document, i, &n));
        if (!seen.insert(n.identifier).second) return;
        const auto pos = indices.find(n.identifier);
        if (pos == indices.end()) continue;
        nativeCheck(markline_document_accessibility_node(old, pos->second, &prior));
        if (sameReadingNode(n, prior)) sources[i] = pos->second;
    }
    batch.previousReadingCount = priorCount;
    batch.readingSources = std::move(sources);
}

void prepareBatch(Job& job) {
    auto* document = static_cast<MarklineDocument*>(job.input->pointer);
    const auto* previous = job.previous ? static_cast<const PaintBatch*>(job.previous->pointer) : nullptr;
    const bool single = job.block >= 0;
    size_t count = 0;
    nativeCheck(markline_document_block_count(document, &count));
    require(count <= static_cast<size_t>(INT32_MAX / 4) && (!single || static_cast<size_t>(job.block) < count),
            "Invalid paint block");
    std::unique_ptr<PaintBatch> batch(new PaintBatch);
    batch->document = job.input;
    batch->foreground = job.foreground;
    batch->playback = job.playback;
    // main, then body / pinned / background / pinned background per block.
    batch->layers.resize(1 + 4 * (single ? 1 : count));
    MarklineDocument* old = nullptr;
    if (!single) {
        if (previous && previous->foreground == job.foreground && previous->playback == job.playback) {
            auto* candidate = static_cast<MarklineDocument*>(previous->document->pointer);
            int32_t extends = 0;
            nativeCheck(markline_document_source_extends(document, candidate, &extends));
            if (extends) old = candidate;
        }
        if (job.playback) nativeCheck(markline_document_prepare_playback(document));
        batch->layers[0] = prepareLayer(document, -1, false, job.foreground, 0);
        size_t readingCount = 0;
        nativeCheck(markline_document_accessibility_count(document, &readingCount));
        prepareReadingReuse(*batch, document, readingCount, old);
    }
    if (old) batch->reusedBlocks.resize(count);
    for (size_t i = 0; i < (single ? 1 : count); ++i) {
        const int32_t index = single ? job.block : static_cast<int32_t>(i);
        MarklineBlockView info{}, prior{};
        nativeCheck(markline_document_block(document, index, &info));
        const size_t base = 1 + 4 * i;
        const bool deferred = old && !job.hidden.empty() && info.identifier_length &&
            job.hidden.count(std::string(info.identifier, info.identifier_length));
        bool match = old && base < previous->layers.size() && bool(previous->layers[base]) == !deferred;
        if (match) {
            nativeCheck(markline_document_block(old, index, &prior));
            match = sameBlock(info, prior);
        }
        // A deferred slot has geometry but no recording. ArkTS also verifies
        // that it has not materialized independently since this batch was made.
        if (deferred) {
            batch->reusedBlocks[i] = match;
            continue;
        }
        bool complete = match;
        for (size_t pin = 0; pin < (info.pinned_leading_width > 0 ? 2u : 1u); ++pin) {
            const bool reuse = match && reusablePlan(document, old, index, pin != 0);
            for (size_t bg = 0; bg < (job.playback ? 2u : 1u); ++bg) {
                const size_t slot = base + pin + 2 * bg;
                if (reuse && previous->layers[slot]) {
                    batch->layers[slot] = previous->layers[slot];
                    ++batch->reused;
                } else {
                    complete = false;
                    batch->layers[slot] = prepareLayer(document, index, pin != 0, job.foreground,
                        job.playback ? (bg ? 1 : 2) : 0);
                }
            }
        }
        if (complete) batch->reusedBlocks[i] = 1;
    }
    job.result = adopt(Kind::PaintBatch, batch.release());
}

template<class T> napi_value array(napi_env env, napi_typedarray_type type, const std::vector<T>& source);
napi_value paintBatchValue(napi_env env, const Owner& owner) {
    const auto& batch = *static_cast<const PaintBatch*>(owner->pointer);
    napi_value layers, empty;
    check(napi_get_null(env, &empty));
    check(napi_create_array_with_length(env, batch.layers.size(), &layers));
    for (size_t i = 0; i < batch.layers.size(); ++i) {
        check(napi_set_element(env, layers, i, batch.layers[i] ? wrap(env, batch.layers[i]) : empty));
    }
    auto result = object(env);
    set(env, result, "layers", layers);
    set(env, result, "cache", wrap(env, owner));
    set(env, result, "reusedBlocks", array(env, napi_uint8_array, batch.reusedBlocks));
    set(env, result, "reused", number(env, static_cast<double>(batch.reused)));
    return result;
}

void execute(napi_env, void* context) {
    auto& job = *static_cast<Job*>(context);
    try {
        switch (job.operation) {
            case Operation::CreateEngine: {
                // ArkTS input was snapshotted before scheduling. Transfer that
                // buffer rather than copying it again through the borrowed C ABI.
                MarklineEngine* out = md::portableEngineFromFonts(std::move(job.fonts));
                nativeCheck(out ? MARKLINE_OK : MARKLINE_INVALID_FONT);
                job.result = adopt(Kind::Engine, out); break;
            }
            case Operation::Build: {
                MarklineDocument* out = nullptr;
                const auto elements=markline_harmony::elementDefinitions(job.customElements);job.options.custom_elements=elements.data();job.options.custom_element_count=elements.size();
                nativeCheck(markline_document_build_styled(static_cast<MarklineEngine*>(job.input->pointer), &job.options, job.hasStyle ? &job.style : nullptr,
                    reinterpret_cast<const uint8_t*>(job.source.data()), job.source.size(), &out));
                job.result = adopt(Kind::Document, out); break;
            }
            case Operation::RebuildResources: case Operation::Relayout: {
                MarklineDocument* out = nullptr;
                nativeCheck(job.operation == Operation::Relayout ? markline_document_relayout(static_cast<MarklineDocument*>(job.input->pointer), job.options.width, &out) :
                    markline_document_rebuild_resources(static_cast<MarklineDocument*>(job.input->pointer), &out));
                job.result = adopt(Kind::Document, out); break;
            }
            case Operation::PreparePlayback: {
                nativeCheck(markline_document_prepare_playback(static_cast<MarklineDocument*>(job.input->pointer)));
                break;
            }
            case Operation::Summary: {
                auto* document = static_cast<MarklineDocument*>(job.input->pointer);
                size_t required = 0;
                nativeCheck(markline_document_copy_summary(document, job.limit, &job.summary, nullptr, 0, &required));
                job.summaryText.resize(required);
                nativeCheck(markline_document_copy_summary(document, job.limit, &job.summary, job.summaryText.data(), required, &required));
                break;
            }
            case Operation::Headings: {
                auto* document = static_cast<MarklineDocument*>(job.input->pointer);
                size_t count = 0; nativeCheck(markline_document_heading_count(document, &count));
                job.headings.resize(count);
                for (size_t i = 0; i < count; ++i) nativeCheck(markline_document_heading(document, i, &job.headings[i]));
                break;
            }
            case Operation::Selection: {
                MarklineSelection* out = nullptr;
                nativeCheck(markline_document_select(static_cast<MarklineDocument*>(job.input->pointer),
                    job.anchorX, job.anchorY, job.focusX, job.focusY, job.selectionMode, job.clampSelection, &out));
                job.result = adopt(Kind::Selection, out); break;
            }
            case Operation::Search: {
                MarklineSearchResults* out = nullptr;
                nativeCheck(markline_document_find_text(static_cast<MarklineDocument*>(job.input->pointer),
                    reinterpret_cast<const uint8_t*>(job.source.data()), job.source.size(), job.caseSensitive ? 1 : 0, job.limit, &out));
                job.result = adopt(Kind::Search, out); break;
            }
            case Operation::CreateStream: {
                MarklineStream* out = nullptr;
                const auto elements=markline_harmony::elementDefinitions(job.customElements);job.options.custom_elements=elements.data();job.options.custom_element_count=elements.size();
                nativeCheck(md::portableCreateStream(static_cast<MarklineEngine*>(job.input->pointer), &job.options,
                    job.hasStyle ? &job.style : nullptr, job.playback, &out));
                job.result = adopt(Kind::Stream, out); break;
            }
            case Operation::Append: case Operation::Replace: case Operation::Finish: case Operation::UpdateCustomElements: {
                auto* stream = static_cast<MarklineStream*>(job.input->pointer);
                MarklineStreamUpdate out{};
                const auto elements=markline_harmony::elementDefinitions(job.customElements);
                const auto* data = reinterpret_cast<const uint8_t*>(job.source.data());
                nativeCheck(job.operation == Operation::UpdateCustomElements ? markline_stream_update_custom_elements(stream, elements.data(), elements.size(), &out) :
                    job.operation == Operation::Finish ? markline_stream_finish(stream, &out) :
                    job.operation == Operation::Append ? markline_stream_append(stream, data, job.source.size(), &out) :
                    markline_stream_replace(stream, data, job.source.size(), &out));
                job.result = adopt(Kind::Document, out.document);
                job.revision = out.revision; job.finalUpdate = out.final_update != 0; break;
            }
            case Operation::RenderRevision: {
                MarklineStreamUpdate out{};
                nativeCheck(markline_stream_render_revision(static_cast<MarklineStream*>(job.input->pointer), job.revision, &out, &job.renderStatus));
                if (out.document) job.result = adopt(Kind::Document, out.document);
                job.revision = out.revision; job.finalUpdate = out.final_update != 0; break;
            }
            case Operation::PaintBatch: prepareBatch(job); break;
            case Operation::NativePaint: {
                auto* document = static_cast<MarklineDocument*>(job.input->pointer);
                job.result = prepareLayer(document, job.block, job.pinned != 0, job.foreground, job.layer);
                if (job.block == -1) {
                    size_t count = 0;
                    nativeCheck(markline_document_accessibility_count(document, &count));
                }
                break;
            }
            case Operation::Paint: {
                MarklinePaintList* out = nullptr;
                nativeCheck(markline_document_create_paint_list(static_cast<MarklineDocument*>(job.input->pointer),
                    job.block, job.pinned, job.layer, job.foreground, &out));
                job.result = adopt(Kind::Paint, out);
                // Prepare reading geometry on this worker before the UI copies it.
                if (job.block == -1) {
                    size_t count = 0;
                    nativeCheck(markline_document_accessibility_count(static_cast<MarklineDocument*>(job.input->pointer), &count));
                }
                break;
            }
        }
    } catch (const std::exception& error) { job.error = error.what(); }
    catch (...) { job.error = "Unknown native worker error"; }
}
napi_value headingValues(napi_env env, const std::vector<MarklineHeadingView>& headings) {
    napi_value out; check(napi_create_array_with_length(env, headings.size(), &out));
    for (size_t i = 0; i < headings.size(); ++i) {
        const auto& h = headings[i]; auto value = object(env);
        set(env, value, "identifier", string(env, h.identifier, h.identifier_length));
        set(env, value, "title", string(env, h.title, h.title_length));
        set(env, value, "level", number(env, h.level));
        set(env, value, "sourceStart", number(env, h.source_start)); set(env, value, "sourceEnd", number(env, h.source_end));
        set(env, value, "frame", array(env, napi_float64_array, std::vector<double>{h.x,h.y,h.width,h.height}));
        check(napi_set_element(env, out, i, value));
    }
    return out;
}
napi_value searchValues(napi_env env, const MarklineSearchResults* results) {
    size_t count = 0; nativeCheck(markline_search_results_count(results, &count));
    napi_value out; check(napi_create_array_with_length(env, count, &out));
    for (size_t i = 0; i < count; ++i) {
        MarklineSearchMatchView m{}; nativeCheck(markline_search_result(results, i, &m));
        auto value = object(env);
        set(env, value, "text", string(env, m.text, m.text_length));
        set(env, value, "sourceStart", number(env, m.source_start)); set(env, value, "sourceEnd", number(env, m.source_end));
        napi_value fragments; check(napi_create_array_with_length(env, m.fragment_count, &fragments));
        for (size_t j = 0; j < m.fragment_count; ++j) {
            MarklineTextFragmentView f{}; nativeCheck(markline_search_result_fragment(results, i, j, &f));
            auto fragment = object(env);
            set(env, fragment, "frame", array(env, napi_float64_array, std::vector<double>{f.x,f.y,f.width,f.height}));
            set(env, fragment, "block", string(env, f.block_identifier, f.block_identifier_length));
            set(env, fragment, "sourceStart", number(env, f.source_start)); set(env, fragment, "sourceEnd", number(env, f.source_end));
            check(napi_set_element(env, fragments, j, fragment));
        }
        set(env, value, "fragments", fragments); check(napi_set_element(env, out, i, value));
    }
    return out;
}
napi_value selectionPosition(napi_env env, const MarklineSelectionPositionView& p) {
    auto out = object(env);
    set(env, out, "frame", array(env, napi_float64_array, std::vector<double>{p.x,p.y,p.width,p.height}));
    set(env, out, "block", string(env,p.block_identifier,p.block_identifier_length));
    set(env, out, "sourceRegion", string(env,p.source_region_identifier,p.source_region_identifier_length));
    set(env, out, "sourceOffset", number(env,p.source_offset)); set(env, out, "regionOffset", number(env,p.region_offset));
    set(env, out, "affinity", number(env,p.affinity)); set(env, out, "rightToLeft", boolean(env,p.right_to_left != 0));
    return out;
}
napi_value selectionValues(napi_env env, const MarklineSelection* selection) {
    MarklineSelectionView s{}; nativeCheck(markline_selection_view(selection, &s));
    auto out = object(env);
    set(env,out,"valid",boolean(env,s.valid != 0)); set(env,out,"backward",boolean(env,s.backward != 0));
    set(env,out,"text",string(env,s.text,s.text_length));
    set(env,out,"sourceStart",number(env,s.source_start)); set(env,out,"sourceEnd",number(env,s.source_end));
    set(env,out,"start",selectionPosition(env,s.start)); set(env,out,"end",selectionPosition(env,s.end));
    napi_value fragments; check(napi_create_array_with_length(env,s.fragment_count,&fragments));
    for (size_t i = 0; i < s.fragment_count; ++i) {
        MarklineTextFragmentView f{}; nativeCheck(markline_selection_fragment(selection,i,&f));
        auto value = object(env);
        set(env,value,"frame",array(env,napi_float64_array,std::vector<double>{f.x,f.y,f.width,f.height}));
        set(env,value,"block",string(env,f.block_identifier,f.block_identifier_length));
        set(env,value,"sourceStart",number(env,f.source_start)); set(env,value,"sourceEnd",number(env,f.source_end));
        check(napi_set_element(env,fragments,i,value));
    }
    set(env,out,"fragments",fragments); return out;
}
napi_value summaryValues(napi_env env, const Job& job) {
    auto out = object(env);
    set(env, out, "text", string(env, job.summaryText.data(), job.summaryText.size() - 1));
    set(env, out, "contentHeight", number(env, job.summary.content_height));
    set(env, out, "lineCount", number(env, static_cast<double>(job.summary.line_count)));
    set(env, out, "truncated", boolean(env, job.summary.truncated != 0));
    return out;
}
void complete(napi_env env, napi_status status, void* context) {
    std::unique_ptr<Job> job(static_cast<Job*>(context));
    // Clear busy before resolving: promise callbacks may submit the next chunk.
    if (job->holdsStream) { job->input->busy.store(false); job->holdsStream = false; }
    try {
        require(status == napi_ok, "Native work was cancelled");
        require(job->error.empty(), job->error.c_str());
        if (job->operation == Operation::RenderRevision && job->renderStatus == 0) {
            int32_t published=0;
            nativeCheck(markline_stream_is_published_revision(static_cast<MarklineStream*>(job->input->pointer),job->revision,&published));
            if (!published) { job->result.reset();job->renderStatus=1; }
        }
        auto value = job->operation == Operation::PaintBatch ? paintBatchValue(env, job->result) :
            job->operation == Operation::PreparePlayback ? undefined(env) :
            job->operation == Operation::Summary ? summaryValues(env, *job) :
            job->operation == Operation::Headings ? headingValues(env, job->headings) :
            job->operation == Operation::Selection ? selectionValues(env, static_cast<MarklineSelection*>(job->result->pointer)) :
            job->operation == Operation::Search ? searchValues(env, static_cast<MarklineSearchResults*>(job->result->pointer)) : job->result ? wrap(env, job->result) : undefined(env);
        if (job->operation == Operation::Append || job->operation == Operation::Replace || job->operation == Operation::Finish || job->operation == Operation::UpdateCustomElements) {
            auto update = object(env); set(env, update, "document", value);
            set(env, update, "revision", number(env, static_cast<double>(job->revision)));
            set(env, update, "finalUpdate", boolean(env, job->finalUpdate)); value = update;
        }
        if (job->operation == Operation::RenderRevision) {
            auto update = object(env); napi_value document;
            if (job->result) document = value; else check(napi_get_null(env, &document));
            set(env, update, "document", document);
            set(env, update, "revision", number(env, static_cast<double>(job->revision)));
            set(env, update, "finalUpdate", boolean(env, job->finalUpdate));
            set(env, update, "status", number(env, job->renderStatus)); value = update;
        }
        check(napi_resolve_deferred(env, job->deferred, value));
    } catch (const std::exception& error) {
        napi_value message = nullptr, value = nullptr;
        napi_create_string_utf8(env, error.what(), NAPI_AUTO_LENGTH, &message);
        napi_create_error(env, nullptr, message, &value); napi_reject_deferred(env, job->deferred, value);
    } catch (...) {
        napi_value message = nullptr, value = nullptr;
        napi_create_string_utf8(env, "Native completion failed", NAPI_AUTO_LENGTH, &message);
        napi_create_error(env, nullptr, message, &value); napi_reject_deferred(env, job->deferred, value);
    }
    napi_delete_async_work(env, job->work);
}
napi_value submit(napi_env env, std::unique_ptr<Job> job) {
    napi_value promise;
    check(napi_create_promise(env, &job->deferred, &promise));
    check(napi_create_async_work(env, nullptr, string(env, "Markline", 8), execute, complete, job.get(), &job->work));
    auto status = napi_queue_async_work(env, job->work);
    if (status != napi_ok) { napi_delete_async_work(env, job->work); check(status); }
    job.release(); return promise;
}
void readInsets(napi_env env, napi_value value, MarklineInsets& insets) {
    if (has(env,value,"top")) insets.top=number(env,property(env,value,"top"));
    if (has(env,value,"left")) insets.left=number(env,property(env,value,"left"));
    if (has(env,value,"bottom")) insets.bottom=number(env,property(env,value,"bottom"));
    if (has(env,value,"right")) insets.right=number(env,property(env,value,"right"));
}
void readStyle(napi_env env, napi_value value, Job& job) {
    markline_layout_style_init(&job.style); job.hasStyle = true;
    if (has(env,value,"tableBackgroundColor")) { job.style.color_mask |= 1u << 0; job.style.colors[0]=integer<uint32_t>(env,property(env,value,"tableBackgroundColor")); }
    if (has(env,value,"tableHeaderBackgroundColor")) { job.style.color_mask |= 1u << 1; job.style.colors[1]=integer<uint32_t>(env,property(env,value,"tableHeaderBackgroundColor")); }
    if (has(env,value,"tableBorderColor")) { job.style.color_mask |= 1u << 2; job.style.colors[2]=integer<uint32_t>(env,property(env,value,"tableBorderColor")); }
    if (has(env,value,"quoteRuleColor")) { job.style.color_mask |= 1u << 3; job.style.colors[3]=integer<uint32_t>(env,property(env,value,"quoteRuleColor")); }
    if (has(env,value,"quoteForegroundColor")) { job.style.color_mask |= 1u << 4; job.style.colors[4]=integer<uint32_t>(env,property(env,value,"quoteForegroundColor")); }
    if (has(env,value,"codeBackgroundColor")) { job.style.color_mask |= 1u << 5; job.style.colors[5]=integer<uint32_t>(env,property(env,value,"codeBackgroundColor")); }
    if (has(env,value,"linkColor")) { job.style.color_mask |= 1u << 6; job.style.colors[6]=integer<uint32_t>(env,property(env,value,"linkColor")); }
    if (has(env,value,"underlineColor")) { job.style.color_mask |= 1u << 7; job.style.colors[7]=integer<uint32_t>(env,property(env,value,"underlineColor")); }
    if (has(env,value,"strikeThroughColor")) { job.style.color_mask |= 1u << 8; job.style.colors[8]=integer<uint32_t>(env,property(env,value,"strikeThroughColor")); }
    if (has(env,value,"codeLineNumberColor")) { job.style.color_mask |= 1u << 9; job.style.colors[9]=integer<uint32_t>(env,property(env,value,"codeLineNumberColor")); }
    if (has(env,value,"codePlainColor")) { job.style.syntax_color_mask |= 1u << 0; job.style.syntax_colors[0]=integer<uint32_t>(env,property(env,value,"codePlainColor")); }
    if (has(env,value,"codeKeywordColor")) { job.style.syntax_color_mask |= 1u << 1; job.style.syntax_colors[1]=integer<uint32_t>(env,property(env,value,"codeKeywordColor")); }
    if (has(env,value,"codeStringColor")) { job.style.syntax_color_mask |= 1u << 2; job.style.syntax_colors[2]=integer<uint32_t>(env,property(env,value,"codeStringColor")); }
    if (has(env,value,"codeCommentColor")) { job.style.syntax_color_mask |= 1u << 3; job.style.syntax_colors[3]=integer<uint32_t>(env,property(env,value,"codeCommentColor")); }
    if (has(env,value,"codeNumberColor")) { job.style.syntax_color_mask |= 1u << 4; job.style.syntax_colors[4]=integer<uint32_t>(env,property(env,value,"codeNumberColor")); }
    if (has(env,value,"codeOperatorColor")) { job.style.syntax_color_mask |= 1u << 5; job.style.syntax_colors[5]=integer<uint32_t>(env,property(env,value,"codeOperatorColor")); }
    if (has(env,value,"codeTypeColor")) { job.style.syntax_color_mask |= 1u << 6; job.style.syntax_colors[6]=integer<uint32_t>(env,property(env,value,"codeTypeColor")); }
    if (has(env,value,"codeFunctionColor")) { job.style.syntax_color_mask |= 1u << 7; job.style.syntax_colors[7]=integer<uint32_t>(env,property(env,value,"codeFunctionColor")); }
    if (has(env,value,"codePropertyColor")) { job.style.syntax_color_mask |= 1u << 8; job.style.syntax_colors[8]=integer<uint32_t>(env,property(env,value,"codePropertyColor")); }
    if (has(env,value,"codePreprocessorColor")) { job.style.syntax_color_mask |= 1u << 9; job.style.syntax_colors[9]=integer<uint32_t>(env,property(env,value,"codePreprocessorColor")); }

    if (has(env,value,"tableBorderWidth")) job.style.table_border_width=number(env,property(env,value,"tableBorderWidth"));
    if (has(env,value,"quoteRuleWidth")) job.style.quote_rule_width=number(env,property(env,value,"quoteRuleWidth"));
    if (has(env,value,"listLeftPadding")) job.style.list_left_padding=number(env,property(env,value,"listLeftPadding"));
    if (has(env,value,"underlineWidth")) job.style.underline_width=number(env,property(env,value,"underlineWidth"));
    if (has(env,value,"underlineBottomPaddingFactor")) job.style.underline_bottom_padding_factor=number(env,property(env,value,"underlineBottomPaddingFactor"));
    if (has(env,value,"strikeThroughWidth")) job.style.strike_through_width=number(env,property(env,value,"strikeThroughWidth"));
    if (has(env,value,"tableCellInsets")) readInsets(env,property(env,value,"tableCellInsets"),job.style.table_cell_insets);
    if (has(env,value,"quoteContentInsets")) readInsets(env,property(env,value,"quoteContentInsets"),job.style.quote_content_insets);
    if (has(env,value,"codeContentInsets")) readInsets(env,property(env,value,"codeContentInsets"),job.style.code_content_insets);

    if (has(env,value,"headingFontScales")) {
        auto scales=property(env,value,"headingFontScales"); uint32_t count=0;
        check(napi_get_array_length(env,scales,&count)); require(count==6,"Six heading levels required");
        for (uint32_t i=0;i<6;++i) { napi_value item; check(napi_get_element(env,scales,i,&item)); job.style.heading_font_scales[i]=number(env,item); }
    }
    if (has(env,value,"headingSpacingBefore")) job.style.heading_spacing_before=number(env,property(env,value,"headingSpacingBefore"));
    if (has(env,value,"headingSpacingAfter")) job.style.heading_spacing_after=number(env,property(env,value,"headingSpacingAfter"));
    if (has(env,value,"paragraphSpacing")) job.style.paragraph_spacing=number(env,property(env,value,"paragraphSpacing"));
    if (has(env,value,"codeFontScale")) job.style.code_font_scale=number(env,property(env,value,"codeFontScale"));
    if (has(env,value,"codeLineNumbers")) job.style.code_line_numbers=boolean(env,property(env,value,"codeLineNumbers"));
    if (has(env,value,"codeLanguage")) job.style.code_language=boolean(env,property(env,value,"codeLanguage"));
    if (has(env,value,"codeCopyButton")) job.style.code_copy_button=boolean(env,property(env,value,"codeCopyButton"));
    if (has(env,value,"codeWrapLines")) job.style.code_wrap_lines=boolean(env,property(env,value,"codeWrapLines"));
}
void options(napi_env env, napi_value value, Job& job) {
    markline_options_init(&job.options);
    if(has(env,value,"customElements")) job.customElements=markline_harmony::readCustomElements(env,property(env,value,"customElements"));
    if(has(env,value,"foregroundColor")) {job.options.foreground_argb=integer<uint32_t>(env,property(env,value,"foregroundColor"));job.options.appearance_mask|=1;}
    if(has(env,value,"backgroundColor")) {job.options.background_argb=integer<uint32_t>(env,property(env,value,"backgroundColor"));job.options.appearance_mask|=2;}
    if(has(env,value,"rasterScale")) job.options.raster_scale=number(env,property(env,value,"rasterScale"));
    job.options.width = number(env, property(env, value, "width"));
    if (has(env,value,"layoutStyle")) readStyle(env,property(env,value,"layoutStyle"),job);
    if (has(env, value, "fontSize")) job.options.font_size = number(env, property(env, value, "fontSize"));
    if (has(env, value, "lineHeightMultiple")) job.options.line_height_multiple = number(env, property(env, value, "lineHeightMultiple"));
    if (has(env, value, "alignment")) job.options.alignment = integer<int32_t>(env, property(env, value, "alignment"));
    if (has(env, value, "fontStyle")) job.options.font_style = integer<int32_t>(env, property(env, value, "fontStyle"));
    if (has(env, value, "rightToLeft")) job.options.right_to_left = boolean(env, property(env, value, "rightToLeft"));
    if (has(env, value, "enableMath")) job.options.enable_math = boolean(env, property(env, value, "enableMath"));
    if (has(env, value, "fontFamily")) {
        job.family = string(env, property(env, value, "fontFamily"));
        require(job.family.find('\0') == std::string::npos, "Font family contains a zero byte");
        job.options.font_family = job.family.c_str();
    }
}
napi_value createEngine(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); uint32_t count; check(napi_get_array_length(env, args[0], &count));
    require(count > 0 && count <= 256, "Register 1..256 fonts"); std::unique_ptr<Job> job(new Job); job->operation = Operation::CreateEngine;
    job->fonts.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        napi_value value; check(napi_get_element(env, args[0], i, &value)); md::HarfBuzzFontBlob font;
        font.familyName = string(env, property(env, value, "family"));
        require(!font.familyName.empty() && font.familyName.find('\0') == std::string::npos, "Invalid font family");
        napi_typedarray_type type; size_t length, offset; void* data; napi_value buffer;
        check(napi_get_typedarray_info(env, property(env, value, "data"), &type, &length, &data, &buffer, &offset));
        require(type == napi_uint8_array && length > 0 && length <= UINT32_MAX, "Font data must be a nonempty Uint8Array");
        font.data.assign(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + length);
        if (has(env, value, "faceIndex")) font.faceIndex = integer<uint32_t>(env, property(env, value, "faceIndex"));
        if (has(env, value, "style")) font.fontStyle = integer<int32_t>(env, property(env, value, "style"));
        job->fonts.push_back(std::move(font));
    }
    return submit(env, std::move(job));
}); }
napi_value build(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 3); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::Build; job->input = get(env, args[0], Kind::Engine);
    job->source = string(env, args[1]); options(env, args[2], *job); return submit(env, std::move(job));
}); }
napi_value createStream(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    napi_value args[3];
    size_t count = 3;
    check(napi_get_cb_info(env, info, &count, args, nullptr, nullptr));
    require(count == 2 || count == 3, "Incorrect argument count");
    std::unique_ptr<Job> job(new Job);
    job->operation = Operation::CreateStream; job->input = get(env, args[0], Kind::Engine);
    if (count == 3) {
        napi_valuetype type;
        check(napi_typeof(env, args[2], &type));
        if (type != napi_undefined) job->playback = boolean(env, args[2]);
    }
    options(env, args[1], *job); return submit(env, std::move(job));
}); }
napi_value update(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 3); std::unique_ptr<Job> job(new Job);
    const auto kind = number(env, args[1]); require(kind == 0 || kind == 1 || kind == 2, "Invalid stream operation");
    job->operation = kind == 0 ? Operation::Append : kind == 1 ? Operation::Replace : Operation::Finish;
    job->input = get(env, args[0], Kind::Stream); job->source = string(env, args[2]);
    require(!job->input->busy.exchange(true), "Stream operation already pending; serialize updates");
    job->holdsStream = true; return submit(env, std::move(job));
}); }
napi_value updateCustomElements(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::UpdateCustomElements;
    job->customElements=markline_harmony::readCustomElements(env,args[1]);
    job->input = get(env, args[0], Kind::Stream);
    require(!job->input->busy.exchange(true), "Stream operation already pending; serialize updates");
    job->holdsStream = true; return submit(env, std::move(job));
}); }
napi_value configureScheduling(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 3); auto owner = get(env, args[0], Kind::Stream);
    nativeCheck(markline_stream_configure_scheduling(static_cast<MarklineStream*>(owner->pointer),
        integer<int32_t>(env,args[1]),integer<uint32_t>(env,args[2]))); return undefined(env);
}); }
napi_value submitInput(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 3); auto owner = get(env, args[0], Kind::Stream);
    const auto source = string(env,args[2]);uint64_t revision=0;
    nativeCheck(markline_stream_submit(static_cast<MarklineStream*>(owner->pointer),integer<int32_t>(env,args[1]),
        reinterpret_cast<const uint8_t*>(source.data()),source.size(),&revision));
    require(revision<=9007199254740991ULL,"Stream revision exceeds JavaScript integer precision");
    return number(env,static_cast<double>(revision));
}); }
napi_value buildDecision(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto owner = get(env, args[0], Kind::Stream);
    int32_t kind=0;uint32_t delay=0;
    nativeCheck(markline_stream_next_build_decision(static_cast<MarklineStream*>(owner->pointer),&kind,&delay));
    auto result=object(env);set(env,result,"kind",number(env,kind));set(env,result,"delayMilliseconds",number(env,delay));return result;
}); }
napi_value setBuildDemand(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2); auto owner = get(env, args[0], Kind::Stream);
    nativeCheck(markline_stream_set_build_demand(static_cast<MarklineStream*>(owner->pointer),boolean(env,args[1])?1:0));
    return undefined(env);
}); }
napi_value renderRevision(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args=arguments(env,info,2);auto job=std::unique_ptr<Job>(new Job());
    job->operation=Operation::RenderRevision;job->input=get(env,args[0],Kind::Stream);
    const double revision=number(env,args[1]);
    require(std::isfinite(revision) && std::floor(revision)==revision && revision>=1 && revision<=9007199254740991.0,"Stream revision is out of range");
    job->revision=static_cast<uint64_t>(revision);
    require(!job->input->busy.exchange(true),"Stream build already pending; serialize render workers");
    job->holdsStream=true;return submit(env,std::move(job));
}); }
napi_value isPublishedRevision(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args=arguments(env,info,2);auto owner=get(env,args[0],Kind::Stream);
    const double revision=number(env,args[1]);
    require(std::isfinite(revision) && std::floor(revision)==revision && revision>=0 && revision<=9007199254740991.0,"Stream revision is out of range");
    int32_t published=0;nativeCheck(markline_stream_is_published_revision(static_cast<MarklineStream*>(owner->pointer),static_cast<uint64_t>(revision),&published));
    return boolean(env,published!=0);
}); }
napi_value cancelStream(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args=arguments(env,info,1);auto owner=get(env,args[0],Kind::Stream);
    nativeCheck(markline_stream_cancel(static_cast<MarklineStream*>(owner->pointer)));return undefined(env);
}); }
napi_value preparePaintBatch(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 6);
    std::unique_ptr<Job> job(new Job);
    job->operation = Operation::PaintBatch;
    job->input = get(env, args[0], Kind::Document);
    job->foreground = integer<uint32_t>(env, args[1]);
    job->playback = boolean(env, args[2]);
    napi_valuetype type;
    check(napi_typeof(env, args[3], &type));
    if (type != napi_null) job->previous = get(env, args[3], Kind::PaintBatch);
    uint32_t count = 0;
    check(napi_get_array_length(env, args[4], &count));
    for (uint32_t i = 0; i < count; ++i) {
        napi_value id;
        check(napi_get_element(env, args[4], i, &id));
        job->hidden.insert(string(env, id));
    }
    job->block = integer<int32_t>(env, args[5]);
    require(job->block >= -1 && (job->block < 0 || !job->previous), "Invalid batch mode");
    return submit(env, std::move(job));
}); }
napi_value preparePaint(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 5); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::Paint; job->input = get(env, args[0], Kind::Document);
    job->block = integer<int32_t>(env, args[1]); job->pinned = boolean(env, args[2]);
    job->foreground = integer<uint32_t>(env, args[3]);
    job->layer = integer<int32_t>(env, args[4]); return submit(env, std::move(job));
}); }
#ifdef MARKLINE_NODE_HOST_TEST
// Host control/lifetime tests use a portable paint resource; no ArkUI claim.
napi_value prepareNativePaint(napi_env env, napi_callback_info info) { return preparePaint(env, info); }
#else
napi_value prepareNativePaint(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 5); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::NativePaint; job->input = get(env, args[0], Kind::Document);
    job->block = integer<int32_t>(env, args[1]); job->pinned = boolean(env, args[2]);
    job->foreground = integer<uint32_t>(env, args[3]); job->layer = integer<int32_t>(env, args[4]);
    return submit(env, std::move(job));
}); }
napi_value createNativeNode(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); ArkUI_NodeContentHandle content = nullptr;
    require(OH_ArkUI_GetNodeContentFromNapiValue(env, args[0], &content) == 0 && content, "Invalid ArkUI node content");
    std::unique_ptr<NativeNodeOwner> owner(new NativeNodeOwner);
    owner->env = env; check(napi_create_reference(env, args[0], 1, &owner->content));
    owner->node = md::HarmonyRenderNode::create(content);
    return wrap(env, adopt(Kind::NativeNode, owner.release()));
}); }
napi_value updateNativeNode(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 3); auto node = get(env, args[0], Kind::NativeNode);
    napi_valuetype type; check(napi_typeof(env, args[1], &type));
    Owner paint;
    if (type != napi_null && type != napi_undefined) paint = get(env, args[1], Kind::NativePaint);
    const auto value = args[2]; md::HarmonyNodeFrame frame;
    frame.width = number(env, property(env, value, "width")); frame.height = number(env, property(env, value, "height"));
    frame.density = number(env, property(env, value, "density")); frame.offsetX = number(env, property(env, value, "offsetX"));
    frame.originX = number(env, property(env, value, "originX")); frame.originY = number(env, property(env, value, "originY"));
    frame.clipLeft = number(env, property(env, value, "clipLeft")); frame.clipTop = number(env, property(env, value, "clipTop"));
    frame.revealing = boolean(env, property(env, value, "revealing"));
    for (double coordinate : {frame.originX, frame.originY, frame.offsetX, frame.clipLeft, frame.clipTop})
        require(std::isfinite(coordinate), "Invalid native frame coordinate");
    napi_typedarray_type arrayType; size_t length, offset; void* data = nullptr; napi_value buffer;
    check(napi_get_typedarray_info(env, property(env, value, "clips"), &arrayType, &length, &data, &buffer, &offset));
    // HarmonyOS exports byte length here; Node's API returns element count.
    require(arrayType == napi_float64_array && length % sizeof(double) == 0, "Invalid native playback clip bytes");
    length /= sizeof(double);
    require(length % 4 == 0, "Invalid native playback clips");
    if (length) {
        const auto* points = static_cast<const double*>(data);
        require(points != nullptr, "Missing native playback clips");
        void* arrayBytes = nullptr; size_t byteLength = 0;
        check(napi_get_arraybuffer_info(env, buffer, &arrayBytes, &byteLength));
        require(offset <= byteLength && length <= (byteLength - offset) / sizeof(double), "Invalid native clip buffer length");
        frame.clips.assign(points, points + length);
        for (size_t i = 0; i < frame.clips.size(); ++i) {
            if (!std::isfinite(frame.clips[i])) throw std::invalid_argument("Invalid playback clip coordinate");
        }
    }
    static_cast<NativeNodeOwner*>(node->pointer)->node->update(paint,
        paint ? static_cast<md::HarmonyGraphics*>(paint->pointer) : nullptr, std::move(frame));
    return undefined(env);
}); }
#endif
napi_value select(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 7); auto job = std::unique_ptr<Job>(new Job());
    job->operation = Operation::Selection; job->input = get(env,args[0],Kind::Document);
    job->anchorX = number(env,args[1]); job->anchorY = number(env,args[2]);
    job->focusX = number(env,args[3]); job->focusY = number(env,args[4]);
    job->selectionMode = integer<int32_t>(env,args[5]); job->clampSelection = boolean(env,args[6]) ? 1 : 0;
    return submit(env,std::move(job));
}); }
napi_value summarize(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2); auto job = std::unique_ptr<Job>(new Job());
    job->operation = Operation::Summary; job->input = get(env, args[0], Kind::Document);
    job->limit = integer<uint32_t>(env, args[1]); return submit(env, std::move(job));
}); }
napi_value headings(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto job = std::unique_ptr<Job>(new Job());
    job->operation = Operation::Headings; job->input = get(env, args[0], Kind::Document);
    return submit(env, std::move(job));
}); }
napi_value findText(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 4); auto job = std::unique_ptr<Job>(new Job());
    job->operation = Operation::Search; job->input = get(env, args[0], Kind::Document);
    job->source = string(env, args[1]); job->caseSensitive = boolean(env, args[2]);
    job->limit = integer<uint32_t>(env, args[3]); return submit(env, std::move(job));
}); }
napi_value rebuildResources(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::RebuildResources; job->input = get(env, args[0], Kind::Document);
    return submit(env, std::move(job));
}); }
napi_value relayout(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::Relayout; job->input = get(env, args[0], Kind::Document);
    job->options.width = number(env, args[1]);
    return submit(env, std::move(job));
}); }
napi_value publishImageSize(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 4); auto owner = get(env, args[0], Kind::Document);
    int32_t changed = 0;
    nativeCheck(markline_document_publish_image_size(static_cast<MarklineDocument*>(owner->pointer),
        integer<uint32_t>(env, args[1]), number(env, args[2]), number(env, args[3]), &changed));
    return boolean(env, changed != 0);
}); }
napi_value retain(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto owner = *unwrap(env, args[0]);
    require(static_cast<bool>(owner), "Disposed resource"); return wrap(env, std::move(owner));
}); }
napi_value dispose(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); unwrap(env, args[0])->reset(); return undefined(env);
}); }
napi_value documentInfo(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2); auto owner = get(env, args[0], Kind::Document);
    auto* document = static_cast<MarklineDocument*>(owner->pointer); MarklineDocumentSize size{};
    nativeCheck(markline_document_size(document, &size)); size_t required = 0;
    const auto source = boolean(env, args[1]); nativeCheck(markline_document_copy_text(document, source, nullptr, 0, &required));
    std::vector<char> text(required); nativeCheck(markline_document_copy_text(document, source, text.data(), text.size(), &required));
    auto out = object(env); set(env, out, "width", number(env, size.width)); set(env, out, "height", number(env, size.height));
    set(env, out, "text", string(env, text.data(), required - 1)); return out;
}); }

template<class T> napi_value array(napi_env env, napi_typedarray_type type, const std::vector<T>& source) {
    void* destination; napi_value buffer, out;
    check(napi_create_arraybuffer(env, source.size() * sizeof(T), &destination, &buffer));
    if (!source.empty()) std::memcpy(destination, source.data(), source.size() * sizeof(T));
    check(napi_create_typedarray(env, type, source.size(), buffer, 0, &out)); return out;
}
napi_value paintData(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto owner = get(env, args[0], Kind::Paint);
    auto* list = static_cast<MarklinePaintList*>(owner->pointer);
    const MarklinePaintItem* items; size_t count, resources;
    nativeCheck(markline_paint_list_items(list, &items, &count, &resources));
    std::vector<double> geometry; std::vector<uint32_t> tags; geometry.reserve(count * 12); tags.reserve(count * 3);
    for (size_t i = 0; i < count; ++i) {
        const auto& p = items[i];
        geometry.insert(geometry.end(), {p.x,p.y,p.width,p.height,p.origin_x,p.origin_y,p.scale_x,p.scale_y,p.skew_x,p.radius_x,p.radius_y,p.stroke_width});
        tags.insert(tags.end(), {p.kind,p.argb,p.resource_index});
    }
    auto out = object(env); set(env, out, "geometry", array(env, napi_float64_array, geometry));
    set(env, out, "tags", array(env, napi_uint32_array, tags));
    napi_value values; check(napi_create_array_with_length(env, resources, &values));
    for (size_t i = 0; i < resources; ++i) {
        MarklinePaintResourceView view{}; nativeCheck(markline_paint_list_resource(list, i, &view));
        std::vector<double> points; std::vector<uint32_t> verbs;
        points.reserve(view.command_count * 6); verbs.reserve(view.command_count);
        for (size_t j = 0; j < view.command_count; ++j) {
            const auto& p = view.commands[j]; points.insert(points.end(), {p.x1,p.y1,p.x2,p.y2,p.x3,p.y3}); verbs.push_back(p.verb);
        }
        std::vector<uint8_t> png; if (view.png_size) png.assign(view.png, view.png + view.png_size);
        auto value = object(env); set(env, value, "points", array(env, napi_float64_array, points));
        set(env, value, "verbs", array(env, napi_uint32_array, verbs)); set(env, value, "png", array(env, napi_uint8_array, png));
        check(napi_set_element(env, values, i, value));
    }
    set(env, out, "resources", values); return out;
}); }
napi_value blocks(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto owner = get(env, args[0], Kind::Document);
    auto* document = static_cast<MarklineDocument*>(owner->pointer); size_t count; nativeCheck(markline_document_block_count(document, &count));
    napi_value out; check(napi_create_array_with_length(env, count, &out));
    for (size_t i = 0; i < count; ++i) {
        MarklineBlockView b{}; nativeCheck(markline_document_block(document, i, &b)); auto value = object(env);
        set(env, value, "frame", array(env, napi_float64_array, std::vector<double>{b.x,b.y,b.width,b.height}));
        set(env, value, "contentWidth", number(env, b.content_width)); set(env, value, "contentHeight", number(env, b.content_height));
        set(env, value, "pinnedWidth", number(env, b.pinned_leading_width)); set(env, value, "headerHeight", number(env, b.header_height));
        set(env, value, "id", string(env, b.identifier, b.identifier_length));
        set(env, value, "language", string(env, b.code_language, b.code_language_length)); set(env, value, "code", string(env, b.code_text, b.code_text_length));
        set(env, value, "showLanguage", boolean(env, b.shows_code_language != 0)); set(env, value, "showCopy", boolean(env, b.shows_code_copy_button != 0));
        check(napi_set_element(env, out, i, value));
    }
    return out;
}); }
napi_value customElementHosts(napi_env env,napi_callback_info info) {return guarded(env,[&] {
    size_t argc=1;napi_value args[1];check(napi_get_cb_info(env,info,&argc,args,nullptr,nullptr));require(argc==1,"Missing document");
    const auto owner=get(env,args[0],Kind::Document);
    return markline_harmony::customElementHosts(env,static_cast<const MarklineDocument*>(owner->pointer));
});}
napi_value completeCustomElement(napi_env env,napi_callback_info info) {return markline_harmony::completeCustomElement(env,info);}
napi_value measureCustomElement(napi_env env,napi_callback_info info) {return markline_harmony::measureCustomElement(env,info);}
napi_value images(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto owner = get(env, args[0], Kind::Document);
    auto* document = static_cast<MarklineDocument*>(owner->pointer); size_t count = 0;
    nativeCheck(markline_document_image_count(document, &count));
    napi_value out; check(napi_create_array_with_length(env, count, &out));
    for (size_t i = 0; i < count; ++i) {
        MarklineImageView image{}; nativeCheck(markline_document_image(document, i, &image));
        auto value = object(env);
        set(env, value, "index", number(env, i));
        set(env, value, "url", string(env, image.url, image.url_length));
        set(env, value, "label", string(env, image.label, image.label_length));
        set(env, value, "block", string(env, image.block_identifier, image.block_identifier_length));
        set(env, value, "sourceStart", number(env, image.source_start)); set(env, value, "sourceEnd", number(env, image.source_end));
        set(env, value, "frame", array(env, napi_float64_array, std::vector<double>{image.x,image.y,image.width,image.height}));
        check(napi_set_element(env, out, i, value));
    }
    return out;
}); }
napi_value activate(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 5); auto document = get(env,args[0],Kind::Document);
    MarklineActivation* event = nullptr;
    nativeCheck(markline_document_activate(static_cast<MarklineDocument*>(document->pointer),
        number(env,args[1]), number(env,args[2]), integer<int32_t>(env,args[3]), integer<int32_t>(env,args[4]), &event));
    if (event) return wrap(env,adopt(Kind::Activation,event));
    napi_value out; check(napi_get_null(env,&out)); return out;
}); }
napi_value activateReadingNode(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args=arguments(env,info,2);auto document=get(env,args[0],Kind::Document);
    MarklineActivation* event=nullptr;
    nativeCheck(markline_document_activate_reading_node(static_cast<MarklineDocument*>(document->pointer),integer<int32_t>(env,args[1]),&event));
    if (!event) { napi_value result;check(napi_get_null(env,&result));return result; }
    return wrap(env,adopt(Kind::Activation,event));
}); }
napi_value activationInfo(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env,info,1); auto event = get(env,args[0],Kind::Activation);
    MarklineActivationView v{}; nativeCheck(markline_activation_view(static_cast<MarklineActivation*>(event->pointer),&v));
    auto out = object(env);
    const auto sequence = std::to_string(v.sequence), generation = std::to_string(v.generation);
    set(env,out,"sequence",string(env,sequence.data(),sequence.size()));
    set(env,out,"generation",string(env,generation.data(),generation.size()));
    set(env,out,"x",number(env,v.x)); set(env,out,"y",number(env,v.y));
    set(env,out,"target",number(env,v.target)); set(env,out,"parent",number(env,v.parent));
    set(env,out,"kind",number(env,v.kind)); set(env,out,"origin",number(env,v.origin));
    set(env,out,"sourceStart",number(env,v.source_start)); set(env,out,"sourceEnd",number(env,v.source_end));
    set(env,out,"url",string(env,v.url,v.url_length)); set(env,out,"label",string(env,v.label,v.label_length));
    set(env,out,"taskMark",string(env,v.task_mark,v.task_mark_length));
    napi_value path; check(napi_create_array_with_length(env,v.path_count,&path));
    for (size_t i=0;i<v.path_count;++i) check(napi_set_element(env,path,i,number(env,v.path[i])));
    set(env,out,"path",path); return out;
}); }
napi_value completeActivation(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args=arguments(env,info,3); auto document=get(env,args[0],Kind::Document); auto event=get(env,args[1],Kind::Activation);
    MarklineActionDecision decision{};
    nativeCheck(markline_document_complete_activation(static_cast<MarklineDocument*>(document->pointer),
        static_cast<MarklineActivation*>(event->pointer),integer<int32_t>(env,args[2]),&decision));
    auto out=object(env); set(env,out,"status",number(env,decision.status)); set(env,out,"kind",number(env,decision.kind));
    set(env,out,"shouldExecute",boolean(env,decision.should_execute != 0)); return out;
}); }

napi_value hitLink(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 3); auto owner = get(env, args[0], Kind::Document);
    auto* document = static_cast<MarklineDocument*>(owner->pointer);
    int32_t index = -1;
    nativeCheck(markline_document_hit_link(document, number(env, args[1]), number(env, args[2]), &index));
    if (index < 0) { napi_value out; check(napi_get_null(env, &out)); return out; }
    MarklineAccessibilityNodeView n{};
    nativeCheck(markline_document_accessibility_node(document, index, &n));
    auto out = object(env);
    set(env, out, "url", string(env, n.url, n.url_length));
    set(env, out, "label", string(env, n.label, n.label_length));
    return out;
}); }
napi_value readingValues(napi_env env, MarklineDocument* document, const PaintBatch* batch, napi_value previous) {
    size_t count = 0; nativeCheck(markline_document_accessibility_count(document, &count));
    bool reuse = batch && previous && !batch->readingSources.empty() && batch->readingSources.size() == count;
    if (reuse) {
        bool isArray = false;
        check(napi_is_array(env, previous, &isArray));
        uint32_t length = 0;
        if (isArray) check(napi_get_array_length(env, previous, &length));
        reuse = isArray && length == batch->previousReadingCount;
    }
    napi_value out; check(napi_create_array_with_length(env, count, &out));
    for (size_t i = 0; i < count; ++i) {
        if (reuse && batch->readingSources[i] != UINT32_MAX) {
            napi_value retained;
            check(napi_get_element(env, previous, batch->readingSources[i], &retained));
            check(napi_set_element(env, out, i, retained));
            continue;
        }
        MarklineAccessibilityNodeView n{};
        nativeCheck(markline_document_accessibility_node(document, i, &n));
        auto value = object(env);
        set(env, value, "id", number(env, n.identifier)); set(env, value, "role", number(env, n.role));
        set(env, value, "headingLevel", number(env, n.heading_level));
        set(env, value, "checked", boolean(env, n.checked != 0));
        set(env, value, "label", string(env, n.label, n.label_length));
        set(env, value, "url", string(env, n.url, n.url_length));
        set(env, value, "block", string(env, n.block_identifier, n.block_identifier_length));
        set(env, value, "frame", array(env, napi_float64_array, std::vector<double>{n.x,n.y,n.width,n.height}));
        check(napi_set_element(env, out, i, value));
    }
    return out;
}

napi_value paintAccessibility(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2);
    auto owner = get(env, args[0], Kind::PaintBatch);
    const auto* batch = static_cast<const PaintBatch*>(owner->pointer);
    return readingValues(env, static_cast<MarklineDocument*>(batch->document->pointer), batch, args[1]);
}); }

napi_value accessibility(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); auto owner = get(env, args[0], Kind::Document);
    auto* document = static_cast<MarklineDocument*>(owner->pointer);
    return readingValues(env, document, nullptr, nullptr);
}); }
napi_value preparePlayback(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 1); std::unique_ptr<Job> job(new Job);
    job->operation = Operation::PreparePlayback; job->input = get(env, args[0], Kind::Document);
    return submit(env, std::move(job));
}); }
napi_value playbackFrame(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 4); auto owner = get(env, args[0], Kind::Document);
    MarklinePlaybackFrame* raw = nullptr;
    nativeCheck(markline_document_playback_frame(static_cast<MarklineDocument*>(owner->pointer),
        number(env, args[1]), integer<int32_t>(env, args[2]), boolean(env, args[3]) ? 1 : 0, &raw));
    std::unique_ptr<MarklinePlaybackFrame, decltype(&markline_playback_frame_release)> frame(raw, markline_playback_frame_release);
    MarklinePlaybackFrameView f{}; nativeCheck(markline_playback_frame_view(frame.get(), &f));
    auto value = object(env);
    set(env, value, "progress", number(env, f.progress)); set(env, value, "total", number(env, f.total));
    set(env, value, "nextProgress", number(env, f.next_progress)); set(env, value, "contentHeight", number(env, f.content_height));
    set(env, value, "rowTop", number(env, f.row_top)); set(env, value, "sourceEnd", number(env, f.source_end));
    set(env, value, "complete", boolean(env, f.complete != 0));
    set(env, value, "activeBlock", string(env, f.active_block_identifier, f.active_block_identifier_length));
    set(env, value, "text", string(env, f.text, f.text_length));
    auto rectangles = [&](const MarklineRect* rects, size_t count) {
        std::vector<double> flat; flat.reserve(count * 4);
        for (size_t i = 0; i < count; ++i) flat.insert(flat.end(), {rects[i].x, rects[i].y, rects[i].width, rects[i].height});
        return array(env, napi_float64_array, flat);
    };
    set(env, value, "clips", rectangles(f.clips, f.clip_count));
    set(env, value, "chromeClips", rectangles(f.chrome_clips, f.chrome_clip_count));
    return value;
}); }
napi_value advancePlayback(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 4); auto owner = get(env, args[0], Kind::Document);
    bool isArray = false; check(napi_is_array(env, args[3], &isArray)); require(isArray, "Expected playback viewport array");
    uint32_t count = 0; check(napi_get_array_length(env, args[3], &count));
    size_t blocks = 0; auto* document = static_cast<MarklineDocument*>(owner->pointer);
    nativeCheck(markline_document_block_count(document, &blocks)); require(count <= blocks, "Too many playback viewports");
    std::vector<MarklinePlaybackViewport> viewports; viewports.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        napi_value v; check(napi_get_element(env, args[3], i, &v));
        viewports.push_back({integer<uint32_t>(env, property(env, v, "blockIndex")), number(env, property(env, v, "offsetX"))});
    }
    double progress = 0;
    nativeCheck(markline_document_advance_playback(document, number(env, args[1]), number(env, args[2]), viewports.data(), viewports.size(), &progress));
    return number(env, progress);
}); }
napi_value sourceExtends(napi_env env, napi_callback_info info) { return guarded(env, [&] {
    auto args = arguments(env, info, 2); auto owner = get(env, args[0], Kind::Document); auto previous = get(env, args[1], Kind::Document);
    int32_t extends = 0;
    nativeCheck(markline_document_source_extends(static_cast<MarklineDocument*>(owner->pointer), static_cast<MarklineDocument*>(previous->pointer), &extends));
    return boolean(env, extends != 0);
}); }
napi_value init(napi_env env, napi_value exports) {
    return guarded(env, [&] {
        require(markline_abi_version() == 9, "Unsupported Markline ABI");
        const napi_property_descriptor methods[] = {
#define METHOD(name) {#name, nullptr, name, nullptr, nullptr, nullptr, napi_default, nullptr}
            METHOD(createEngine), METHOD(build), METHOD(createStream), METHOD(configureScheduling), METHOD(submitInput), METHOD(buildDecision), METHOD(setBuildDemand), METHOD(renderRevision), METHOD(isPublishedRevision), METHOD(cancelStream), METHOD(update), METHOD(updateCustomElements), METHOD(dispose), METHOD(retain),
            METHOD(preparePlayback), METHOD(playbackFrame), METHOD(advancePlayback), METHOD(sourceExtends),
            METHOD(prepareNativePaint), METHOD(preparePaintBatch),
#ifndef MARKLINE_NODE_HOST_TEST
            METHOD(createNativeNode), METHOD(updateNativeNode),
#endif
#ifdef MARKLINE_NODE_HOST_TEST
            METHOD(preparePaint), METHOD(paintData),
#endif
            METHOD(completeCustomElement), METHOD(measureCustomElement), METHOD(customElementHosts), METHOD(documentInfo), METHOD(blocks), METHOD(accessibility), METHOD(paintAccessibility), METHOD(hitLink), METHOD(activate), METHOD(activateReadingNode), METHOD(activationInfo), METHOD(completeActivation), METHOD(headings), METHOD(summarize), METHOD(findText), METHOD(select), METHOD(images),  METHOD(publishImageSize), METHOD(rebuildResources), METHOD(relayout)
#undef METHOD
        };
        check(napi_define_properties(env, exports, sizeof(methods) / sizeof(methods[0]), methods)); return exports;
    });
}
}
#ifdef MARKLINE_NODE_HOST_TEST
NAPI_MODULE(markline, init)
#else
static napi_module module = {1, 0, nullptr, init, "markline", nullptr, {0}};
extern "C" __attribute__((constructor)) void RegisterMarklineModule() { napi_module_register(&module); }
#endif
