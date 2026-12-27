//
//  PortableFontCollectionTest.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableFontCollection.h"
#include "Font.h"
#include "PortablePlatform.h"
#include "RenderDocumentBuilder.h"
#include "RenderDocument.h"
#include "PortablePaintList.h"
#include "HarfBuzz.h"

#include <cassert>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <hb.h>

using namespace md;

int main(int argc, char** argv) {
    assert(argc == 3);
    std::ifstream input(argv[1], std::ios::binary);
    assert(input);
    auto bytes = std::make_shared<const std::vector<uint8_t>>(
        std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    HarfBuzzFontBlob font;
    font.familyName = "PortableTest";
    font.sharedData = bytes;
    assert(!PortableFontCollection::create({}));
    auto invalid = font;
    invalid.sharedData = std::make_shared<const std::vector<uint8_t>>(16, 0);
    assert(!PortableFontCollection::create({invalid}));
    assert(!PortableFontCollection::create({font, font}));
    std::ifstream fallbackInput(argv[2], std::ios::binary);
    assert(fallbackInput);
    HarfBuzzFontBlob symbols;
    symbols.familyName = "Symbols";
    symbols.data.assign(std::istreambuf_iterator<char>(fallbackInput), std::istreambuf_iterator<char>());
    auto collection = PortableFontCollection::create({font, symbols});
    assert(collection);
    assert(collection->primaryFamily() == font.familyName);
    auto next = PortableFontCollection::create({font, symbols});
    assert(next && next->generation() != collection->generation());
    PlatformFontBridgeRequest request;
    request.familyName = font.familyName;
    auto resolved = collection->resolveFont(request);
    assert(resolved.isValid() && resolved.bytes() == bytes->data());
    assert(resolved.data.empty());
    assert(resolved.fingerprint != next->resolveFont(request).fingerprint);
    // Native bridge registration transfers its owned vector, including its
    // allocation, into immutable backing rather than copying the font again.
    std::vector<HarfBuzzFontBlob> transferred(1);
    transferred.front().familyName = "Transferred";
    transferred.front().data.assign(bytes->begin(), bytes->end());
    const auto* allocation = transferred.front().data.data();
    auto moved = PortableFontCollection::create(std::move(transferred));
    assert(moved);
    auto movedRequest = request;
    movedRequest.familyName = "Transferred";
    assert(moved->resolveFont(movedRequest).bytes() == allocation);
    moved.reset();
    PlatformFontCoverageRequest coverage;
    coverage.font = request;
    coverage.codePoint = 'A';
    auto covered = collection->resolveCoverage(coverage);
    assert(covered.covered && covered.resolvedFamilyName == font.familyName);
    coverage.font.familyName = "Unregistered";
    assert(collection->resolveCoverage(coverage).resolvedFamilyName == font.familyName);
    coverage.codePoint = 0x10ffff;
    assert(!collection->resolveCoverage(coverage).covered);

    auto bold = font;
    bold.fontStyle = Font::BOLD;
    auto styles = PortableFontCollection::create({font, bold});
    assert(styles);
    auto boldRequest = request;
    boldRequest.fontStyle = Font::BOLD;
    assert(styles->resolveFont(boldRequest).fontStyle == Font::BOLD);
    assert(styles->resolveFont(boldRequest).fingerprint != styles->resolveFont(request).fingerprint);
    styles.reset(); bold = {};

    // Exercise native table-backed faces without a retained contiguous font array.
    hb_blob_t* nativeBytes = hb_blob_create(reinterpret_cast<const char*>(bytes->data()),
        static_cast<unsigned int>(bytes->size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr);
    auto nativeFace = std::shared_ptr<hb_face_t>(hb_face_create(nativeBytes, 0), hb_face_destroy);
    hb_blob_destroy(nativeBytes);
    HarfBuzzFontBlob tableFont;
    tableFont.familyName = "TableTest";
    tableFont.unitsPerEm = static_cast<int>(hb_face_get_upem(nativeFace.get()));
    tableFont.face = adapters::makeHarfBuzzFaceFromTables([nativeFace, bytes](uint32_t tag) -> std::shared_ptr<const FontData> {
        hb_blob_t* table = hb_face_reference_table(nativeFace.get(), tag);
        unsigned int length = 0;
        const char* data = hb_blob_get_data(table, &length);
        if (!length) { hb_blob_destroy(table); return {}; }
        std::shared_ptr<const void> owner(table, [](const void* value) { hb_blob_destroy(const_cast<hb_blob_t*>(static_cast<const hb_blob_t*>(value))); });
        return std::make_shared<const FontData>(std::move(owner), reinterpret_cast<const uint8_t*>(data), length);
    }, tableFont.unitsPerEm, false);
    auto tables = PortableFontCollection::create({tableFont});
    assert(tables);
    auto tableRequest = request;
    tableRequest.familyName = tableFont.familyName;
    auto tableBlob = tables->resolveFont(tableRequest);
    assert(tableBlob.isValid() && tableBlob.byteSize() == 0);
    auto tableCoverage = coverage;
    tableCoverage.font = tableRequest;
    tableCoverage.codePoint = 'A';
    assert(tables->resolveCoverage(tableCoverage).covered);

    // Request a distinct style/size and wrap with the production paragraph executor.
    auto layout = collection->createLayoutRuntime(16);
    assert(layout && !collection->createLayoutRuntime(0));
    ParagraphLayoutTransactionRequest paragraph;
    paragraph.transactionId = "portable-paragraph";
    paragraph.items = {InlineItem::textRun("Portable text wraps across lines.", {0, 32})};
    paragraph.fontFamily = font.familyName;
    paragraph.fontSize = 16;
    paragraph.fontStyle = Font::PLAIN;
    paragraph.maxWidth = 90;
    paragraph.lineHeight = 22;
    paragraph.generation = layout->documentGeneration();
    paragraph.fontGeneration = layout->fontGeneration();
    auto built = layout->execute(paragraph);
    if (built && !built->ready()) {
        for (const auto& issue : built->issues) std::cerr << issue.message << "\n";
        for (const auto& run : built->textRuntimes()) for (const auto& issue : run.issues) std::cerr << issue << "\n";
    }
    assert(built && built->ready() && built->published);
    assert(!built->textRuntimes().empty());
    assert(built->textRuntimes().front().usedRealShaping);
    assert(!built->textRuntimes().front().usedFallbackShaping);

    auto tableLayout = tables->createLayoutRuntime(16);
    auto tableParagraph = paragraph;
    tableParagraph.fontFamily = tableFont.familyName;
    tableParagraph.generation = tableLayout->documentGeneration();
    tableParagraph.fontGeneration = tableLayout->fontGeneration();
    tables.reset(); tableFont = {}; tableBlob = {}; nativeFace.reset();
    auto fromTables = tableLayout->execute(tableParagraph);
    assert(fromTables && fromTables->ready() && fromTables->textRuntimes().front().usedRealShaping);
    tableLayout.reset(); fromTables.reset();

    {
        PortablePlatformScope scope(collection);
        auto param = std::make_shared<MLBuildParam>();
        param->fontName = font.familyName; param->fontSize = 16; param->maxWidth = 240;
        RenderDocumentBuilder builder(param);
        builder.setParagraphLayoutRuntime(collection->createLayoutRuntime(16));
        builder.callback = [](const std::string& reason) { std::cerr << reason << "\n"; };
        for (const auto& source : {"Plain text.", "# Heading\n\nA **bold** paragraph.",
                "- first\n- second\n", "> quoted text\n", "| A | B |\n| --- | --- |\n| one | two |\n",
                "```json\n{\"value\":1}\n```\n"}) {
            auto full = builder.build(source);
            if (!full) std::cerr << "Document fixture failed: " << source << "\n";
            assert(full);
            std::string failure;
            auto painted = PortablePaintList::create(full->getMainRenderPlan(), collection, 0xff123456, &failure);
            if (!painted) std::cerr << "Paint fixture failed: " << failure << "; fixture=" << source << "\n";
            assert(painted);
        }
    }

    // Callbacks/runtime keep all bytes alive after the host releases its registry.
    collection.reset(); next.reset(); bytes.reset(); font = {}; symbols = {}; resolved = {};
    auto verify = [layout, paragraph] {
        for (int index = 0; index < 20; ++index) {
            auto result = layout->execute(paragraph);
            assert(result && result->ready());
        }
    };
    auto first = std::async(std::launch::async, verify);
    auto second = std::async(std::launch::async, verify);
    first.get(); second.get();
    std::cout << "Portable fonts: validation, ownership, identity, real shaping, layout and concurrency OK\n";
}
