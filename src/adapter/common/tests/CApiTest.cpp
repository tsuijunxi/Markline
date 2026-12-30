//
//  CApiTest.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "markline.h"
#include <cassert>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <limits>
#include <mutex>
#include <string>
#include <utility>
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

static void verifyReadingActivation(MarklineEngine* engine, const MarklineOptions& defaults) {
    auto options=defaults;options.width=110;
    auto* document=build(engine,options,"WWWW [WWW x](https://example.test/wrapped) suffix");
    size_t count=0;assert(markline_document_accessibility_count(document,&count)==MARKLINE_OK);
    bool tested=false;
    for(size_t i=0;i<count;++i) {
        MarklineAccessibilityNodeView node{};
        assert(markline_document_accessibility_node(document,i,&node)==MARKLINE_OK);
        MarklineActivation* event=nullptr;
        assert(markline_document_activate_reading_node(document,node.identifier,&event)==MARKLINE_OK);
        if(node.role!=5) {assert(!event);continue;}
        assert(event);tested=true;
        MarklineActivationView info{};assert(markline_activation_view(event,&info)==MARKLINE_OK);
        assert(info.origin==1 && std::string(info.url,info.url_length)=="https://example.test/wrapped");
        MarklineActionDecision decision{};
        assert(markline_document_complete_activation(document,event,0,&decision)==MARKLINE_OK && decision.should_execute);
        markline_activation_release(event);event=nullptr;
        // The merged bounds center is on whitespace, not this link's glyphs.
        assert(markline_document_activate(document,node.x+node.width/2,node.y+node.height/2,-1,1,&event)==MARKLINE_OK && !event);
    }
    assert(tested);
    MarklineActivation* missing=nullptr;
    assert(markline_document_activate_reading_node(document,INT32_MAX,&missing)==MARKLINE_OK && !missing);
    assert(markline_document_activate_reading_node(document,-1,&missing)==MARKLINE_INVALID_ARGUMENT && !missing);
    markline_document_release(document);
}

static void verifyAlignment(MarklineEngine* engine, const MarklineOptions& defaults) {
    for (int32_t value : {-1, 5, INT32_MAX}) {
        auto options = defaults; options.alignment = value;
        MarklineDocument* rejected = nullptr;
        assert(markline_document_build(engine, &options, utf8("Short."), 6, &rejected) == MARKLINE_INVALID_ARGUMENT && !rejected);
        MarklineStream* stream = nullptr;
        assert(markline_stream_create(engine, &options, &stream) == MARKLINE_INVALID_ARGUMENT && !stream);
    }
}

static void verifyStyle(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source = "# Heading\n\nFirst paragraph.\n\nSecond paragraph.\n\n```txt\nlong code line long code line long code line\n```\n";
    MarklineLayoutStyle style{}; markline_layout_style_init(&style);
    style.heading_font_scales[0] = 2;
    style.paragraph_spacing = 3;
    style.code_line_numbers = 0; style.code_language = 1; style.code_copy_button = 1;
    style.color_mask = 1u << 5; style.colors[5] = 0xff123456;
    style.syntax_color_mask = 1; style.syntax_colors[0] = 0xffe21357;
    MarklineDocument* custom = nullptr;
    assert(markline_document_build_styled(engine, &options, &style, utf8(source), source.size(), &custom) == MARKLINE_OK && custom);
    auto baseline = build(engine, options, source);
    MarklineDocumentSize size{}, original{};
    markline_document_size(custom, &size); markline_document_size(baseline, &original);
    assert(size.height > original.height);
    MarklineBlockView block{};
    assert(markline_document_block(custom, 0, &block) == MARKLINE_OK);
    assert(block.pinned_leading_width == 0 && block.shows_code_language && block.shows_code_copy_button);
    MarklinePaintList* paint = nullptr;
    assert(markline_document_create_paint_list(custom, 0, 0, 0, 0xff111111, &paint) == MARKLINE_OK);
    const MarklinePaintItem* items = nullptr; size_t count = 0, resources = 0;
    assert(markline_paint_list_items(paint, &items, &count, &resources) == MARKLINE_OK);
    bool background = false, foreground = false;
    for (size_t i = 0; i < count; ++i) { background |= items[i].argb == 0xff123456; foreground |= items[i].argb == 0xffe21357; }
    assert(background && foreground);
    markline_paint_list_release(paint);
    MarklineDocument* rebuilt = nullptr;
    assert(markline_document_rebuild_resources(custom, &rebuilt) == MARKLINE_OK);
    MarklineDocumentSize rebuiltSize{}; markline_document_size(rebuilt, &rebuiltSize);
    assert(rebuiltSize.height == size.height && content(rebuilt) == content(custom));
    MarklineStream* stream = nullptr;
    assert(markline_stream_create_styled(engine, &options, &style, &stream) == MARKLINE_OK);
    // Input configuration can be changed/freed after creation; stream owns a snapshot.
    style.paragraph_spacing = 0; style.heading_font_scales[0] = 1;
    MarklineStreamUpdate update{};
    assert(markline_stream_append(stream, utf8(source), source.size(), &update) == MARKLINE_OK);
    markline_document_release(update.document);
    assert(markline_stream_finish(stream, &update) == MARKLINE_OK);
    MarklineDocumentSize streamedSize{}; markline_document_size(update.document, &streamedSize);
    assert(streamedSize.height == size.height && content(update.document) == content(custom));
    style.code_font_scale = NAN;
    MarklineDocument* invalid = custom;
    assert(markline_document_build_styled(engine, &options, &style, utf8(source), source.size(), &invalid) == MARKLINE_INVALID_ARGUMENT && !invalid);
    markline_document_release(update.document); markline_stream_release(stream);
    markline_document_release(custom); markline_document_release(baseline); markline_document_release(rebuilt);
}

static void verifyActivation(MarklineEngine* engine, const MarklineOptions& options) {
    auto doc = build(engine, options, "[Open](https://example.test/page)\n\n- [ ] Pending\n\n![Photo](https://example.test/photo.png)");
    size_t count = 0;
    assert(markline_document_accessibility_count(doc, &count) == MARKLINE_OK);
    MarklineActivation* retained = nullptr;
    bool link = false, task = false, image = false;
    for (size_t i = 0; i < count; ++i) {
        MarklineAccessibilityNodeView node{};
        assert(markline_document_accessibility_node(doc, i, &node) == MARKLINE_OK);
        if (node.role != 5 && node.role != 6 && node.role != 7) continue;
        MarklineActivation* event = nullptr;
        assert(markline_document_activate(doc, node.x + node.width / 2, node.y + node.height / 2, -1, 0, &event) == MARKLINE_OK);
        if (!event) continue;
        MarklineActivationView view{};
        assert(markline_activation_view(event, &view) == MARKLINE_OK && view.sequence > 0 && view.generation > 0);
        if (view.kind == 1) link = true;
        if (view.kind == 2) image = true;
        if (view.kind == 3) task = true;
        MarklineActionDecision decision{};
        for (int disposition = 0; disposition < 3; ++disposition) {
            assert(markline_document_complete_activation(doc, event, disposition, &decision) == MARKLINE_OK);
            assert(decision.status == disposition && decision.should_execute == (disposition == 0));
        }
        MarklineActivation* accessible = nullptr;
        assert(markline_document_activate(doc, 0, 0, view.target, 1, &accessible) == MARKLINE_OK && accessible);
        MarklineActivationView accessibleView{};
        assert(markline_activation_view(accessible, &accessibleView) == MARKLINE_OK && accessibleView.origin == 1);
        assert(accessibleView.target == view.target);
        markline_activation_release(accessible);
        if (!retained) retained = event; else markline_activation_release(event);
    }
    assert(link && task && image && retained);
    auto next = build(engine, options, "Different publication.");
    MarklineActionDecision decision{};
    assert(markline_document_complete_activation(next, retained, 0, &decision) == MARKLINE_OK);
    assert(decision.status == 4 && !decision.should_execute);
    assert(markline_document_complete_activation(doc, retained, 3, &decision) == MARKLINE_INVALID_ARGUMENT);
    MarklineActivation* missing = retained;
    assert(markline_document_activate(doc, -100, -100, -1, 0, &missing) == MARKLINE_OK && !missing);
    assert(markline_document_activate(doc, std::numeric_limits<double>::quiet_NaN(), 0, -1, 0, &missing) == MARKLINE_INVALID_ARGUMENT && !missing);
    markline_document_release(doc); markline_document_release(next);
    MarklineActivationView view{};
    assert(markline_activation_view(retained, &view) == MARKLINE_OK && view.path_count > 0);
    markline_activation_release(retained);
}

static void verifySummary(MarklineEngine* engine, const MarklineOptions& options) {
    auto doc = build(engine, options, "First **bold**.\n\nSecond paragraph.\n\nLast.");
    MarklineSummaryInfo info{}; size_t required = 0;
    assert(markline_document_copy_summary(doc, 1, &info, nullptr, 0, &required) == MARKLINE_OK);
    assert(info.truncated && info.line_count > 1 && required > 1);
    std::vector<char> buffer(required, 'x');
    assert(markline_document_copy_summary(doc, 1, &info, buffer.data(), required - 1, &required) == MARKLINE_BUFFER_TOO_SMALL);
    assert(buffer[0] == 'x');
    assert(markline_document_copy_summary(doc, 1, &info, buffer.data(), buffer.size(), &required) == MARKLINE_OK);
    assert(std::string(buffer.data()) == "First bold.");
    assert(markline_document_copy_summary(doc, 0, &info, nullptr, 0, &required) == MARKLINE_OK && !info.truncated);
    assert(markline_document_copy_summary(nullptr, 1, &info, nullptr, 0, &required) == MARKLINE_INVALID_ARGUMENT);
    markline_document_release(doc);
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

static void verifyScheduledStream(MarklineEngine* engine, const MarklineOptions& options) {
    MarklineStream* stream=nullptr;
    assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    assert(markline_stream_configure_scheduling(stream,2,80)==MARKLINE_OK);
    assert(markline_stream_set_build_demand(stream,0)==MARKLINE_OK);
    uint64_t first=0,paused=0,latest=0;
    const std::string initial="Alpha.",chunk=" More.";
    assert(markline_stream_submit(stream,0,utf8(initial),initial.size(),&first)==MARKLINE_OK && first==1);
    int32_t decision=-1,status=-1;uint32_t delay=999;
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==1 && delay==0);
    MarklineStreamUpdate built{};
    assert(markline_stream_render_revision(stream,first,&built,&status)==MARKLINE_OK && status==0 && built.document);
    auto* retained=built.document;
    int32_t published=0;assert(markline_stream_is_published_revision(stream,first,&published)==MARKLINE_OK && published);
    assert(content(retained)==initial);
    assert(markline_stream_render_revision(stream,first,&built,&status)==MARKLINE_OK && status==1 && !built.document);
    assert(markline_stream_configure_scheduling(stream,1,80)==MARKLINE_INVALID_ARGUMENT);
    assert(markline_stream_submit(stream,0,utf8(chunk),chunk.size(),&paused)==MARKLINE_OK);
    assert(markline_stream_submit(stream,0,utf8(chunk),chunk.size(),&latest)==MARKLINE_OK && latest>paused);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==3 && delay==0);
    assert(content(retained)==initial);
    assert(markline_stream_render_revision(stream,paused,&built,&status)==MARKLINE_OK && status==1 && !built.document && built.revision==paused);
    assert(markline_stream_set_build_demand(stream,1)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==1);
    assert(markline_stream_render_revision(stream,latest,&built,&status)==MARKLINE_OK && status==0 && built.document);
    assert(content(built.document)==initial+chunk+chunk);markline_document_release(built.document);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==0);
    assert(markline_stream_set_build_demand(stream,0)==MARKLINE_OK);
    assert(markline_stream_submit(stream,0,utf8(chunk),chunk.size(),&latest)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==3);
    const std::string replaced="Replacement.";
    assert(markline_stream_submit(stream,1,utf8(replaced),replaced.size(),&latest)==MARKLINE_OK);
    assert(markline_stream_is_published_revision(stream,first,&published)==MARKLINE_OK && !published);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==1);
    assert(markline_stream_render_revision(stream,latest,&built,&status)==MARKLINE_OK && status==0);
    assert(content(built.document)==replaced);markline_document_release(built.document);
    assert(markline_stream_submit(stream,0,utf8(chunk),chunk.size(),&latest)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==3);
    uint64_t finalRevision=0;
    assert(markline_stream_submit(stream,2,nullptr,0,&finalRevision)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==1);
    assert(markline_stream_submit(stream,0,utf8(chunk),chunk.size(),&latest)==MARKLINE_CLOSED && latest==0);
    assert(markline_stream_render_revision(stream,finalRevision,&built,&status)==MARKLINE_OK && status==0 && built.final_update);
    assert(content(built.document)==replaced+chunk);
    auto* full=build(engine,options,replaced+chunk);
    MarklineDocumentSize a{},b{};markline_document_size(built.document,&a);markline_document_size(full,&b);
    assert(a.width==b.width && a.height==b.height);markline_document_release(full);markline_document_release(built.document);
    assert(markline_stream_cancel(stream)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==0);
    assert(markline_stream_render_revision(stream,finalRevision,&built,&status)==MARKLINE_OK && status==1 && !built.document);
    markline_stream_release(stream);
    assert(content(retained)==initial);markline_document_release(retained);

    // Both scheduler variants use the same core; coalescing does not consume demand.
    assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    assert(markline_stream_configure_scheduling(stream,1,1000)==MARKLINE_OK);
    assert(markline_stream_submit(stream,0,utf8(initial),initial.size(),&latest)==MARKLINE_OK);
    assert(markline_stream_render_revision(stream,latest,&built,&status)==MARKLINE_OK && status==0);
    markline_document_release(built.document);
    assert(markline_stream_set_build_demand(stream,0)==MARKLINE_OK);
    assert(markline_stream_submit(stream,0,utf8(chunk),chunk.size(),&latest)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && (decision==1 || decision==2));
    if(decision==2) assert(delay>0 && delay<=1000);
    assert(markline_stream_submit(stream,2,nullptr,0,&latest)==MARKLINE_OK);
    assert(markline_stream_next_build_decision(stream,&decision,&delay)==MARKLINE_OK && decision==1);
    assert(markline_stream_render_revision(stream,latest,&built,&status)==MARKLINE_OK && status==0 && built.final_update);
    markline_document_release(built.document);markline_stream_release(stream);

    // Ingestion proceeds concurrently with the single build worker without losing input.
    assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    std::atomic<uint64_t> current{0};
    auto rendering=std::async(std::launch::async,[&] {
        for(int i=0;i<64;++i) {
            const auto revision=current.load();if(!revision) continue;
            MarklineStreamUpdate update{};int32_t outcome=4;
            assert(markline_stream_render_revision(stream,revision,&update,&outcome)==MARKLINE_OK);
            if(outcome!=0 && outcome!=1) std::cerr << "Concurrent render status " << outcome << " revision " << revision << "\n";
            assert(outcome==0 || outcome==1);markline_document_release(update.document);
        }
    });
    std::string source;
    for(int i=0;i<64;++i) {
        const std::string part="word"+std::to_string(i)+" ";source+=part;
        assert(markline_stream_submit(stream,0,utf8(part),part.size(),&latest)==MARKLINE_OK);current.store(latest);
    }
    assert(rendering.wait_for(std::chrono::seconds(10))==std::future_status::ready);rendering.get();
    assert(markline_stream_submit(stream,2,nullptr,0,&latest)==MARKLINE_OK);
    assert(markline_stream_render_revision(stream,latest,&built,&status)==MARKLINE_OK && status==0 && built.final_update);
    assert(content(built.document,true)==source);markline_document_release(built.document);markline_stream_release(stream);

    // Invalid control input must not be silently accepted or leave a revision output.
    assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    assert(markline_stream_configure_scheduling(stream,3,80)==MARKLINE_INVALID_ARGUMENT);
    assert(markline_stream_configure_scheduling(stream,2,1001)==MARKLINE_INVALID_ARGUMENT);
    assert(markline_stream_set_build_demand(stream,2)==MARKLINE_INVALID_ARGUMENT);
    assert(markline_stream_submit(stream,3,nullptr,0,&latest)==MARKLINE_INVALID_ARGUMENT && latest==0);
    assert(markline_stream_submit(stream,2,utf8(initial),initial.size(),&latest)==MARKLINE_INVALID_ARGUMENT && latest==0);
    assert(markline_stream_render_revision(stream,0,&built,&status)==MARKLINE_INVALID_ARGUMENT && !built.document && status==4);
    markline_stream_release(stream);
}

// A resource update must not mutate an earlier publication through reused chrome.
static void verifyRelayout(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source = "# Heading\n\nA long paragraph with several words to test wrapping at a different width. A long paragraph with several words to test wrapping at a different width.\n\n<business-card id=\"trip\">\nopaque business HTML\n</business-card>\n\n![photo](https://example.test/relayout-photo.png)\n\nAfter.";
    const std::string body = "# Card heading\n\nBody text with several words and a [link](https://example.test/relayout).";
    MarklineLayoutStyle style{}; markline_layout_style_init(&style); style.heading_font_scales[0]=2;style.paragraph_spacing=2;
    MarklineDocument *original=nullptr,*narrow=nullptr,*whole=nullptr,*rebuilt=nullptr;
    assert(markline_document_build_styled(engine,&options,&style,utf8(source),source.size(),&original)==MARKLINE_OK);
    MarklineDocumentSize initial{};markline_document_size(original,&initial);
    int32_t changed=0;assert(markline_document_publish_image_size(original,0,300,100,&changed)==MARKLINE_OK);
    const double width=options.width/2;
    assert(markline_document_relayout(original,width,&narrow)==MARKLINE_OK);
    auto newOptions=options;newOptions.width=width;
    assert(markline_document_build_styled(engine,&newOptions,&style,utf8(source),source.size(),&whole)==MARKLINE_OK);
    MarklineDocumentSize size{},full{};markline_document_size(narrow,&size);markline_document_size(whole,&full);
    assert(size.width==width && size.height==full.height && size.height>initial.height);
    assert(content(narrow,true)==source && content(narrow)==content(whole));
    MarklineImageView image{};assert(markline_document_image(narrow,0,&image)==MARKLINE_OK);
    assert(std::abs(image.height/image.width-1.0/3.0)<0.001);
    assert(markline_document_rebuild_resources(narrow,&rebuilt)==MARKLINE_OK);
    MarklineDocumentSize again{};markline_document_size(rebuilt,&again);
    assert(again.width==width && again.height==size.height);
    markline_document_size(original,&again);assert(again.width==initial.width && again.height==initial.height);
    for(double invalid : {0.0,0.5,32769.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        auto* rejected=original;
        assert(markline_document_relayout(original,invalid,&rejected)==MARKLINE_INVALID_ARGUMENT && !rejected);
    }
    markline_document_release(narrow);
    assert(markline_document_relayout(nullptr,width,&narrow)==MARKLINE_INVALID_ARGUMENT && !narrow);
    // Keep the valid result separately; invalid output arguments are reset by contract.
    narrow=nullptr;
    MarklineStream* stream=nullptr;assert(markline_stream_create_styled(engine,&options,&style,&stream)==MARKLINE_OK);
    const std::string pending=source+"\n\nPending [waiting](https://";
    MarklineStreamUpdate update{};assert(markline_stream_append(stream,utf8(pending),pending.size(),&update)==MARKLINE_OK);
    assert(markline_document_relayout(update.document,width,&narrow)==MARKLINE_OK);
    assert(content(narrow,true)==pending && content(narrow)==content(update.document));
    assert(content(narrow).find("https://")==std::string::npos);
    markline_stream_release(stream);markline_document_release(update.document);
    markline_document_release(original);assert(content(narrow,true)==pending);
    markline_document_release(narrow);markline_document_release(whole);markline_document_release(rebuilt);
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

static void verifyLayerLifetime(MarklineEngine* engine, const MarklineOptions& options) {
    auto* document = build(engine, options, "~~~cpp\nint x;\n~~~\n\n~~~cpp\nint y;\n~~~\n");
    // Switching blocks evicts the active layer. Each returned list must stay
    // valid independently of the cache, including after document release.
    MarklinePaintList* first = nullptr;
    assert(markline_document_create_paint_list(document, 0, 0, 2, 0xff111111, &first) == MARKLINE_OK);
    auto read = [](const MarklinePaintList* list) {
        const MarklinePaintItem* items = nullptr;
        size_t count = 0, resources = 0;
        assert(markline_paint_list_items(list, &items, &count, &resources) == MARKLINE_OK);
        assert(count && resources);
        return std::make_pair(count, items[0].origin_x);
    };
    const auto before = read(first);
    for (int index : {1, 0}) {
        MarklinePaintList* next = nullptr;
        assert(markline_document_create_paint_list(document, index, 0, 2, 0xff111111, &next) == MARKLINE_OK);
        if (index == 0) assert(read(next) == before);
        markline_paint_list_release(next);
    }
    markline_document_release(document);
    assert(read(first) == before);
    markline_paint_list_release(first);
}

static void verifyIncrementalPaint(MarklineEngine* engine, MarklineEngine* other, const MarklineOptions& options) {
    // Each fixed line number is one command. A single list never has
    // children, so crossing a one-list boundary must materialize every page.
    for (int lines : {16, 17, 31, 32, 33, 63, 64, 99}) {
        std::string code = "~~~txt\n";
        for (int i = 0; i < lines; ++i) code += "line\n";
        auto* a = build(engine, options, code);
        auto* b = build(engine, options, code + "tail\n");
        auto* ca = markline_paint_cache_create();
        auto* cb = markline_paint_cache_create();
        MarklinePaintPages *first = nullptr, *second = nullptr;
        MarklinePaintList *const *old = nullptr, *const *next = nullptr;
        size_t n = 0, m = 0;
        assert(markline_document_create_paint_pages(a, nullptr, 0, 1, 0xff123456, ca, nullptr, &first, &old, &n) == MARKLINE_OK);
        assert(markline_document_create_paint_pages(b, a, 0, 1, 0xff123456, cb, ca, &second, &next, &m) == MARKLINE_OK);
        assert(n && m);
        if (lines == 31) assert(n == 4 && m == 1);
        if (lines == 16 || lines == 32) assert(n == 1 && m == 2);
        if (lines == 63) assert(n == 5 && m == 2);
        if (lines == 64) assert(n == 2 && m == 3 && !next[1]);
        if (n == 1 || m == 1 || lines == 99) {
            for (size_t page = 0; page < m; ++page) assert(next[page]);
        } else {
            assert(!next[0]);
        }
        markline_paint_pages_release(first);
        markline_paint_cache_release(ca);
        markline_document_release(a);
        assert(m && next[m - 1]);
        markline_paint_pages_release(second);
        markline_paint_cache_release(cb);
        markline_document_release(b);
    }
    {
        std::string code = "~~~txt\n";
        for (int i = 0; i < 160; ++i) code += "stable line\n";
        auto* a = build(engine, options, code);
        auto* b = build(engine, options, code + "new tail\n");
        auto* ca = markline_paint_cache_create();
        auto* cb = markline_paint_cache_create();
        MarklinePaintPages *first = nullptr, *second = nullptr;
        MarklinePaintList *const *old = nullptr, *const *next = nullptr;
        size_t n = 0, m = 0;
        assert(markline_document_create_paint_pages(a, nullptr, 0, 0, 0xff123456, ca, nullptr, &first, &old, &n) == MARKLINE_OK);
        assert(n >= 3 && old[0] && old[n - 1]);
        assert(markline_document_create_paint_pages(b, a, 0, 0, 0xff123456, cb, ca, &second, &next, &m) == MARKLINE_OK);
        assert(m >= n && !next[0] && next[m - 1]);
        auto* tail = markline_paint_list_retain(next[m - 1]);
        markline_paint_pages_release(first);
        markline_paint_pages_release(second);
        markline_paint_cache_release(ca);
        markline_paint_cache_release(cb);
        markline_document_release(a);
        markline_document_release(b);
        const MarklinePaintItem* items = nullptr;
        size_t count = 0, resources = 0;
        assert(markline_paint_list_items(tail, &items, &count, &resources) == MARKLINE_OK && count);
        markline_paint_list_release(tail);
    }
    MarklineStream* stream = nullptr;
    assert(markline_stream_create_playback(engine, &options, nullptr, &stream) == MARKLINE_OK);
    const std::string prefix = "abc\n\n```txt\nabc\n```\n\nabc.";
    const std::string suffix = "\n\nabcd.";
    MarklineStreamUpdate first{}, next{};
    assert(markline_stream_append(stream, utf8(prefix), prefix.size(), &first) == MARKLINE_OK);
    assert(markline_stream_append(stream, utf8(suffix), suffix.size(), &next) == MARKLINE_OK);
    markline_stream_release(stream);
    uint32_t mask = 0;
    assert(markline_document_reusable_block(next.document, first.document, 0, &mask) == MARKLINE_OK && (mask & 1));
    {
        MarklineBlockView view{};
        uint32_t batch = 0;
        assert(markline_document_block_batch(next.document, first.document, 1, &view, &batch) == MARKLINE_OK);
        assert(batch == mask && view.identifier_length);
        assert(markline_document_block_batch(next.document, first.document, 0, nullptr, nullptr) == MARKLINE_INVALID_ARGUMENT);
        assert(markline_document_block_batch(next.document, first.document, 1, &view, nullptr) == MARKLINE_INVALID_ARGUMENT);
        assert(markline_document_block_batch(next.document, nullptr, 1, &view, &batch) == MARKLINE_OK && !batch);
    }
    auto edited = build(engine, options, "abc\n\n```txt\ncba\n```\n\nabc.");
    assert(markline_document_reusable_block(edited, first.document, 0, &mask) == MARKLINE_OK && !(mask & 1));
    markline_document_release(edited);

    auto* prior = markline_paint_cache_create();
    auto* current = markline_paint_cache_create();
    auto* fresh = markline_paint_cache_create();
    assert(prior && current && fresh);
    auto paint = [](MarklineDocument* doc, MarklinePaintCache* cache, const MarklinePaintCache* old,
                    int32_t block = -1) {
        MarklinePaintList* list = nullptr;
        assert(markline_document_create_cached_paint_list(doc, block, 0, 0, 0xff123456, cache, old, &list) == MARKLINE_OK);
        size_t items = 0, resources = 0, hits = 0, misses = 0;
        const MarklinePaintItem* data = nullptr;
        assert(markline_paint_list_items(list, &data, &items, &resources) == MARKLINE_OK && items);
        for (size_t i = 0; i < resources; ++i) {
            MarklinePaintResourceView view{};
            uint32_t slots[2]{};
            assert(markline_paint_list_cached_resource(list, i, &view, slots) == MARKLINE_OK);
            if (slots[1]) {
                assert(slots[0] && !view.command_count && !view.png_size);
                ++hits;
            } else if (view.command_count) {
                assert(slots[0]);
                ++misses;
            }
        }
        markline_paint_list_release(list);
        return std::make_pair(hits, misses);
    };
    // A block skipped twice must still supply all its paths on the next
    // recording. Each successor owns its own index even after its parent dies.
    auto* layer = markline_paint_cache_create();
    const auto glyphCount = paint(first.document, layer, nullptr, 0).second;
    assert(glyphCount);
    const uint32_t* slots = nullptr;
    size_t count = 0;
    assert(markline_paint_cache_carry_blocks(layer, layer, &mask, 1, &slots, &count) == MARKLINE_INVALID_ARGUMENT);
    for (int generation = 0; generation < 2; ++generation) {
        auto* child = markline_paint_cache_create();
        const uint32_t body = 1;
        assert(markline_paint_cache_carry_blocks(child, layer, &body, 1, &slots, &count) == MARKLINE_OK);
        assert(count == glyphCount);
        for (size_t i = 0; i < count; ++i) assert(slots[i] == i + 1);
        markline_paint_cache_release(layer);
        layer = child;
    }
    auto* redraw = markline_paint_cache_create();
    auto reused = paint(next.document, redraw, layer, 0);
    assert(reused.first == glyphCount && !reused.second);
    markline_paint_cache_release(redraw);

    // Another block has already populated the same slots. Carrying the first
    // block must not assign duplicates, but it must still inherit membership.
    auto* pair = build(engine, options, prefix + "\n\n```txt\nabc\n```\n");
    auto* shared = markline_paint_cache_create();
    assert(paint(pair, shared, layer, 1).first == glyphCount);
    markline_document_release(pair);
    const uint32_t body = 1, pinned = 2;
    const uint32_t masksForPair[] = {body, 0};
    assert(markline_paint_cache_carry_blocks(shared, layer, masksForPair, 2, &slots, &count) == MARKLINE_OK && !count);
    auto* inherited = markline_paint_cache_create();
    assert(markline_paint_cache_carry_blocks(inherited, shared, &body, 1, &slots, &count) == MARKLINE_OK);
    assert(count == glyphCount);
    markline_paint_cache_release(shared);
    markline_paint_cache_release(inherited);

    // A dropped body must not survive a pinned-only or empty successor.
    for (const uint32_t* masks : {&pinned, static_cast<const uint32_t*>(nullptr)}) {
        auto* dropped = markline_paint_cache_create();
        assert(markline_paint_cache_carry_blocks(dropped, layer, masks, masks ? 1 : 0, &slots, &count) == MARKLINE_OK);
        assert(!count);
        auto* rerecord = markline_paint_cache_create();
        assert(paint(next.document, rerecord, dropped, 0).second == glyphCount);
        markline_paint_cache_release(rerecord);
        markline_paint_cache_release(dropped);
    }
    markline_paint_cache_release(layer);

    const auto original = paint(first.document, prior, nullptr);
    assert(!original.first && original.second);
    markline_document_release(first.document);
    const auto delta = paint(next.document, current, prior);
    assert(delta.first == original.second && delta.second);
    markline_paint_cache_release(prior);
    auto different = build(other, options, prefix);
    assert(!paint(different, fresh, current).first);
    markline_document_release(different);
    markline_paint_cache_release(fresh);
    markline_paint_cache_release(current);
    markline_document_release(next.document);
}

int main(int argc, char** argv) {
    assert(argc == 3 || argc == 4);
    std::ifstream input(argv[1], std::ios::binary);
    assert(input);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    std::ifstream fallbackInput(argv[2], std::ios::binary);
    assert(fallbackInput);
    std::vector<uint8_t> symbols{std::istreambuf_iterator<char>(fallbackInput), std::istreambuf_iterator<char>()};
    std::ifstream taskInput(argc == 4 ? argv[3] : argv[2], std::ios::binary);
    assert(taskInput);
    std::vector<uint8_t> taskSymbols{std::istreambuf_iterator<char>(taskInput), std::istreambuf_iterator<char>()};
    MarklineFontSource font[3]{{"Test", bytes.data(), bytes.size(), 0, 0}, {"Symbols", symbols.data(), symbols.size(), 0, 0},
        {"TaskSymbols", taskSymbols.data(), taskSymbols.size(), 0, 0}};
    MarklineEngine* engine = nullptr;
    assert(markline_engine_create(font, 3, &engine) == MARKLINE_OK);
    MarklineEngine* other = nullptr;
    font[0].family = "Other";
    assert(markline_engine_create(font, 3, &other) == MARKLINE_OK);
    // FFI input arrays can be freed immediately; the engine owns an immutable copy.
    std::fill(bytes.begin(), bytes.end(), 0); bytes.clear(); bytes.shrink_to_fit();
    symbols.clear(); symbols.shrink_to_fit();
    MarklineOptions options;
    markline_options_init(&options);
    options.width = 240;
    verifyImages(engine, options);
    verifyPlayback(engine, options);
    verifyLayerLifetime(engine, options);
    verifyIncrementalPaint(engine, other, options);
    verifyQueries(engine, options);
    verifySelection(engine, options);
    verifySummary(engine, options);
    verifyActivation(engine, options);
    verifyStyle(engine, options);
    verifyAlignment(engine, options);
    verifyReadingActivation(engine, options);
    verifyRelayout(engine, options);
    verifyScheduledStream(engine, options);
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
