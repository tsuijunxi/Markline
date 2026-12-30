#include <atomic>
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "markline_custom_element.h"

struct Host {
    std::atomic<int> final{0}, prepared{0}, released{0};
    MarklineCustomElementEvent* container = nullptr;
    double width = 0;
    uint64_t next = 1;
    static void dispatch(void* data, MarklineCustomElementEvent* event) {
        auto& host = *static_cast<Host*>(data);
        if (!event) {
            ++host.final;
            return;
        }
        MarklineCustomElementEventView view{};
        assert(markline_custom_element_event_view(event, &view) == MARKLINE_OK);
        if (view.operation == MARKLINE_CUSTOM_ELEMENT_RELEASE_PRODUCT) {
            assert(view.product_token > 0);
            ++host.released;
            markline_custom_element_event_release(event);
            return;
        }
        MarklineCustomElementResult result{};
        result.handled = 1;
        const bool card = view.input.structure == MARKLINE_CUSTOM_ELEMENT_MARKDOWN_CONTAINER;
        if (view.operation == MARKLINE_CUSTOM_ELEMENT_DECLARE) {
            if (card) {
                static const std::string body = "Body with **bold** and <badge/>";
                result.markdown_identifier = {"slot", 4};
                result.markdown_source = {body.data(), body.size()};
            }
        } else if (view.operation == MARKLINE_CUSTOM_ELEMENT_PREPARE) {
            ++host.prepared;
            if (card) {
                assert(!host.container && view.context.can_measure_markdown);
                host.container = event;
                host.width = view.context.max_width;
                assert(markline_custom_element_measure_markdown(event, 1, host.width - 20) == MARKLINE_OK);
                return;
            }
            result.presentation = 1;
            result.product_token = host.next++;
            result.size = {20, 12, 4};
        } else {
            assert(view.operation == MARKLINE_CUSTOM_ELEMENT_MARKDOWN_MEASURED && view.measure_status == MARKLINE_OK);
            assert(view.measure_height > 0 && host.container);
            result.presentation = 1;
            result.product_token = host.next++;
            result.size = {host.width, view.measure_height + 20, 0};
            result.markdown_rect = {10, 10, host.width - 20, view.measure_height};
            auto* root = host.container;
            host.container = nullptr;
            assert(markline_custom_element_complete(root, MARKLINE_OK, &result) == MARKLINE_OK);
            markline_custom_element_event_release(event);
            return;
        }
        assert(markline_custom_element_complete(event, MARKLINE_OK, &result) == MARKLINE_OK);
    }
};
static void testFormulaReuse(MarklineEngine* engine) {
    Host host;
    MarklineCustomElementHandler* handler = nullptr;
    assert(markline_custom_element_handler_create(Host::dispatch, &host, &handler) == MARKLINE_OK);
    MarklineCustomElementDefinition formula{MARKLINE_CUSTOM_ELEMENT_LATEX, MARKLINE_CUSTOM_ELEMENT_INLINE,
                                             {}, MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX, handler};
    MarklineOptions options;
    markline_options_init(&options);
    options.width = 240;
    options.enable_math = 1;
    options.custom_elements = &formula;
    options.custom_element_count = 1;
    MarklineStream* stream = nullptr;
    formula.flags |= MARKLINE_CUSTOM_ELEMENT_CONCURRENT;
    assert(markline_stream_create(engine, &options, &stream) != MARKLINE_OK);
    formula.flags = MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX;
    assert(markline_stream_create(engine, &options, &stream) == MARKLINE_OK);
    markline_custom_element_handler_release(handler);
    auto replace = [&](const std::string& source) {
        MarklineStreamUpdate update{};
        assert(markline_stream_replace(stream, reinterpret_cast<const uint8_t*>(source.data()),
                                       source.size(), &update) == MARKLINE_OK);
        assert(update.document);
        return update.document;
    };
    auto token = [](MarklineDocument* doc, size_t i) {
        MarklineCustomElementHostView element{};
        assert(markline_document_custom_element_host(doc, i, &element) == MARKLINE_OK);
        return element.product_token;
    };
    auto* first = replace("$x$ and $x$");
    assert(host.prepared == 2 && token(first, 0) != token(first, 1));
    auto* next = replace("$x$ and $y$");
    assert(host.prepared == 3 && token(first, 0) == token(next, 0) && token(first, 1) != token(next, 1));
    markline_document_release(first);
    assert(token(next, 0) != 0);
    MarklineDocument* narrow = nullptr;
    assert(markline_document_relayout(next, 120, &narrow) == MARKLINE_OK && narrow);
    assert(token(next, 0) != token(narrow, 0));
    markline_document_release(narrow);
    markline_document_release(next);
    auto* plain = replace("no formula");
    markline_document_release(plain);
    markline_stream_release(stream);
    assert(host.final == 1 && host.released == host.prepared);
}

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream file(argv[1], std::ios::binary);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    MarklineFontSource font{"Roboto", bytes.data(), bytes.size(), 0, 0};
    MarklineEngine* engine = nullptr;
    assert(markline_engine_create(&font, 1, &engine) == MARKLINE_OK);
    testFormulaReuse(engine);
    Host host;
    MarklineCustomElementHandler* handler = nullptr;
    assert(markline_custom_element_handler_create(Host::dispatch, &host, &handler) == MARKLINE_OK);
    MarklineCustomElementDefinition definitions[] = {{0, 2, {"card", 4}, 1, handler}, {0, 0, {"badge", 5}, 0, handler}};
    MarklineOptions options;
    markline_options_init(&options);
    options.width = 240;
    options.custom_elements = definitions;
    options.custom_element_count = 2;
    const std::string source = "Before\n\n<card>opaque payload</card>\n\nAfter";
    MarklineDocument* doc = nullptr;
    assert(markline_document_build(engine, &options, reinterpret_cast<const uint8_t*>(source.data()), source.size(),
                                   &doc) == MARKLINE_OK);
    assert(doc && host.prepared >= 2);
    size_t count = 0;
    assert(markline_document_custom_element_host_count(doc, &count) == MARKLINE_OK && count == 2);
    bool foundCard = false;
    for (size_t i = 0; i < count; ++i) {
        MarklineCustomElementHostView v{};
        assert(markline_document_custom_element_host(doc, i, &v) == MARKLINE_OK);
        assert(v.product_token && v.rect.width > 0 && v.prepared_size.width > 0);
        if (v.input.structure == 2) {
            foundCard = true;
            assert(v.markdown_rect.height > 0 && v.markdown_rect.width == 220);
        }
    }
    assert(foundCard);
    // Replacing bindings is an input barrier even when ordinary builds are paused.
    MarklineStream* stream=nullptr;
    assert(markline_stream_create(engine,&options,&stream)==MARKLINE_OK);
    MarklineStreamUpdate first{},updated{};
    assert(markline_stream_append(stream,reinterpret_cast<const uint8_t*>(source.data()),source.size(),&first)==MARKLINE_OK);
    assert(markline_stream_set_build_demand(stream,0)==MARKLINE_OK);
    Host replacement;
    MarklineCustomElementHandler* nextHandler=nullptr;
    assert(markline_custom_element_handler_create(Host::dispatch,&replacement,&nextHandler)==MARKLINE_OK);
    MarklineCustomElementDefinition replacements[]={{0,2,{"card",4},1,nextHandler},{0,0,{"badge",5},0,nextHandler}};
    assert(markline_stream_update_custom_elements(stream,replacements,2,&updated)==MARKLINE_OK && updated.document);
    markline_custom_element_handler_release(nextHandler);
    assert(markline_document_custom_element_host_count(first.document,&count)==MARKLINE_OK && count==2);
    markline_stream_release(stream);
    assert(replacement.final==0);
    markline_document_release(updated.document);
    assert(replacement.final==1 && replacement.prepared==replacement.released);
    markline_document_release(first.document);
    markline_custom_element_handler_release(handler);
    MarklineDocument* narrow = nullptr;
    assert(markline_document_relayout(doc, 180, &narrow) == MARKLINE_OK && narrow);
    markline_document_release(doc);
    assert(host.final == 0);
    markline_engine_release(engine);
    assert(host.final == 0);
    markline_document_release(narrow);
    assert(host.final == 1 && host.prepared == host.released);
}
