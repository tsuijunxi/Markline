//
//  android_font_catalog_cache_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontFamilyCatalog.h"

#include <cassert>
#include <iostream>
#include <thread>

using namespace md;

static AndroidFontCatalogFace face(const std::string& id, int weight = 400) {
    AndroidFontCatalogFace value;
    value.logicalFamily = "Fixture";
    value.assetPath = id + ".ttf";
    value.stableFontId = id;
    value.scripts = {"Latn", "Hani"};
    value.locales = {"en", "zh"};
    value.weight = weight;
    value.defaultSans = true;
    return value;
}

int main() {
    AndroidFontFamilyCatalog catalog;
    AndroidFontCatalogRequest request;
    request.preferredFamilies = {"sans-serif"};
    request.script = "Latn";
    request.locale = "en";
    const auto empty = catalog.resolveShared(request);
    assert(!empty->ready());
    assert(catalog.registerFace(face("regular")));
    assert(catalog.registerFace(face("bold", 700)));
    const auto initial = catalog.resolveShared(request);
    assert(initial != empty && initial->ready());
    assert(initial->candidates.front().face.stableFontId == "regular");
    assert(catalog.resolveShared(request) == initial);

    // Every ranking input participates in the key; alternating requests still hit.
    for (int field = 0; field < 6; ++field) {
        auto other = request;
        switch (field) {
            case 0: other.preferredFamilies = {"Fixture", "sans"}; break;
            case 1: other.script = "Hani"; break;
            case 2: other.locale = "zh"; break;
            case 3: other.weight = 700; break;
            case 4: other.italic = true; break;
            case 5: other.emoji = true; break;
        }
        const auto changed = catalog.resolveShared(other);
        assert(changed != initial);
        assert(catalog.resolveShared(other) == changed);
        assert(catalog.resolveShared(request) == initial);
        if (field == 3) assert(changed->candidates.front().face.stableFontId == "bold");
    }

    // Requests are echoed exactly, including unnormalized user spelling.
    auto alias = request;
    alias.preferredFamilies = {" SaNs-SeRiF "};
    const auto normalized = catalog.resolveShared(alias);
    assert(normalized->request.preferredFamilies == alias.preferredFamilies);
    assert(normalized->candidates.front().face.stableFontId == "regular");

    // Caller-owned compatibility results cannot mutate the retained candidates.
    auto copy = catalog.resolve(request);
    copy.candidates.clear();
    assert(catalog.resolveShared(request)->ready());
    for (int weight = 1; weight <= 40; ++weight) {
        auto varied = request;
        varied.weight = weight;
        catalog.resolveShared(varied);
    }
    assert(catalog.resolveShared(request) != initial); // bounded FIFO evicted it
    assert(initial->candidates.size() == 2); // retained readers stay valid

    // Invalidation cannot leave an older candidate list in the catalog.
    assert(catalog.registerFace(face("aaa-regular")));
    const auto updated = catalog.resolveShared(request);
    assert(updated->candidates.size() == 3);
    assert(updated->candidates.front().face.stableFontId == "aaa-regular");
    catalog.clear();
    assert(!catalog.resolveShared(request)->ready());
    assert(updated->candidates.size() == 3);

    // Exercise readers overlapping registration and clear, then check the final state.
    assert(catalog.registerFace(face("regular")));
    std::thread reader([&] {
        for (int i = 0; i < 1000; ++i) {
            const auto result = catalog.resolveShared(request);
            for (const auto& candidate : result->candidates) assert(!candidate.face.stableFontId.empty());
        }
    });
    for (int i = 0; i < 100; ++i) {
        catalog.clear();
        assert(catalog.registerFace(face("regular")));
    }
    reader.join();
    const auto final = catalog.resolveShared(request);
    assert(final->candidates.size() == 1);
    assert(catalog.resolveShared(request) == final);
    std::cout << "Android font candidate cache regression passed\n";
}
