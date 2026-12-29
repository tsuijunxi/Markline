// Standalone HarmonyOS device test. Pass a supported system TTF path.
#include "HarmonySystemFont.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

namespace {
struct TestGlyph { uint32_t glyphId; };

void verifyEmoji(const md::FontData& data, const md::harmony_fonts::EmojiFamily& spec, bool flags) {
    using namespace md::harmony_fonts;
    auto* mgr = OH_Drawing_FontMgrCreate();
    assert(mgr);
    OH_Drawing_FontStyleStruct style{FONT_WEIGHT_400, FONT_WIDTH_NORMAL, FONT_STYLE_NORMAL};
    TypefacePtr candidate(OH_Drawing_FontMgrMatchFamilyStyle(mgr, spec.family, style), OH_Drawing_TypefaceDestroy);
    TypefacePtr other(OH_Drawing_FontMgrMatchFamilyStyle(mgr,
        flags ? "HMOS Color Emoji" : "HMOS Color Emoji Flags", style), OH_Drawing_TypefaceDestroy);
    OH_Drawing_FontMgrDestroy(mgr);

    FontIdentity missing;
    assert(!missing.matches(data, nullptr, U"", &spec));
    if (other) {
        FontIdentity wrong;
        assert(!wrong.matches(data, other.get(), U"", &spec));
    }
    if (!candidate) return; // The file path remains usable on older devices.
    auto mismatch = spec;
    mismatch.path = "/system/fonts/HarmonyOS_Sans.ttf";
    FontIdentity wrongPath;
    assert(!wrongPath.matches(data, candidate.get(), U"", &mismatch));
    mismatch = spec;
    mismatch.sequence = "AB";
    FontIdentity badSequence;
    assert(!badSequence.matches(data, candidate.get(), U"", &mismatch));

    FontIdentity same;
    if (!same.matches(data, candidate.get(), U"", &spec)) {
        std::printf("FILE FALLBACK %s\n", spec.path);
        return;
    }
    assert(!same.accept(0) && !same.accept(65535) && !same.accept(65536));
    auto extra = spec;
    extra.sequence = flags ? u8"🇯🇵" : u8"👍🏽";
    FontIdentity combined;
    assert(combined.matches(data, candidate.get(), U"", &extra));
    std::printf("BITMAP MATCH %s\n", spec.path);
}

void verifyIdentity(const md::FontData& data, const char* family, const char* wrongFamily,
                    const char32_t* probes) {
    using namespace md::harmony_fonts;
    auto* mgr = OH_Drawing_FontMgrCreate();
    assert(mgr);
    OH_Drawing_FontStyleStruct style{FONT_WEIGHT_400, FONT_WIDTH_NORMAL, FONT_STYLE_NORMAL};
    TypefacePtr wrong(OH_Drawing_FontMgrMatchFamilyStyle(mgr, wrongFamily, style), OH_Drawing_TypefaceDestroy);
    TypefacePtr right(OH_Drawing_FontMgrMatchFamilyStyle(mgr, family, style), OH_Drawing_TypefaceDestroy);
    OH_Drawing_FontMgrDestroy(mgr);
    FontIdentity missing;
    assert(!missing.matches(data, nullptr, probes));
    if (wrong) {
        FontIdentity different;
        assert(!different.matches(data, wrong.get(), probes));
    }
    if (right) {
        FontIdentity same;
        assert(same.matches(data, right.get(), probes));
        assert(!same.accept(0) && !same.accept(65536));
    }
}
}

int main(int argc, char** argv) {
    assert(argc > 1);
    auto& fonts = md::harmony_fonts::SystemFonts::instance();
    assert(!fonts.load("") && !fonts.load("unknown.ttf"));
    assert(!fonts.load("../HarmonyOS_Sans.ttf"));
    assert(!fonts.load("/system/fonts/HarmonyOS_Sans.ttf"));
    for (int i = 1; i < argc; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
        assert(!bytes.empty());
        auto match = [&] { return fonts.match(bytes.data(), bytes.size()); };

        // An unrelated font of the same length must take the byte-copy path,
        // including when a matching system font is already in use.
        bytes.back() ^= 1;
        assert(!match());
        bytes.back() ^= 1;
        const std::string path(argv[i]);
        auto first = fonts.load(path.substr(path.find_last_of('/') + 1));
        assert(first == match());
        assert(first && first->size() == bytes.size() && first->data() != bytes.data());
        auto* face = fonts.typeface(first);
        assert(face);
        const bool latin = path == "/system/fonts/HarmonyOS_Sans.ttf";
        const bool sc = path == "/system/fonts/HarmonyOS_Sans_SC.ttf";
        if (const auto* spec = md::harmony_fonts::EmojiFamily::forFile(path.c_str()))
            verifyEmoji(*first, *spec, path == "/system/fonts/HMOSColorEmojiFlags.ttf");
        std::vector<TestGlyph> glyphs;
        if (sc || latin) {
            const char* family = sc ? "HarmonyOS Sans SC" : "HarmonyOS-Sans";
            const char* other = sc ? "HarmonyOS-Sans" : "HarmonyOS Sans SC";
            verifyIdentity(*first, family, other, sc ? U"中国风。" : U"AaW0");
            // Force a wrong candidate on the other font's bytes. Fallback
            // must still return a usable file face and be stable on reuse.
            md::harmony_fonts::DrawingFaces mismatch(sc ? "/system/fonts/HarmonyOS_Sans.ttf" :
                "/system/fonts/HarmonyOS_Sans_SC.ttf", *first);
            auto* fallback = mismatch.select(glyphs);
            assert(fallback && fallback == mismatch.select(glyphs));
        }
        auto* selected = face->select(glyphs);
        assert(selected && selected == face->select(glyphs));
        glyphs.push_back({65536});
        auto* fallback = face->select(glyphs);
        assert(fallback && fallback == face->select(glyphs));
        glyphs.clear();
        assert(face->select(glyphs) == fallback);
        auto retained = match();
        assert(first == retained && face == fonts.typeface(retained));
        std::weak_ptr<const md::FontData> lifetime(first);
        first.reset();
        bytes.back() ^= 1;
        assert(!match() && retained->data()[bytes.size() - 1] != bytes.back());
        assert(fonts.typeface(retained) == face);
        retained.reset();
        assert(lifetime.expired());
        bytes.back() ^= 1;
        auto reopened = match();
        assert(reopened && fonts.typeface(reopened));
        auto custom = md::FontData::fromVector(std::make_shared<const std::vector<uint8_t>>(bytes));
        assert(!fonts.typeface(custom));
        std::printf("PASS %s %zu\n", argv[i], bytes.size());
    }
}
