//
//  PortableColorGlyphTest.cpp
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableFontCollection.h"
#include "PortablePlatform.h"
#include "PortablePaintList.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <tuple>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace md;

int main(int argc, char** argv) {
    assert(argc == 3);
    std::ifstream input(argv[1], std::ios::binary);
    assert(input);
    HarfBuzzFontBlob body;
    body.familyName = "Body";
    body.data.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    const int fd = open(argv[2], O_RDONLY);
    assert(fd >= 0);
    struct stat info;
    assert(fstat(fd, &info) == 0 && info.st_size > 0);
    const size_t length = static_cast<size_t>(info.st_size);
    void* address = mmap(nullptr, length, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    assert(address != MAP_FAILED);
    std::shared_ptr<const void> owner(address, [length](const void* data) { munmap(const_cast<void*>(data), length); });
    HarfBuzzFontBlob emoji;
    emoji.familyName = "ColorAssetForTest";
    emoji.backing = std::make_shared<const FontData>(std::move(owner), static_cast<const uint8_t*>(address), length);
    auto fonts = PortableFontCollection::create({std::move(body), std::move(emoji)});
    assert(fonts);
    TextShaperOptions shaping; shaping.fontName="Body";shaping.fontSize=24;
    assert(fonts->fallbackOptions(shaping).emojiFont.familyName=="ColorAssetForTest");
    assert(fonts->fallbackOptions(shaping).fallbackFont.familyName=="Body");
    auto param = std::make_shared<MLBuildParam>();
    param->fontName = "Body"; param->fontSize = 24; param->maxWidth = 320;
    PortablePlatformScope scope(fonts);
    RenderDocumentBuilder builder(param);
    builder.setParagraphLayoutRuntime(fonts->createLayoutRuntime(24));
    builder.callback = [](const std::string& reason) { std::cerr << reason << "\n"; };
    const std::string source = u8"A 😀😀 👨‍👩‍👧‍👦 🇨🇳 👩🏽‍💻 1️⃣ ♥️ B";
    auto document = builder.build(source);
    assert(document);
    // A ZWJ family must remain one shaped glyph under an arbitrary asset name.
    const std::string familyText=u8"👨‍👩‍👧‍👦";
    const int familyStart=static_cast<int>(source.find(familyText));
    const int familyEnd=familyStart+static_cast<int>(familyText.size());
    std::set<std::tuple<uint32_t,double,double,int,int>> familyGlyphs;
    for (const auto& fragment:document->getRenderTree()->renderSnapshot()->fragments()) {
        if (!fragment.retainedGlyphRun) continue;
        for (const auto& glyph:fragment.retainedGlyphRun->glyphs) {
            if (glyph.sourceRange.start<familyEnd && glyph.sourceRange.end>familyStart)
                familyGlyphs.emplace(glyph.glyphId,glyph.x,glyph.y,glyph.sourceRange.start,glyph.sourceRange.end);
        }
    }
    assert(familyGlyphs.size()==1);
    std::string failure;
    auto painted = PortablePaintList::create(document->getMainRenderPlan(), fonts, 0xff123456, &failure);
    if (!painted) std::cerr << failure << "\n";
    assert(painted);
    size_t bitmapItems = 0, pngResources = 0;
    for (const auto& item : painted->items) if (item.kind == MARKLINE_PAINT_PNG) {
        ++bitmapItems;
        assert(item.width > 0 && item.height > 0);
        assert(item.resource_index < painted->resources.size());
    }
    for (const auto& resource : painted->resources) if (!resource.png.empty()) {
        ++pngResources;
        const auto& png = resource.png;
        assert(png.size() > 24 && png[0] == 137 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G');
    }
    assert(bitmapItems >= 4 && pngResources >= 3 && bitmapItems > pngResources);
    document.reset(); fonts.reset();
    assert(!painted->resources.empty());
    std::cout << "Color glyphs: real PNG resources, ZWJ family, flag, glyph deduplication and mapped-font ownership OK\n";
}
