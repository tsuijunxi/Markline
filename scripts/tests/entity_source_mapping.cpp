//
//  entity_source_mapping.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownParser.h"
#include "InlineContent.h"
#include "TextSyntaxNode.h"
#include "ParagraphLayoutTransaction.h"
#include "ScriptLanguageResolver.h"
#include "TextSpecNode.h"
#include "BoldSpecNode.h"
#include "ItalicSpecNode.h"
#include "HeadingSpecNode.h"
#include "ParagraphSpecNode.h"
#include "SpecNodeGroup.h"
#include "UnderlineSpecNode.h"
#include "LeafRenderNode.h"
#include "ParagraphRenderNode.h"
#include "TextDecorationRenderNode.h"
#include "FenceCodeSyntaxNode.h"
#include "GraphicsFactory.h"
#include "Color.h"
#include "Font.h"

#include <cstdlib>
#include <iostream>

void testEntitySelection();
void testParserConcurrency();
void testLinkedImages();
void testStreamTaskSourceMapping();

namespace {
void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void rangeIs(md::SourceRange range, int start, int end, const std::string& label) {
    check(range.start == start && range.end == end,
          label + ": expected [" + std::to_string(start) + "," + std::to_string(end) +
          "), got [" + std::to_string(range.start) + "," + std::to_string(range.end) + ")");
}

void testColorFactory() {
    struct Components final : md::Color {
        Components(int red, int green, int blue, int alpha) : red(red), green(green), blue(blue), alpha(alpha) {}
        int red, green, blue, alpha;
    };
    struct Factory final : md::GraphicsFactory {
        std::shared_ptr<md::Color> createColor(int r, int g, int b) override { return createColor(r, g, b, 255); }
        std::shared_ptr<md::Color> createColor(int r, int g, int b, int a) override { return std::make_shared<Components>(r, g, b, a); }
    } factory;
    md::GraphicsFactory& colors = factory;
    for (const int alpha : {0, 128, 255}) {
        const uint32_t argb = static_cast<uint32_t>(alpha) << 24 | 0x00123456u;
        const auto color = std::static_pointer_cast<Components>(colors.createColor(static_cast<int>(argb), true));
        check(color->red == 0x12 && color->green == 0x34 && color->blue == 0x56 && color->alpha == alpha, "packed color lost a component");
    }
    const auto color = std::static_pointer_cast<Components>(colors.createColor(0.5, 0.25, 1.0, 0.5));
    check(color->red == 127 && color->green == 63 && color->blue == 255 && color->alpha == 127, "normalized color conversion changed");
    check(std::static_pointer_cast<Components>(colors.createColor(0x123456))->alpha == 255, "RGB color must be opaque");
    std::cout << "color factory component regressions passed\n";
}

void testDirectTextAndCodeConstruction() {
    const std::string content = std::string("A\0", 2) + u8"中文 e\u0301 😀 שלום";
    md::TextSpecNode text(content, md::Font::BOLD);
    text.sourceRange = {5, 5 + static_cast<int>(content.size())};
    const auto rendered = text.buildRenderNode();
    check(rendered->text() == content && rendered->clone()->text() == content, "UTF-8 text or embedded NUL changed");
    rangeIs(rendered->sourceRange(), 5, 5 + static_cast<int>(content.size()), "UTF-8 spec source");

    struct CodeText final : md::TextSyntaxNode {
        explicit CodeText(const std::string& source) : TextSyntaxNode(source, {}) {}
        std::shared_ptr<md::SpecNode> buildSpecNode() override {
            check(false, "code block built an unused text Spec subtree");
            return {};
        }
    };
    const std::string code = u8"\t中文();\nreturn 1;\n";
    auto fence = std::make_shared<md::FenceCodeSyntaxNode>("code", std::map<std::string, std::string>{{"language", "cpp"}});
    auto child = std::make_shared<CodeText>(code);
    child->setSourceRange({7, 7 + static_cast<int>(code.size())});
    fence->addChild(child);
    fence->finalizeSubtreeIdentity("code");
    const auto block = fence->buildSpecNode()->buildRenderNode();
    check(block->kind() == md::RenderNodeKind::CodeBlock && block->children().size() == 2, "code block structure changed");
    check(block->children()[0]->text() == u8"\t中文();" && block->children()[1]->text() == "return 1;", "verbatim code lines changed");
    rangeIs(block->children()[0]->sourceRange(), 7, 7 + static_cast<int>(std::string(u8"\t中文();").size()), "code line source");
    std::cout << "direct UTF-8 and code construction regressions passed\n";
}

void testRenderNodeConstruction() {
    const md::RenderNodeMetadata metadata{{10, 20}, "outer", md::InteractionSpec(md::HitRegionRoleLink, "https://example.com", {11, 19}, "link")};
    const auto checkMetadata = [&](const md::RenderNode& node) {
        rangeIs(node.sourceRange(), 10, 20, "constructor source");
        check(node.stableNodeId() == "outer", "constructor identity");
        check(node.role() == md::HitRegionRoleLink && node.url() == "https://example.com", "constructor interaction");
        rangeIs(node.interaction().sourceRange(), 11, 19, "interaction range stays independent");
    };
    md::LeafRenderNode leaf({}, md::RenderNodeKind::Text, metadata);
    checkMetadata(leaf);
    checkMetadata(*leaf.clone());

    const auto items = std::vector<md::InlineItem>{md::InlineItem::textRun("abc", {11, 14})};
    md::ParagraphRenderNode paragraph(items, true, metadata);
    checkMetadata(paragraph);
    check(paragraph.hasParagraphSpacing() && paragraph.inlineItems().size() == 1 && paragraph.inlineItems()[0].text == "abc", "paragraph constructor input");
    checkMetadata(*paragraph.clone());

    auto text = std::make_shared<md::TextSpecNode>("abc");
    text->sourceRange = {12, 15};
    text->stableNodeId = "text";
    text->interaction = md::InteractionSpec(md::HitRegionRoleImage, "image.png", {12, 15}, "image");
    auto italic = std::make_shared<md::ItalicSpecNode>(text);
    italic->stableNodeId = "italic";
    auto bold = std::make_shared<md::BoldSpecNode>(italic);
    bold->sourceRange = metadata.sourceRange;
    bold->stableNodeId = metadata.stableNodeId;
    bold->interaction = metadata.interaction;
    const auto decorated = bold->buildRenderNode();
    checkMetadata(*decorated);
    check(decorated->styleToken() == "text.italic.bold", "nested styles changed");
    const auto original = text->buildRenderNode();
    rangeIs(original->sourceRange(), 12, 15, "spec was not mutated");
    check(original->stableNodeId() == "text" && original->role() == md::HitRegionRoleImage, "wrapper mutated child metadata");

    md::HeadingSpecNode heading(bold, 2);
    checkMetadata(*heading.buildRenderNode());
    checkMetadata(*heading.buildRenderNode(metadata));
    md::HeadingSpecNode invalidHeading(text, 0);
    invalidHeading.sourceRange = {0, 100};
    rangeIs(invalidHeading.buildRenderNode()->sourceRange(), 12, 15, "invalid heading stays transparent");

    md::SpecNodeGroup group(text);
    const auto container = group.buildRenderNode(metadata);
    checkMetadata(*container);
    rangeIs(container->children().front()->sourceRange(), 12, 15, "parent metadata leaked into child");
    check(container->children().front()->stableNodeId() == "text", "parent identity leaked into child");

    md::UnderlineSpecNode underline(text);
    const auto underlined = underline.buildRenderNode(metadata);
    checkMetadata(*underlined);
    rangeIs(underlined->children().front()->sourceRange(), 12, 15, "decoration child source");
    const auto fallback = underline.buildRenderNode();
    rangeIs(fallback->sourceRange(), 12, 15, "decoration source fallback");
    check(fallback->stableNodeId().empty() && fallback->role() == md::HitRegionRoleNone, "decoration inherited unintended child metadata");

    md::ParagraphSpecNode paragraphSpec(text, true, items);
    const auto builtParagraph = paragraphSpec.buildRenderNode(metadata);
    checkMetadata(*builtParagraph);
    rangeIs(builtParagraph->children().front()->sourceRange(), 12, 15, "paragraph child source");
    std::cout << "render node constructor metadata regressions passed\n";
}

void testNestedInlineHtml() {
    struct Run { std::string text; bool bold; bool italic; };
    struct Case { std::string source; std::vector<Run> expected; };
    const std::vector<Case> cases = {
        {"<b>123<i>456</i></b>", {{"123", true, false}, {"456", true, true}}},
        {"<i>123<b>456</b></i>", {{"123", false, true}, {"456", true, true}}},
        {"<b>1<b>2</b>3</b>4", {{"1", true, false}, {"2", true, false}, {"3", true, false}, {"4", false, false}}},
        {"<b>123<i>456</i>789</b>0", {{"123", true, false}, {"456", true, true}, {"789", true, false}, {"0", false, false}}},
        {"<B>123<I>456</I></B>", {{"123", true, false}, {"456", true, true}}},
        {"<b>123*456*</b>", {{"123", true, false}, {"456", true, true}}},
        {"<b>1<br>2<i>3</i></b>4", {{"1", true, false}, {"2", true, false}, {"3", true, true}, {"4", false, false}}},
        {u8"<b>中<i>e\u0301😀</i></b>尾", {{u8"中", true, false}, {u8"e\u0301😀", true, true}, {u8"尾", false, false}}},
        {"<b><i>123</b>456</i>789", {{"123", true, true}, {"456", false, false}, {"789", false, false}}}
    };
    for (const auto& test : cases) {
        md::MarkdownParser parser;
        parser.parse(test.source);
        check(parser.rootNode() != nullptr && !parser.budgetExceeded(), "nested HTML parse failed: " + test.source);
        std::vector<md::InlineItem> text;
        for (const auto& item : md::buildInlineItems(*parser.rootNode())) if (item.type == md::InlineItemType::TextRun) text.push_back(item);
        check(text.size() == test.expected.size(), "nested HTML text segmentation changed: " + test.source);
        for (size_t index = 0; index < text.size(); ++index) {
            const auto& expected = test.expected[index];
            check(text[index].text == expected.text && text[index].style.bold == expected.bold && text[index].style.italic == expected.italic,
                "nested HTML text/style mismatch: " + test.source + " item " + std::to_string(index));
            const auto range = text[index].sourceRange;
            check(range.isValid() && test.source.substr(range.start, range.end - range.start) == expected.text, "nested HTML source mapping changed");
        }
    }
    md::MarkdownParser parser;
    parser.parse(cases.front().source);
    const auto bold = parser.rootNode()->mChildren.at(0)->mChildren.at(0);
    check(bold->getNodeCode() == md::NodeCode::Bold && bold->mChildren.size() == 2, "outer bold tree structure changed");
    const auto italic = bold->mChildren.at(1);
    check(italic->getNodeCode() == md::NodeCode::Italic && italic->mChildren.at(0)->getRawContent() == "456", "inner italic tree structure changed");
    const auto items = md::buildInlineItems(*parser.rootNode());
    rangeIs(items[0].sourceRange, 3, 6, "HTML outer text range");
    rangeIs(items[1].sourceRange, 9, 12, "HTML nested text range");
    std::cout << "nested inline HTML: 9 tree/style/source mapping cases passed\n";
}

void testListRawContent() {
    struct Case { const char* name; std::string source; std::string expected; };
    const std::vector<Case> cases = {
        {"unordered", "- First\n- Second\n", "FirstSecond"},
        {"nested unordered",
            "- Outer **bold** &amp; [guide](https://example.com)\n"
            "  - Inner *emphasis* &lt;tag&gt;\n"
            "    - Deep `token`\n"
            "- Last\n",
            "Outer bold & guideInner emphasis <tag>Deep tokenLast"},
        {"ordered", "7. Ordered **one** &amp;\n8. Ordered `two`\n", "Ordered one &Ordered two"},
        {"ordered containing unordered",
            "1. Outer\n   - Nested &amp; **body**\n2. Last\n", "OuterNested & bodyLast"},
        {"unordered containing ordered",
            "- Outer\n\n  3. Nested &lt;body&gt;\n  4. Next\n- Last\n", "OuterNested <body>NextLast"},
        {"tasks", "- [x] Done &amp; checked\n- [ ] Pending\n", "Done & checkedPending"},
        {"loose paragraphs and code",
            "- Intro &amp; **bold**\n\n"
            "  Second paragraph with [guide](https://example.com).\n\n"
            "  ```text\n  - literal &amp;\n  ```\n\n"
            "- Tail\n",
            "Intro & boldSecond paragraph with guide.- literal &amp;Tail"},
        {"empty item", "-\n", ""}
    };
    // Block whitespace may vary; visible text, punctuation and code must survive unchanged.
    const auto normalize = [](const std::string& text) {
        std::string result;
        for (unsigned char character : text) {
            if (character != ' ' && character != '\t' && character != '\r' && character != '\n') result += character;
        }
        return result;
    };
    for (const auto& test : cases) {
        md::MarkdownParser parser;
        parser.parse(test.source);
        check(parser.rootNode() != nullptr && !parser.budgetExceeded(), std::string("list parse failed: ") + test.name);
        const auto expected = normalize(test.expected);
        const auto actual = normalize(parser.getRawContent());
        check(actual == expected, std::string("list raw content (") + test.name + "): expected " + expected + ", got " + actual);
        check(normalize(parser.rootNode()->clone()->getRawContent()) == expected,
            std::string("cloned list raw content changed: ") + test.name);
    }
    std::cout << "list raw content: 8 recursive body/entity/code cases passed\n";
}

void checkTextNodes(const std::shared_ptr<md::SyntaxNode>& node) {
    if (const auto text = std::dynamic_pointer_cast<md::TextSyntaxNode>(node)) {
        const auto direct = md::buildInlineItems(*text);
        const auto collected = md::buildInlineItems(*text->clone());
        check(direct.size() == collected.size(), "text entry points disagree");
        for (size_t i = 0; i < direct.size(); ++i) {
            rangeIs(direct[i].sourceRange, collected[i].sourceRange.start,
                    collected[i].sourceRange.end, "direct text mapping");
        }
    }
    for (const auto& child : node->mChildren) checkTextNodes(child);
}

void entityCase(const std::string& entity, const std::string& decoded,
                md::InlineItemType type = md::InlineItemType::TextRun) {
    // The multibyte prefix ensures all ranges use UTF-8 bytes, not characters.
    const std::string prefix = "\xE4\xB8\xAD";
    const std::string input = prefix + entity + "z";
    md::MarkdownParser parser;
    parser.parse(input);
    const auto root = parser.rootNode();
    check(root != nullptr, "parse failed");
    auto items = md::buildInlineItems(*root);
    check(items.size() == 3, "unexpected item count for " + entity);
    check(items[0].text == prefix && items[2].text == "z", "adjacent text changed");
    check(items[1].type == type, "wrong entity item type for " + entity);
    if (type != md::InlineItemType::HardBreak) {
        check(items[1].text == decoded, "wrong decoded text for " + entity);
    }
    const int entityStart = static_cast<int>(prefix.size());
    const int entityEnd = entityStart + static_cast<int>(entity.size());
    rangeIs(items[0].sourceRange, 0, entityStart, "prefix");
    rangeIs(items[1].sourceRange, entityStart, entityEnd, entity);
    if (!items[1].text.empty()) {
        for (size_t byte = 0; byte < items[1].text.size(); ++byte) {
            rangeIs(items[1].sourceRangeForTextRange(byte, byte + 1), entityStart, entityEnd, "entity byte");
        }
        const auto shaped = md::FallbackTextShaper().shape(items[1], md::TextShaperOptions());
        for (const auto& cluster : shaped.clusters) rangeIs(cluster.sourceRange, entityStart, entityEnd, "entity cluster");
        if (entity == "&fjlig;") check(shaped.clusters.size() == 2, "fjlig must exercise two clusters sharing one source range");
        std::string splitText;
        for (const auto& split : shaped.splitInlineItem(items[1])) {
            rangeIs(split.sourceRange, entityStart, entityEnd, "split entity");
            check(split.textSourceRanges.size() == split.text.size(), "split dropped source map");
            splitText += split.text;
        }
        check(splitText == decoded, "split lost decoded entity text for " + entity);
    }
    rangeIs(items[2].sourceRange, entityEnd, entityEnd + 1, "suffix");
    checkTextNodes(root);
    const auto owned = md::buildDirectInlineItems(*root->mChildren.front());
    check(owned.size() == items.size(), "direct owner item count");
    rangeIs(owned[1].sourceRange, entityStart, entityEnd, "direct owner mapping");
    const auto clone = root->clone();
    rangeIs(md::buildInlineItems(*clone)[1].sourceRange, entityStart, entityEnd, "cloned entity");
    root->shiftSourceRanges(37);
    items = md::buildInlineItems(*root);
    rangeIs(items[1].sourceRange, entityStart + 37, entityEnd + 37, "shifted entity");
    checkTextNodes(root);
}
}

int main() {
    testStreamTaskSourceMapping();
    testLinkedImages();
    testListRawContent();
    testNestedInlineHtml();
    testColorFactory();
    testDirectTextAndCodeConstruction();
    testRenderNodeConstruction();
    testEntitySelection();
    for (const std::string source : {std::string("---\n\n## following\n"),
             std::string("---\n\n***\n\n___\n"), std::string("before\n\n---\n\nafter\n")}) {
        md::MarkdownParser parser;
        parser.parse(source);
        size_t previousEnd = 0;
        size_t ruleCount = 0;
        for (const auto& node : parser.rootNode()->mChildren) {
            if (node->getName() != "hr") continue;
            const auto range = node->getSourceRange();
            check(range.isValid(), "HR has no source range");
            check(static_cast<size_t>(range.start) >= previousEnd, "HR reused an earlier rule's source range");
            const auto marker = source.substr(range.start, range.end - range.start);
            check(marker == "---" || marker == "***" || marker == "___", "HR range misses marker");
            previousEnd = static_cast<size_t>(range.end);
            ++ruleCount;
        }
        check(ruleCount == (source.find("***") == std::string::npos ? 1 : 3), "HR count");
    }
    entityCase("&amp;", "&");
    entityCase("&fjlig;", "fj");
    entityCase("&#38;", "&");
    entityCase("&#x26;", "&");
    entityCase("&#x1F600;", "\xF0\x9F\x98\x80");
    entityCase("&NotEqualTilde;", "\xE2\x89\x82\xCC\xB8");
    entityCase("&acE;", "\xE2\x88\xBE\xCC\xB3");
    entityCase("&Tab;", "\t", md::InlineItemType::Glue);
    entityCase("&#9;", "\t", md::InlineItemType::Glue);
    entityCase("&NewLine;", "\n", md::InlineItemType::HardBreak);
    entityCase("&#10;", "\n", md::InlineItemType::HardBreak);

    md::InlineItem mapped = md::InlineItem::textRun("ab", {10, 20});
    mapped.textSourceRanges = {{10, 15}, {15, 20}};
    rangeIs(mapped.sourceRangeForTextRange(0, 1), 10, 15, "first mapped byte");
    rangeIs(mapped.sourceRangeForTextRange(1, 2), 15, 20, "second mapped byte");
    rangeIs(mapped.sourceRangeForTextRange(0, 2), 10, 20, "merged map");
    const auto sliced = mapped.sliceText(1, 2);
    check(sliced.text == "b" && sliced.textSourceRanges.size() == 1, "slice lost mapping");
    rangeIs(sliced.sourceRange, 15, 20, "sliced map");
    rangeIs(sliced.sliceText(0, 1).sourceRange, 15, 20, "repeated slice");
    md::ParagraphLayoutTransactionRequest request;
    request.items = {mapped};
    const std::string identity = request.cacheIdentity();
    request.items[0].textSourceRanges = {{10, 12}, {12, 20}};
    check(identity != request.cacheIdentity(), "paragraph cache ignored internal mapping");
    request.items[0].textSourceRanges.clear();
    check(identity != request.cacheIdentity(), "paragraph cache ignored presence of mapping");

    md::FontFallbackRuntime runtime;
    md::FontFallbackRuntimeOptions runtimeOptions;
    auto first = runtime.shapeParagraph(mapped, runtimeOptions);
    check(!first.runs.empty(), "runtime produced no runs");
    size_t clusterCount = 0;
    for (const auto& run : first.runs) {
        for (const auto& cluster : run.shaping.shapedRun.clusters) {
            const auto expected = mapped.sourceRangeForTextRange(run.textStart + cluster.textStart, run.textStart + cluster.textEnd);
            rangeIs(cluster.sourceRange, expected.start, expected.end, "runtime cluster");
            ++clusterCount;
        }
    }
    check(clusterCount == 2, "runtime cluster coverage");
    mapped.textSourceRanges = {{10, 12}, {12, 20}};
    const auto second = runtime.shapeParagraph(mapped, runtimeOptions);
    check(runtime.stats().shapingHits > 0, "shaping cache was not exercised");
    for (const auto& run : second.runs) {
        for (const auto& cluster : run.shaping.shapedRun.clusters) {
            const auto expected = mapped.sourceRangeForTextRange(run.textStart + cluster.textStart, run.textStart + cluster.textEnd);
            rangeIs(cluster.sourceRange, expected.start, expected.end, "cached runtime cluster");
            for (size_t glyph = cluster.glyphStart; glyph < cluster.glyphEnd; ++glyph) {
                rangeIs(run.shaping.shapedRun.glyphs[glyph].sourceRange, expected.start, expected.end, "cached glyph");
            }
        }
    }
    for (const auto& run : md::ScriptLanguageResolver::resolveRuns(mapped)) {
        const auto expected = mapped.sourceRangeForTextRange(run.textStart, run.textEnd);
        rangeIs(run.sourceRange, expected.start, expected.end, "script run");
    }

    md::MarkdownParser parser;
    parser.parse("**&amp;&#x1F600;** [&#38;](https://example.com)");
    const auto styled = md::buildInlineItems(*parser.rootNode());
    check(styled.size() == 4, "styled item count");
    rangeIs(styled[0].sourceRange, 2, 7, "bold entity");
    rangeIs(styled[1].sourceRange, 7, 16, "adjacent entity");
    rangeIs(styled[3].sourceRange, 20, 25, "link entity");
    check(styled[0].style.bold && styled[1].style.bold, "bold semantics lost");
    check(styled[3].role == md::HitRegionRoleLink && styled[3].url == "https://example.com",
          "link semantics lost");
    checkTextNodes(parser.rootNode());

    auto text = std::make_shared<md::TextSyntaxNode>("ab\tcd\nef", std::map<std::string, std::string>{});
    text->setSourceRange({10, 18});
    const auto plain = md::buildInlineItems(*text);
    check(plain.size() == 5, "plain split item count");
    rangeIs(plain[0].sourceRange, 10, 12, "plain text");
    rangeIs(plain[1].sourceRange, 12, 13, "plain tab");
    rangeIs(plain[2].sourceRange, 13, 15, "plain text after tab");
    rangeIs(plain[3].sourceRange, 15, 16, "plain newline");
    rangeIs(plain[4].sourceRange, 16, 18, "plain suffix");
    text->setSourceRange({20, 20});
    for (const auto& item : md::buildInlineItems(*text)) rangeIs(item.sourceRange, 20, 20, "synthetic text");
    testParserConcurrency();
    std::cout << "entity source mapping regressions passed\n";
}
