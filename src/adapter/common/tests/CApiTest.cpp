//
//  CApiTest.cpp
//  Markline
//
//  Created on 12/19/2026.
//

#include "markline.h"
#include <cassert>
#include <cmath>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

static const uint8_t* utf8(const std::string& value) { return reinterpret_cast<const uint8_t*>(value.data()); }
static std::string content(const MarklineDocument* document, bool source = false) {
    size_t size = 0;
    assert(markline_document_copy_text(document, source, nullptr, 0, &size) == MARKLINE_OK);
    std::vector<char> buffer(size);
    assert(markline_document_copy_text(document, source, buffer.data(), buffer.size(), &size) == MARKLINE_OK);
    return std::string(buffer.data(), size - 1);
}
static MarklineDocument* build(const MarklineEngine* engine, const MarklineOptions& options, const std::string& source) {
    MarklineDocument* document = nullptr;
    const auto status = markline_document_build(engine, &options, utf8(source), source.size(), &document);
    if (status != MARKLINE_OK) std::cerr << "build failed: " << status << "\n";
    assert(status == MARKLINE_OK && document);
    return document;
}

static void verifySelection(MarklineEngine* engine, const MarklineOptions& options) {
    auto doc = build(engine, options, "Alpha **bold** café café.\n\n| A | B |\n|---|---|\n| cell | value |\n\n```txt\ncode last\n```\n");
    auto select = [&](double ax, double ay, double fx, double fy, int mode, int clamp) {
        MarklineSelection* result = nullptr;
        assert(markline_document_select(doc, ax, ay, fx, fy, mode, clamp, &result) == MARKLINE_OK && result);
        return result;
    };
    auto all = select(0, 0, 0, 0, MARKLINE_SELECT_ALL, 0);
    MarklineSelectionView view{};
    assert(markline_selection_view(all, &view) == MARKLINE_OK && view.valid && view.fragment_count > 3);
    const std::string allText(view.text, view.text_length);
    assert(allText.find("Alpha bold") != std::string::npos && allText.find("cell") != std::string::npos && allText.find("code last") != std::string::npos);
    assert(allText.find("**") == std::string::npos && allText.find("```") == std::string::npos);
    bool hosted = false, outer = false;
    for (size_t i = 0; i < view.fragment_count; ++i) {
        MarklineTextFragmentView fragment{};
        assert(markline_selection_fragment(all, i, &fragment) == MARKLINE_OK && fragment.height > 0);
        hosted |= fragment.block_identifier_length > 0; outer |= fragment.block_identifier_length == 0;
    }
    assert(hosted && outer);
    auto miss = select(-1000, -1000, -1000, -1000, MARKLINE_SELECT_WORD, 0);
    MarklineSelectionView empty{}; assert(markline_selection_view(miss, &empty) == MARKLINE_OK && !empty.valid);
    markline_selection_release(miss);
    const auto& start = view.start; const auto& end = view.end;
    auto cross = select(start.x + start.width / 2, start.y + start.height / 2,
        end.x + end.width / 2, end.y + end.height / 2, MARKLINE_SELECT_WORD, 1);
    MarklineSelectionView selected{}; assert(markline_selection_view(cross, &selected) == MARKLINE_OK && selected.valid);
    assert(std::string(selected.text, selected.text_length) == allText);
    auto backward = select(end.x, end.y + end.height / 2, start.x, start.y + start.height / 2, MARKLINE_SELECT_WORD, 1);
    MarklineSelectionView reverse{}; assert(markline_selection_view(backward, &reverse) == MARKLINE_OK && reverse.valid && reverse.backward);
    assert(std::string(reverse.text, reverse.text_length) == allText);
    auto clamped = select(start.x, start.y + start.height / 2, 100000, 100000, MARKLINE_SELECT_GRAPHEME, 1);
    MarklineSelectionView drag{}; assert(markline_selection_view(clamped, &drag) == MARKLINE_OK && drag.valid);
    MarklineSelection* invalid = all;
    assert(markline_document_select(doc, NAN, 0, 0, 0, 0, 0, &invalid) == MARKLINE_INVALID_ARGUMENT && !invalid);
    assert(markline_document_select(doc, 0, 0, 0, 0, 3, 0, &invalid) == MARKLINE_INVALID_ARGUMENT && !invalid);
    assert(markline_document_select(doc, 0, 0, 0, 0, 0, 2, &invalid) == MARKLINE_INVALID_ARGUMENT && !invalid);
    MarklineTextFragmentView invalidFragment{};
    assert(markline_selection_fragment(all, view.fragment_count, &invalidFragment) == MARKLINE_INVALID_ARGUMENT);
    markline_document_release(doc);
    // All borrowed fields stay alive through the selection's own lifetime.
    assert(markline_selection_view(all, &view) == MARKLINE_OK && std::string(view.text, view.text_length) == allText);
    markline_selection_release(cross); markline_selection_release(backward); markline_selection_release(clamped); markline_selection_release(all);
}

static void verifyQueries(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source = "# Alpha\n\n## Alpha\n\nStraße café café **needle** tail.\n\n| A | B |\n|---|---|\n| needle | other |\n\n```txt\nneedle\n```\n";
    auto doc = build(engine, options, source);
    size_t count = 0;
    assert(markline_document_heading_count(doc, &count) == MARKLINE_OK && count == 2);
    MarklineHeadingView h0{}, h1{};
    assert(markline_document_heading(doc, 0, &h0) == MARKLINE_OK);
    assert(markline_document_heading(doc, 1, &h1) == MARKLINE_OK);
    assert(h0.level == 1 && h1.level == 2 && h1.y > h0.y);
    assert(std::string(h0.title, h0.title_length) == "Alpha");
    assert(std::string(h0.identifier, h0.identifier_length) != std::string(h1.identifier, h1.identifier_length));
    assert(markline_document_heading(doc, 2, &h1) == MARKLINE_INVALID_ARGUMENT);
    MarklineSearchResults* results = nullptr;
    auto search = [&](const std::string& query, int sensitive, size_t limit) {
        MarklineSearchResults* out = nullptr;
        assert(markline_document_find_text(doc, utf8(query), query.size(), sensitive, limit, &out) == MARKLINE_OK && out);
        return out;
    };
    results = search("STRASSE", 0, 1000);
    assert(markline_search_results_count(results, &count) == MARKLINE_OK && count == 1);
    markline_search_results_release(results);
    results = search("é", 1, 1000);
    assert(markline_search_results_count(results, &count) == MARKLINE_OK && count == 2);
    markline_search_results_release(results);
    results = search("needle", 1, 1);
    assert(markline_search_results_count(results, &count) == MARKLINE_OK && count == 1);
    markline_search_results_release(results);
    results = search("", 1, 1000);
    assert(markline_search_results_count(results, &count) == MARKLINE_OK && count == 0);
    markline_search_results_release(results);
    results = search("needle", 1, 0);
    assert(markline_search_results_count(results, &count) == MARKLINE_OK && count == 0);
    markline_search_results_release(results);
    assert(markline_document_find_text(doc, nullptr, 1, 1, 10, &results) == MARKLINE_INVALID_ARGUMENT && !results);
    assert(markline_document_find_text(doc, utf8("needle"), 6, 2, 10, &results) == MARKLINE_INVALID_ARGUMENT && !results);
    results = search("needle", 1, 1000);
    markline_document_release(doc); // Results own their text and geometry.
    assert(markline_search_results_count(results, &count) == MARKLINE_OK && count == 3);
    bool hosted = false, main = false;
    for (size_t i = 0; i < count; ++i) {
        MarklineSearchMatchView match{};
        assert(markline_search_result(results, i, &match) == MARKLINE_OK);
        assert(std::string(match.text, match.text_length) == "needle" && match.fragment_count > 0);
        assert(source.substr(match.source_start, match.source_end-match.source_start) == "needle");
        for (size_t j = 0; j < match.fragment_count; ++j) {
            MarklineTextFragmentView fragment{};
            assert(markline_search_result_fragment(results, i, j, &fragment) == MARKLINE_OK);
            assert(fragment.width > 0 && fragment.height > 0);
            hosted |= fragment.block_identifier_length > 0;
            main |= fragment.block_identifier_length == 0;
        }
        MarklineTextFragmentView missing{};
        assert(markline_search_result_fragment(results, i, match.fragment_count, &missing) == MARKLINE_INVALID_ARGUMENT);
    }
    assert(hosted && main);
    MarklineSearchMatchView missing{};
    assert(markline_search_result(results, count, &missing) == MARKLINE_INVALID_ARGUMENT);
    markline_search_results_release(results);
    markline_search_results_release(nullptr);
}

static void verifyImages(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source = "![caption](https://example.test/portable-image-size-test.png)\n\nAfter image.";
    auto original = build(engine, options, source);
    size_t count = 0;
    assert(markline_document_image_count(original, &count) == MARKLINE_OK && count == 1);
    MarklineImageView image{};
    assert(markline_document_image(original, 0, &image) == MARKLINE_OK);
    assert(std::string(image.url, image.url_length) == "https://example.test/portable-image-size-test.png");
    assert(std::string(image.label, image.label_length) == "caption");
    const double oldHeight = image.height;
    int32_t changed = 0;
    assert(markline_document_publish_image_size(original, 0, 480, 160, &changed) == MARKLINE_OK && changed == 1);
    assert(markline_document_publish_image_size(original, 0, 480, 160, &changed) == MARKLINE_OK && changed == 1);
    assert(markline_document_publish_image_size(original, 0, NAN, 160, &changed) == MARKLINE_INVALID_ARGUMENT);
    MarklineDocument* resized = nullptr;
    assert(markline_document_rebuild_resources(original, &resized) == MARKLINE_OK && resized);
    assert(content(resized, true) == source && content(resized) == content(original));
    assert(markline_document_publish_image_size(resized, 0, 480, 160, &changed) == MARKLINE_OK && changed == 0);
    assert(markline_document_image(resized, 0, &image) == MARKLINE_OK);
    assert(std::abs(image.height / image.width - 1.0 / 3.0) < 0.001);
    assert(markline_document_image(original, 0, &image) == MARKLINE_OK && image.height == oldHeight);
    assert(markline_document_image(original, 1, &image) == MARKLINE_INVALID_ARGUMENT);
    markline_document_release(resized); markline_document_release(original);

    auto linked = build(engine, options, "[![linked image](https://example.test/linked-image.png)](https://example.test/page)\n");
    assert(markline_document_image_count(linked, &count) == MARKLINE_OK && count == 1);
    assert(markline_document_image(linked, 0, &image) == MARKLINE_OK);
    assert(std::string(image.url, image.url_length) == "https://example.test/linked-image.png");
    size_t linkedNodes = 0;
    assert(markline_document_accessibility_count(linked, &linkedNodes) == MARKLINE_OK);
    int32_t linkIndex = -1;
    assert(markline_document_hit_link(linked, image.x + image.width / 2, image.y + image.height / 2, &linkIndex) == MARKLINE_OK && linkIndex >= 0);
    MarklineAccessibilityNodeView linkedNode{};
    assert(markline_document_accessibility_node(linked, linkIndex, &linkedNode) == MARKLINE_OK);
    assert(std::string(linkedNode.url, linkedNode.url_length) == "https://example.test/page");
    markline_document_release(linked);

    auto table = build(engine, options, "| Photo | Note |\n|---|---|\n| ![table image](https://example.test/portable-table-image.png) | beside |\n");
    assert(markline_document_image_count(table, &count) == MARKLINE_OK && count == 1);
    assert(markline_document_image(table, 0, &image) == MARKLINE_OK && image.block_identifier_length > 0);
    markline_document_release(table);

    auto declared = build(engine, options, "<img src=\"https://example.test/declared-image.png\" width=\"80\" height=\"40\" alt=\"Fixed\">\n");
    assert(markline_document_image_count(declared, &count) == MARKLINE_OK && count == 1);
    assert(markline_document_publish_image_size(declared, 0, 400, 400, &changed) == MARKLINE_OK);
    assert(markline_document_rebuild_resources(declared, &resized) == MARKLINE_OK);
    assert(markline_document_image(resized, 0, &image) == MARKLINE_OK);
    assert(std::abs(image.width - 80) < 0.001 && std::abs(image.height - 40) < 0.001);
    markline_document_release(resized); markline_document_release(declared);

    MarklineStream* stream = nullptr;
    assert(markline_stream_create(engine, &options, &stream) == MARKLINE_OK);
    const std::string partial = "![stream image](https://example.test/portable-stream-image.png)\n\nText [waiting](https://";
    MarklineStreamUpdate update{};
    assert(markline_stream_append(stream, utf8(partial), partial.size(), &update) == MARKLINE_OK);
    assert(markline_document_image_count(update.document, &count) == MARKLINE_OK && count == 1);
    assert(markline_document_publish_image_size(update.document, 0, 300, 100, &changed) == MARKLINE_OK && changed == 1);
    assert(markline_document_rebuild_resources(update.document, &resized) == MARKLINE_OK && resized);
    assert(content(resized, true) == partial && content(resized) == content(update.document));
    assert(content(resized).find("https://") == std::string::npos);
    MarklineSearchResults* waiting = nullptr;
    size_t waitingCount = 0;
    assert(markline_document_find_text(resized, utf8("waiting"), 7, 1, 1000, &waiting) == MARKLINE_OK);
    assert(markline_search_results_count(waiting, &waitingCount) == MARKLINE_OK && waitingCount == 0);
    markline_search_results_release(waiting);
    MarklineStreamUpdate next{};
    const std::string suffix = "example.com)\n\nMore.";
    assert(markline_stream_append(stream, utf8(suffix), suffix.size(), &next) == MARKLINE_OK);
    assert(markline_document_image(next.document, 0, &image) == MARKLINE_OK);
    assert(std::abs(image.height / image.width - 1.0 / 3.0) < 0.001);
    markline_document_release(next.document);
    markline_document_release(resized); markline_document_release(update.document); markline_stream_release(stream);
}

static void verifyPlayback(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string prefix = "First **visible** text.\n\n";
    auto previous = build(engine, options, prefix);
    auto document = build(engine, options, prefix + "```txt\n" + std::string(180, 'W') + " tail\nsecond row\n```\n\nLast paragraph.");
    int32_t extends = 0;
    assert(markline_document_source_extends(document, previous, &extends) == MARKLINE_OK && extends);
    assert(markline_document_source_extends(previous, document, &extends) == MARKLINE_OK && !extends);
    assert(markline_document_prepare_playback(document) == MARKLINE_OK);
    MarklinePlaybackFrame* frame = nullptr;
    MarklinePlaybackFrameView view{};
    assert(markline_document_playback_frame(document, 0, -1, 0, &frame) == MARKLINE_OK);
    assert(markline_playback_frame_view(frame, &view) == MARKLINE_OK && !view.complete && view.clip_count == 0 && view.total > 180);
    markline_playback_frame_release(frame);
    auto run = [&](int frequency) {
        double cursor = 0;
        for (int i = 0; i < frequency; ++i) {
            double next = 0;
            assert(markline_document_advance_playback(document, cursor, 30.0 / frequency, nullptr, 0, &next) == MARKLINE_OK);
            assert(next >= cursor); cursor = next;
        }
        return cursor;
    };
    assert(std::abs(run(60) - run(120)) < 0.00001);
    assert(markline_document_playback_frame(document, 0, static_cast<int32_t>(prefix.size()), 1, &frame) == MARKLINE_OK);
    assert(markline_playback_frame_view(frame, &view) == MARKLINE_OK && view.source_end > 0 && view.progress > 0);
    markline_playback_frame_release(frame);
    // A wide code row has glyph clips and separate row chrome; invisible tails
    // do not consume the same playback budget as on-screen characters.
    assert(markline_document_playback_frame(document, 30, -1, 1, &frame) == MARKLINE_OK);
    assert(markline_playback_frame_view(frame, &view) == MARKLINE_OK && view.active_block_identifier_length > 0 && view.chrome_clip_count > 0);
    markline_playback_frame_release(frame);
    double nativeAdvance = 0, overrideAdvance = 0;
    const MarklinePlaybackViewport viewport{0, 600};
    assert(markline_document_advance_playback(document, 30, 2, nullptr, 0, &nativeAdvance) == MARKLINE_OK);
    assert(markline_document_advance_playback(document, 30, 2, &viewport, 1, &overrideAdvance) == MARKLINE_OK);
    assert(std::abs(nativeAdvance - overrideAdvance) > 1);
    assert(markline_document_playback_frame(document, INFINITY, -1, 1, &frame) == MARKLINE_OK);
    markline_document_release(document); markline_document_release(previous);
    assert(markline_playback_frame_view(frame, &view) == MARKLINE_OK && view.complete && view.text_length > 0 && view.clip_count > 0);
    assert(std::string(view.text, view.text_length).find("Last paragraph.") != std::string::npos);
    markline_playback_frame_release(frame); markline_playback_frame_release(nullptr);
    assert(markline_document_playback_frame(nullptr, 0, -1, 0, &frame) == MARKLINE_INVALID_ARGUMENT && !frame);
    auto plain = build(engine, options, "A é B");
    for (double progress = 0; progress < 8; progress += 0.5) {
        assert(markline_document_playback_frame(plain, progress, -1, 1, &frame) == MARKLINE_OK);
        assert(markline_playback_frame_view(frame, &view) == MARKLINE_OK);
        // Neither a combining cluster nor its UTF-8 code point is split.
        assert(view.source_end != 3 && view.source_end != 4);
        assert(std::string(view.text, view.text_length) != "A e");
        markline_playback_frame_release(frame); frame = nullptr;
    }
    assert(markline_document_playback_frame(plain, NAN, -1, 0, &frame) == MARKLINE_INVALID_ARGUMENT && !frame);
    assert(markline_document_advance_playback(plain, 0, -1, nullptr, 0, &nativeAdvance) == MARKLINE_INVALID_ARGUMENT);
    assert(markline_document_advance_playback(plain, 0, INFINITY, nullptr, 0, &nativeAdvance) == MARKLINE_INVALID_ARGUMENT);
    assert(markline_document_advance_playback(plain, 0, 1, &viewport, 1, &nativeAdvance) == MARKLINE_INVALID_ARGUMENT);
    markline_document_release(plain);
}

int main(int argc, char** argv) {
    assert(argc == 3);
    std::ifstream input(argv[1], std::ios::binary);
    assert(input);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    std::ifstream fallbackInput(argv[2], std::ios::binary);
    assert(fallbackInput);
    std::vector<uint8_t> symbols{std::istreambuf_iterator<char>(fallbackInput), std::istreambuf_iterator<char>()};
    MarklineFontSource font[2]{{"Test", bytes.data(), bytes.size(), 0, 0}, {"Symbols", symbols.data(), symbols.size(), 0, 0}};
    MarklineEngine* engine = nullptr;
    assert(markline_engine_create(font, 2, &engine) == MARKLINE_OK);
    MarklineEngine* other = nullptr;
    font[0].family = "Other";
    assert(markline_engine_create(font, 2, &other) == MARKLINE_OK);
    // FFI input arrays can be freed immediately; the engine owns an immutable copy.
    std::fill(bytes.begin(), bytes.end(), 0); bytes.clear(); bytes.shrink_to_fit();
    symbols.clear(); symbols.shrink_to_fit();
    MarklineOptions options;
    markline_options_init(&options);
    options.width = 240;
    verifyImages(engine, options);
    verifyPlayback(engine, options);
    verifyQueries(engine, options);
    verifySelection(engine, options);
    auto empty = build(engine, options, "");
    assert(content(empty).empty() && content(empty, true).empty());
    markline_document_release(empty);
    const std::string source = "# Heading\n\nA **bold** and *italic* paragraph with `code` and [link](https://example.com).\n\n- first\n- second\n\n> quoted text\n\n| A | B |\n| --- | --- |\n| one | two |\n\n```json\n{\"answer\":42}\n```\n";
    auto document = build(engine, options, source);
    assert(content(document, true) == source);
    auto rendered = content(document);
    assert(rendered.find("Heading") != std::string::npos);
    assert(rendered.find("**") == std::string::npos);
    assert(rendered.find("quoted text") != std::string::npos);
    MarklineDocumentSize dimensions{};
    assert(markline_document_size(document, &dimensions) == MARKLINE_OK && dimensions.height > 100 && dimensions.width > 0);
    size_t readingCount = 0;
    assert(markline_document_accessibility_count(document, &readingCount) == MARKLINE_OK && readingCount > 0);
    bool headingRead = false, codeRead = false, linkRead = false;
    for (size_t i = 0; i < readingCount; ++i) {
        MarklineAccessibilityNodeView node{};
        assert(markline_document_accessibility_node(document, i, &node) == MARKLINE_OK);
        const std::string label(node.label, node.label_length);
        assert(std::isfinite(node.x) && std::isfinite(node.y) && node.width >= 0 && node.height >= 0);
        if (node.role == 15) { headingRead = label == "Heading" && node.heading_level == 1; }
        if (node.role == 8) { codeRead = label.find("answer") != std::string::npos && node.block_identifier_length > 0; }
        if (node.role == 5) {
            linkRead = label == "link";
            assert(std::string(node.url, node.url_length) == "https://example.com");
            int32_t index = -1;
            assert(markline_document_hit_link(document, node.x + node.width / 2, node.y + node.height / 2, &index) == MARKLINE_OK);
            assert(index == static_cast<int32_t>(i));
        }
    }
    assert(headingRead && codeRead && linkRead);
    int32_t miss = 123;
    assert(markline_document_hit_link(document, -1, -1, &miss) == MARKLINE_OK && miss == -1);
    assert(markline_document_hit_link(document, std::numeric_limits<double>::quiet_NaN(), 0, &miss) == MARKLINE_INVALID_ARGUMENT && miss == -1);
    MarklineAccessibilityNodeView missingNode{};
    assert(markline_document_accessibility_node(document, readingCount, &missingNode) == MARKLINE_INVALID_ARGUMENT);
    assert(markline_document_accessibility_count(nullptr, &readingCount) == MARKLINE_INVALID_ARGUMENT);
    // Concurrent readers share one immutable node/string snapshot.
    auto readNodes = [&] {
        size_t count = 0;
        assert(markline_document_accessibility_count(document, &count) == MARKLINE_OK);
        for (size_t i = 0; i < count; ++i) {
            MarklineAccessibilityNodeView n{};
            assert(markline_document_accessibility_node(document, i, &n) == MARKLINE_OK);
        }
    };
    auto reader = std::async(std::launch::async, readNodes); readNodes(); reader.get();
    char sentinel = '!'; size_t required = 0;
    assert(markline_document_copy_text(document, 0, &sentinel, 1, &required) == MARKLINE_BUFFER_TOO_SMALL && sentinel == '!');
    MarklinePaintList* paint = nullptr;
    assert(markline_document_create_paint_list(document, -1, 0, 0, 0xff123456, &paint) == MARKLINE_OK);
    const MarklinePaintItem* items = nullptr;
    size_t itemCount = 0, resourceCount = 0;
    assert(markline_paint_list_items(paint, &items, &itemCount, &resourceCount) == MARKLINE_OK);
    assert(itemCount > 0 && resourceCount > 0);
    size_t paths = 0;
    for (size_t i = 0; i < itemCount; ++i) {
        assert(std::isfinite(items[i].x) && std::isfinite(items[i].y));
        if (items[i].kind == MARKLINE_PAINT_PATH) {
            ++paths;
            assert(items[i].resource_index < resourceCount && items[i].scale_x > 0 && items[i].scale_y < 0);
            MarklinePaintResourceView resource{};
            assert(markline_paint_list_resource(paint, items[i].resource_index, &resource) == MARKLINE_OK);
            assert(resource.command_count > 0 && resource.commands && !resource.png_size);
        }
    }
    assert(paths > resourceCount); // Repeated glyphs share contours, not repeated arrays.
    size_t blockCount = 0;
    assert(markline_document_block_count(document, &blockCount) == MARKLINE_OK && blockCount >= 2);
    for (size_t index = 0; index < blockCount; ++index) {
        MarklineBlockView block{};
        assert(markline_document_block(document, index, &block) == MARKLINE_OK);
        assert(block.width > 0 && block.height > 0 && block.identifier_length > 0);
        MarklinePaintList* body = nullptr;
        assert(markline_document_create_paint_list(document, static_cast<int32_t>(index), 0, 0, 0xff123456, &body) == MARKLINE_OK);
        markline_paint_list_release(body);
        MarklinePaintList* gutter = nullptr;
        assert(markline_document_create_paint_list(document, static_cast<int32_t>(index), 1, 0, 0xff123456, &gutter) == MARKLINE_OK);
        markline_paint_list_release(gutter);
        if (block.kind == 1) assert(block.code_text_length > 0);
        MarklinePaintList* background = nullptr;
        assert(markline_document_create_paint_list(document, static_cast<int32_t>(index), 0, 1, 0xff123456, &background) == MARKLINE_OK);
        const MarklinePaintItem* backgroundItems = nullptr;
        size_t backgroundCount = 0, backgroundResources = 0;
        assert(markline_paint_list_items(background, &backgroundItems, &backgroundCount, &backgroundResources) == MARKLINE_OK);
        assert(backgroundCount > 0 && backgroundResources == 0);
        for (size_t i = 0; i < backgroundCount; ++i) assert(backgroundItems[i].kind == MARKLINE_PAINT_RECT);
        markline_paint_list_release(background);
        MarklinePaintList* foreground = nullptr;
        assert(markline_document_create_paint_list(document, static_cast<int32_t>(index), 0, 2, 0xff123456, &foreground) == MARKLINE_OK);
        const MarklinePaintItem* foregroundItems = nullptr;
        size_t foregroundCount = 0, foregroundResources = 0;
        assert(markline_paint_list_items(foreground, &foregroundItems, &foregroundCount, &foregroundResources) == MARKLINE_OK);
        assert(foregroundCount > 0 && foregroundResources > 0);
        markline_paint_list_release(foreground);
        assert(markline_document_create_paint_list(document, -1, 0, 1, 0xff123456, &foreground) == MARKLINE_INVALID_ARGUMENT && !foreground);
        assert(markline_document_create_paint_list(document, static_cast<int32_t>(index), 0, 3, 0xff123456, &foreground) == MARKLINE_INVALID_ARGUMENT && !foreground);
    }
    MarklinePaintResourceView missingResource{};
    assert(markline_paint_list_resource(paint, resourceCount, &missingResource) == MARKLINE_INVALID_ARGUMENT);
    auto retainedPaint = markline_paint_list_retain(paint);
    markline_paint_list_release(paint);
    auto retained = markline_document_retain(document);
    markline_document_release(document);
    assert(content(retained) == rendered);

    auto invalidOptions = options;
    invalidOptions.width = std::numeric_limits<double>::quiet_NaN();
    MarklineDocument* invalid = nullptr;
    assert(markline_document_build(engine, &invalidOptions, nullptr, 0, &invalid) == MARKLINE_INVALID_ARGUMENT && !invalid);

    MarklineStream* stream = nullptr;
    assert(markline_stream_create(engine, &options, &stream) == MARKLINE_OK);
    const std::string first = "Hello [title](https://";
    MarklineStreamUpdate update{};
    assert(markline_stream_append(stream, utf8(first), first.size(), &update) == MARKLINE_OK);
    assert(update.document && update.revision == 1 && !update.final_update);
    assert(content(update.document, true) == first);
    assert(content(update.document).find("https://") == std::string::npos);
    markline_document_release(update.document);
    const std::string rest = "example.com)\n\n```json\n{\"value\":1}\n```\n";
    assert(markline_stream_append(stream, utf8(rest), rest.size(), &update) == MARKLINE_OK);
    markline_document_release(update.document);
    assert(markline_stream_finish(stream, &update) == MARKLINE_OK && update.final_update);
    auto streamed = update.document;
    auto whole = build(engine, options, first + rest);
    assert(content(streamed) == content(whole));
    MarklineDocumentSize streamSize{}, wholeSize{};
    markline_document_size(streamed, &streamSize); markline_document_size(whole, &wholeSize);
    assert(streamSize.width == wholeSize.width && streamSize.height == wholeSize.height);
    assert(markline_stream_append(stream, nullptr, 0, &update) == MARKLINE_CLOSED && !update.document);
    markline_stream_release(stream);
    markline_document_release(whole);

    // Separate builds on a shared immutable engine and an independent engine
    // must not leak the thread-local factory scope across workers.
    auto run = [&](MarklineEngine* current, double width) {
        auto config = options; config.width = width;
        for (int i = 0; i < 5; ++i) {
            auto value = build(current, config, source);
            assert(content(value) == rendered);
            markline_document_release(value);
        }
    };
    auto a = std::async(std::launch::async, run, engine, 240);
    auto b = std::async(std::launch::async, run, engine, 320);
    auto c = std::async(std::launch::async, run, other, 280);
    a.get(); b.get(); c.get();
    markline_engine_release(engine); markline_engine_release(other);
    assert(content(retained) == rendered && !content(streamed).empty());
    markline_document_release(retained); markline_document_release(streamed);
    // Contours are independent of both the document and its font-engine lifetime.
    assert(markline_paint_list_items(retainedPaint, &items, &itemCount, &resourceCount) == MARKLINE_OK && itemCount > 0);
    markline_paint_list_release(retainedPaint);
    std::cout << "C ABI: full Markdown, stream parity, ownership, argument validation, buffers and background builds OK\n";
}
