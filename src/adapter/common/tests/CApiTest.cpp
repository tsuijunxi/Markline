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

struct MeasureProbe {
    std::atomic<int> calls{0}, releases{0}, mode{0};
    std::mutex mutex;
    std::vector<std::future<void>> completions;
};
static void dispatchMeasuredView(void* data, MarklineCustomMeasureRequest* request) {
    auto& probe=*static_cast<MeasureProbe*>(data);
    if (!request) { ++probe.releases;return; }
    ++probe.calls;
    auto completion=std::async(std::launch::async,[&probe,request] {
        assert(request->font_size>0 && request->font_family_length>0);
        bool title=false;
        for (size_t i=0;i<request->attribute_count;++i) {
            const auto& attr=request->attributes[i];
            if (std::string(attr.name,attr.name_length)=="title") title=std::string(attr.value,attr.value_length)=="Offer";
        }
        assert(title);
        if (probe.mode==1) {
            assert(markline_custom_measure_complete(request,MARKLINE_INTERNAL_ERROR,nullptr)==MARKLINE_OK);
            return;
        }
        const double width=request->max_width>0 ? request->max_width : 80;
        MarklineCustomViewSize size{width/2,request->font_size,3};
        if (probe.mode==2) size.width=std::numeric_limits<double>::quiet_NaN();
        assert(markline_custom_measure_complete(request,MARKLINE_OK,&size)==(probe.mode==2 ? MARKLINE_INVALID_ARGUMENT : MARKLINE_OK));
    });
    std::lock_guard<std::mutex> lock(probe.mutex);
    probe.completions.push_back(std::move(completion));
}
static void verifyMeasuredCustomViews(MarklineEngine* engine, const MarklineOptions& defaults) {
    MeasureProbe probe;
    MarklineCustomMeasureHandler* handler=nullptr;
    assert(markline_custom_measure_handler_create(dispatchMeasuredView,&probe,&handler)==MARKLINE_OK);
    auto options=defaults;
    MarklineCustomViewDefinition definition{"badge","measured",0,0,0,handler};
    options.custom_views=&definition;options.custom_view_count=1;
    const std::string source="<badge id=\"measured\" title=\"Offer\"/>";
    auto* doc=build(engine,options,source);
    markline_custom_measure_handler_release(handler); // Only native captured definitions own it now.
    assert(probe.releases==0 && probe.calls>0);
    MarklineCustomViewView initial{},changed{};
    assert(markline_document_custom_view(doc,0,&initial)==MARKLINE_OK);
    assert(initial.width>0 && std::abs(initial.height-options.font_size-3)<.001);
    MarklineDocument* narrow=nullptr;
    assert(markline_document_relayout(doc,options.width/2,&narrow)==MARKLINE_OK);
    assert(markline_document_custom_view(narrow,0,&changed)==MARKLINE_OK && changed.width<initial.width);
    assert(markline_document_custom_view(doc,0,&changed)==MARKLINE_OK && changed.width==initial.width);
    probe.mode=1;
    MarklineDocument* rejected=nullptr;
    assert(markline_document_relayout(doc,100,&rejected)!=MARKLINE_OK && !rejected);
    probe.mode=2;
    assert(markline_document_relayout(doc,100,&rejected)!=MARKLINE_OK && !rejected);
    probe.mode=0;
    MarklineStream* stream=nullptr;
    assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    MarklineStreamUpdate update{};
    assert(markline_stream_append(stream,utf8(source),source.size(),&update)==MARKLINE_OK && update.document);
    markline_stream_release(stream);
    markline_document_release(doc);markline_document_release(narrow);
    assert(probe.releases==0); // Published stream document still retains the callback.
    MarklineDocument* rebuilt=nullptr;
    assert(markline_document_relayout(update.document,100,&rebuilt)==MARKLINE_OK);
    markline_document_release(update.document);markline_document_release(rebuilt);
    assert(probe.releases==1);
    for (auto& completion:probe.completions) completion.get();
}

static void verifyCustomViews(MarklineEngine* engine, const MarklineOptions& defaults) {
    auto options=defaults;
    MarklineCustomViewDefinition definition{"badge","sku",64,18,6};
    options.custom_views=&definition; options.custom_view_count=1;
    const std::string source="Before <badge id=\"sku\" title=\"offer\" data-role=\"stripped\" alt=\"Badge\"/> after.\n\n| A | B |\n|---|---|\n| Cell | <badge id=\"sku\" alt=\"Table badge\"/> |\n";
    auto* doc=build(engine,options,source);
    size_t count=0;assert(markline_document_custom_view_count(doc,&count)==MARKLINE_OK && count==2);
    MarklineCustomViewView first{},table{};
    assert(markline_document_custom_view(doc,0,&first)==MARKLINE_OK);
    assert(markline_document_custom_view(doc,1,&table)==MARKLINE_OK);
    assert(first.width==64 && first.height==24 && std::abs(first.baseline-first.y-18)<0.001);
    assert(!first.block_identifier_length && table.block_identifier_length>0);
    assert(std::string(first.identifier,first.identifier_length)!=std::string(table.identifier,table.identifier_length));
    bool attr=false;for(size_t i=0;i<first.attribute_count;++i) {
        const auto& value=first.attributes[i];
        if(std::string(value.name,value.name_length)=="title") attr=std::string(value.value,value.value_length)=="offer";
    }
    assert(attr);
    for(int32_t block : {-1,0}) {
        MarklinePaintList* paint=nullptr;assert(markline_document_create_paint_list(doc,block,0,0,0xff111111,&paint)==MARKLINE_OK && paint);
        markline_paint_list_release(paint);
    }
    definition.width=120; // Native documents must own the captured definition.
    MarklineDocument *rebuilt=nullptr,*narrow=nullptr;
    assert(markline_document_rebuild_resources(doc,&rebuilt)==MARKLINE_OK);
    assert(markline_document_relayout(doc,180,&narrow)==MARKLINE_OK);
    MarklineCustomViewView again{};
    assert(markline_document_custom_view(rebuilt,0,&again)==MARKLINE_OK && again.width==64);
    assert(markline_document_custom_view(narrow,0,&again)==MARKLINE_OK && again.width==64);
    assert(markline_document_custom_view(doc,0,&again)==MARKLINE_OK && again.x==first.x && again.y==first.y);
    definition.width=64;
    MarklineStream* stream=nullptr;assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    definition.height=80;
    MarklineStreamUpdate update{};assert(markline_stream_append(stream,utf8(source),source.size(),&update)==MARKLINE_OK);
    assert(markline_document_custom_view(update.document,0,&again)==MARKLINE_OK && again.height==24);
    markline_document_release(update.document);
    assert(markline_stream_update_containers(stream,nullptr,0,&update)==MARKLINE_OK);
    assert(markline_document_custom_view(update.document,0,&again)==MARKLINE_OK && again.height==24);
    markline_document_release(update.document);
    assert(markline_stream_finish(stream,&update)==MARKLINE_OK);
    assert(markline_document_custom_view_count(update.document,&count)==MARKLINE_OK && count==2);
    markline_stream_release(stream);markline_document_release(update.document);
    markline_document_release(narrow);markline_document_release(rebuilt);markline_document_release(doc);
    for(double invalid : {-1.0,32769.0,std::numeric_limits<double>::quiet_NaN()}) {
        definition.depth=invalid;MarklineDocument* rejected=nullptr;
        assert(markline_document_build(engine,&options,utf8(source),source.size(),&rejected)==MARKLINE_INVALID_ARGUMENT && !rejected);
    }
}

static void verifyAnonymousCustomViews(MarklineEngine* engine, const MarklineOptions& defaults) {
    auto options = defaults;
    MarklineCustomViewDefinition definition{"stream-badge", nullptr, 104, 18, 6};
    options.custom_views = &definition; options.custom_view_count = 1;
    const std::string source = "<stream-badge>first</stream-badge>\n\n<stream-badge>second</stream-badge>";
    auto* document = build(engine, options, source);
    size_t count = 0;
    assert(markline_document_custom_view_count(document, &count) == MARKLINE_OK && count == 2);
    MarklineCustomViewView first{}, second{};
    assert(markline_document_custom_view(document, 0, &first) == MARKLINE_OK);
    assert(markline_document_custom_view(document, 1, &second) == MARKLINE_OK);
    assert(std::string(first.identifier, first.identifier_length) != std::string(second.identifier, second.identifier_length));
    assert(first.key_length == 0 && second.key_length == 0);
    bool body = false;
    for (size_t i = 0; i < first.attribute_count; ++i) {
        const auto& attribute = first.attributes[i];
        if (std::string(attribute.name, attribute.name_length) == "content")
            body = std::string(attribute.value, attribute.value_length) == "first";
    }
    assert(body);
    markline_document_release(document);
    definition.key = "";
    document = build(engine, options, source); markline_document_release(document);
    const std::string named = "<stream-badge id=\"unknown\">body</stream-badge>";
    document = nullptr;
    assert(markline_document_build(engine, &options, utf8(named), named.size(), &document) != MARKLINE_OK && !document);
}

static void verifyContainers(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source="Before.\n\n<business-card id=\"trip\">\nopaque business content\n</business-card>\n\nAfter.";
    std::string markdown="Inside **body** with [link](https://example.test/card).";
    MarklineContainerDefinition definition{"business-card","trip","description",utf8(markdown),markdown.size(),{100,12,44,12}};
    MarklineDocument* doc=nullptr;
    assert(markline_document_build_containers(engine,&options,nullptr,&definition,1,utf8(source),source.size(),&doc)==MARKLINE_OK && doc);
    size_t count=0; assert(markline_document_container_count(doc,&count)==MARKLINE_OK && count==1);
    MarklineContainerView view{};
    assert(markline_document_container(doc,0,&view)==MARKLINE_OK);
    assert(view.body_x==12 && view.body_y==100 && view.body_width==options.width-24 && view.body_height>0);
    assert(view.height==view.body_y+view.body_height+44);
    assert(std::string(view.key,view.key_length)=="trip");
    assert(std::string(view.region,view.region_length).find("/description")!=std::string::npos);
    MarklinePaintList* paint=nullptr;
    assert(markline_document_create_paint_list(doc,-1,0,0,0xff111111,&paint)==MARKLINE_OK && paint);
    const MarklinePaintItem* items=nullptr;size_t itemCount=0,resourceCount=0;
    assert(markline_paint_list_items(paint,&items,&itemCount,&resourceCount)==MARKLINE_OK && itemCount>0);
    markline_paint_list_release(paint);
    MarklineSelection* selection=nullptr;
    assert(markline_document_select(doc,0,0,0,0,MARKLINE_SELECT_ALL,0,&selection)==MARKLINE_OK);
    MarklineSelectionView selected{};assert(markline_selection_view(selection,&selected)==MARKLINE_OK);
    const std::string copied(selected.text,selected.text_length);
    assert(copied.find("Before.")!=std::string::npos && copied.find("Inside body")!=std::string::npos && copied.find("After.")!=std::string::npos);
    assert(copied.find("opaque business") == std::string::npos);
    markline_selection_release(selection);
    MarklineStream* stream=nullptr;
    assert(markline_stream_create_containers(engine,&options,nullptr,&definition,1,&stream)==MARKLINE_OK);
    markdown.assign(markdown.size(),'x'); // All declarations must have been copied.
    MarklineStreamUpdate update{};
    assert(markline_stream_append(stream,utf8(source),source.size(),&update)==MARKLINE_OK);markline_document_release(update.document);
    const std::string newMarkdown = "# Updated body\n\n" + std::string(12, 'A') + " [new link](https://example.test/new).\n\nA second paragraph.";
    auto changed = definition; changed.markdown=utf8(newMarkdown); changed.markdown_length=newMarkdown.size();
    changed.chrome_insets.top=150;
    MarklineStreamUpdate changedUpdate{};
    assert(markline_stream_update_containers(stream,&changed,1,&changedUpdate)==MARKLINE_OK);
    assert(changedUpdate.revision==2 && !changedUpdate.final_update);
    auto changedDoc=changedUpdate.document;
    assert(content(changedDoc).find("Updated body")!=std::string::npos);
    assert(content(changedDoc,true)==source);
    MarklineContainerView changedView{};
    assert(markline_document_container(changedDoc,0,&changedView)==MARKLINE_OK && changedView.body_y==150);
    assert(markline_document_container(doc,0,&view)==MARKLINE_OK && view.body_y==100);
    assert(content(doc).find("Inside body")!=std::string::npos);
    auto invalidUpdate=changed; invalidUpdate.chrome_insets.top=-1;
    assert(markline_stream_update_containers(stream,&invalidUpdate,1,&changedUpdate)==MARKLINE_INVALID_ARGUMENT && !changedUpdate.document);
    auto missing=changed; missing.key="missing";
    assert(markline_stream_update_containers(stream,&missing,1,&changedUpdate)==MARKLINE_BUILD_FAILED && !changedUpdate.document);
    const std::string suffix="\n\nAppended after declaration update.";
    assert(markline_stream_append(stream,utf8(suffix),suffix.size(),&changedUpdate)==MARKLINE_OK);
    assert(content(changedUpdate.document).find("Updated body")!=std::string::npos);
    assert(content(changedUpdate.document,true)==source+suffix);
    markline_document_release(changedUpdate.document);
    assert(markline_stream_finish(stream,&update)==MARKLINE_OK);
    MarklineDocument* full=nullptr;
    assert(markline_document_build_containers(engine,&options,nullptr,&changed,1,utf8(source+suffix),(source+suffix).size(),&full)==MARKLINE_OK);
    assert(content(update.document)==content(full));
    MarklineContainerView fullView{}, finalView{};
    assert(markline_document_container(full,0,&fullView)==MARKLINE_OK);
    assert(markline_document_container(update.document,0,&finalView)==MARKLINE_OK && finalView.height==fullView.height);
    MarklineDocument* changedRebuilt=nullptr;
    assert(markline_document_rebuild_resources(changedDoc,&changedRebuilt)==MARKLINE_OK);
    assert(content(changedRebuilt)==content(changedDoc));
    assert(markline_stream_update_containers(stream,&changed,1,&changedUpdate)==MARKLINE_CLOSED && !changedUpdate.document);
    markline_document_release(changedRebuilt);markline_document_release(changedDoc);markline_document_release(full);
    MarklineContainerView streamed{};assert(markline_document_container(update.document,0,&streamed)==MARKLINE_OK && streamed.body_y==150);
    MarklineDocument* rebuilt=nullptr;
    assert(markline_document_rebuild_resources(doc,&rebuilt)==MARKLINE_OK);
    MarklineContainerView rebuiltView{};assert(markline_document_container(rebuilt,0,&rebuiltView)==MARKLINE_OK && rebuiltView.height==view.height);
    assert(content(rebuilt)==content(doc));
    auto invalid=definition;invalid.chrome_insets.left=-1;
    MarklineDocument* rejected=doc;
    assert(markline_document_build_containers(engine,&options,nullptr,&invalid,1,utf8(source),source.size(),&rejected)==MARKLINE_INVALID_ARGUMENT && !rejected);
    MarklineContainerDefinition duplicates[]{definition,definition};
    assert(markline_document_build_containers(engine,&options,nullptr,duplicates,2,utf8(source),source.size(),&rejected)==MARKLINE_INVALID_ARGUMENT);
    markline_document_release(doc);markline_document_release(rebuilt);markline_document_release(update.document);markline_stream_release(stream);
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
static void verifyContainerSnapshot(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source = "Before.\n\n<business-card id=\"snapshot\">\nopaque\n</business-card>\n\nAfter.";
    const std::string body = "Before image.\n\n![photo](https://example.test/card-snapshot-capi.png)\n\nAfter image.";
    MarklineContainerDefinition definition{"business-card", "snapshot", "body", utf8(body), body.size(), {40,12,24,12}};
    MarklineStream* stream = nullptr;
    assert(markline_stream_create_containers(engine,&options,nullptr,&definition,1,&stream)==MARKLINE_OK);
    MarklineStreamUpdate first{}, next{};
    assert(markline_stream_append(stream,utf8(source),source.size(),&first)==MARKLINE_OK);
    MarklineContainerView before{};
    assert(markline_document_container(first.document,0,&before)==MARKLINE_OK);
    const auto originalText=content(first.document);
    int32_t changed=0;
    assert(markline_document_publish_image_size(first.document,0,300,100,&changed)==MARKLINE_OK && changed);
    const std::string suffix="\n\nTail.";
    assert(markline_stream_append(stream,utf8(suffix),suffix.size(),&next)==MARKLINE_OK);
    MarklineContainerView after{}, current{};
    assert(markline_document_container(first.document,0,&after)==MARKLINE_OK);
    assert(markline_document_container(next.document,0,&current)==MARKLINE_OK);
    assert(after.body_height==before.body_height && after.height==before.height);
    assert(current.body_height!=before.body_height);
    assert(content(first.document)==originalText);
    markline_document_release(next.document);
    markline_stream_release(stream);
    assert(markline_document_container(first.document,0,&after)==MARKLINE_OK);
    assert(after.body_height==before.body_height && std::string(before.key,before.key_length)=="snapshot");
    markline_document_release(first.document);
}

static void verifyRelayout(MarklineEngine* engine, const MarklineOptions& options) {
    const std::string source = "# Heading\n\nA long paragraph with several words to test wrapping at a different width. A long paragraph with several words to test wrapping at a different width.\n\n<business-card id=\"trip\">\nopaque business HTML\n</business-card>\n\n![photo](https://example.test/relayout-photo.png)\n\nAfter.";
    const std::string body = "# Card heading\n\nBody text with several words and a [link](https://example.test/relayout).";
    MarklineContainerDefinition card{"business-card","trip","body",utf8(body),body.size(),{40,12,24,12}};
    MarklineLayoutStyle style{}; markline_layout_style_init(&style); style.heading_font_scales[0]=2;style.paragraph_spacing=2;
    MarklineDocument *original=nullptr,*narrow=nullptr,*whole=nullptr,*rebuilt=nullptr;
    assert(markline_document_build_containers(engine,&options,&style,&card,1,utf8(source),source.size(),&original)==MARKLINE_OK);
    MarklineDocumentSize initial{};markline_document_size(original,&initial);
    int32_t changed=0;assert(markline_document_publish_image_size(original,0,300,100,&changed)==MARKLINE_OK);
    const double width=options.width/2;
    assert(markline_document_relayout(original,width,&narrow)==MARKLINE_OK);
    auto newOptions=options;newOptions.width=width;
    assert(markline_document_build_containers(engine,&newOptions,&style,&card,1,utf8(source),source.size(),&whole)==MARKLINE_OK);
    MarklineDocumentSize size{},full{};markline_document_size(narrow,&size);markline_document_size(whole,&full);
    assert(size.width==width && size.height==full.height && size.height>initial.height);
    assert(content(narrow,true)==source && content(narrow)==content(whole));
    MarklineContainerView view{};assert(markline_document_container(narrow,0,&view)==MARKLINE_OK);
    assert(view.body_width==width-24 && view.body_y==40);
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
    MarklineStream* stream=nullptr;assert(markline_stream_create_containers(engine,&options,&style,&card,1,&stream)==MARKLINE_OK);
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
    verifyQueries(engine, options);
    verifySelection(engine, options);
    verifySummary(engine, options);
    verifyActivation(engine, options);
    verifyStyle(engine, options);
    verifyAlignment(engine, options);
    verifyReadingActivation(engine, options);
    verifyCustomViews(engine, options);
    verifyAnonymousCustomViews(engine, options);
    verifyMeasuredCustomViews(engine, options);
    verifyContainers(engine, options);
    verifyRelayout(engine, options);
    verifyContainerSnapshot(engine, options);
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
