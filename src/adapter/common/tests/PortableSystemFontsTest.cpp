//
//  PortableSystemFontsTest.cpp
//  Markline
//
//  Created by tsuijunxi on 12/23/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "markline.h"
#include <cassert>
#include <future>
#include <string>
#include <vector>

int main() {
    assert(markline_engine_create_system(nullptr) == MARKLINE_INVALID_ARGUMENT);
    MarklineEngine* engine = nullptr;
    const auto status = markline_engine_create_system(&engine);
#if defined(__APPLE__) || defined(__ANDROID__)
    assert(status == MARKLINE_OK && engine);
    const std::vector<std::string> sources = {
        u8"# 字体回归\n\nEnglish 中文 **粗体 Bold** *Italic*\n\n- 列表圆点\n\n```cpp\nauto value = 123;\n```",
        u8"👩🏽‍💻 👨‍👩‍👧‍👦 🇨🇳 🇯🇵 🇰🇷 🇺🇳 1️⃣ ♥️",
        u8"مرحبا بالعالم\n\nשלום עולם\n\nहिन्दी বাংলা தமிழ் ไทย"
    };
    std::vector<MarklineDocument*> documents;
    MarklineOptions options;
    markline_options_init(&options);
    for (const auto& source : sources) {
        MarklineDocument* document = nullptr;
        assert(markline_document_build(engine, &options,
            reinterpret_cast<const uint8_t*>(source.data()), source.size(), &document) == MARKLINE_OK);
        assert(document);
        documents.push_back(document);
    }
    // Churn more native family/style/size entries than the bounded font cache
    // retains. Parallel creation and eviction must leave old publications valid.
    std::vector<std::future<void>> workers;
    for (int worker = 0; worker < 3; ++worker) workers.push_back(std::async(std::launch::async, [&, worker] {
        for (int i = 0; i < 18; ++i) {
            auto varied = options;
            varied.font_size = 8 + worker * 18 + i;
            const std::string source = "Body **Bold** *Italic*";
            MarklineDocument* temporary = nullptr;
            assert(markline_document_build(engine, &varied,
                reinterpret_cast<const uint8_t*>(source.data()), source.size(), &temporary) == MARKLINE_OK);
            MarklinePaintList* paint = nullptr;
            assert(markline_document_create_paint_list(temporary, -1, 0, 0, 0xff000000, &paint) == MARKLINE_OK);
            markline_document_release(temporary);
            markline_paint_list_release(paint);
        }
    }));
    for (auto& worker : workers) worker.get();
    // Published documents own system faces and tables after the engine dies.
    markline_engine_release(engine);
    for (size_t documentIndex = 0; documentIndex < documents.size(); ++documentIndex) {
        auto* document = documents[documentIndex];
        MarklinePaintList* list = nullptr;
        assert(markline_document_create_paint_list(document, -1, 0, 0, 0xff000000, &list) == MARKLINE_OK);
        assert(list);
        markline_document_release(document);
        const MarklinePaintItem* items = nullptr; size_t count = 0, resources = 0;
        assert(markline_paint_list_items(list, &items, &count, &resources) == MARKLINE_OK && count > 0);
        if (documentIndex == 1) {
            // A successful list with invisible emoji is not a passing regression.
            size_t pngs = 0;
            for (size_t i = 0; i < count; ++i) if (items[i].kind == MARKLINE_PAINT_PNG) {
                MarklinePaintResourceView resource{};
                assert(markline_paint_list_resource(list, items[i].resource_index, &resource) == MARKLINE_OK);
                assert(resource.png_size > 0 && items[i].width > 0 && items[i].height > 0);
                ++pngs;
            }
            assert(pngs >= 8);
        }
        markline_paint_list_release(list);
    }
#else
    assert(status == MARKLINE_INVALID_FONT && !engine);
#endif
}
