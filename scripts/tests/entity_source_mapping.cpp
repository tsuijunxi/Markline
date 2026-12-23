//
//  entity_source_mapping.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownParser.h"
#include "ThSyntaxNode.h"
#include "RenderPlan.h"
#include <cmath>
#include "HtmlTagParser.h"
#include "StreamMarkdownDocument.h"
#include "StreamPresentation.h"
#include "RenderDocumentBuilder.h"
#include "InlineContent.h"
#include "TextSyntaxNode.h"
#include "ParagraphLayoutTransaction.h"
#include "UnicodeUtil.h"
#include <set>
#include "BreakOpportunity.h"
#include <cstdint>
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
void testBlockSpacing();
void testCustomContentMeasurement();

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

void testDefaultMathParsing() {
    const auto mathNodes = [](const std::shared_ptr<md::SyntaxNode>& root) {
        std::vector<std::pair<std::string, std::string>> result;
        std::function<void(const std::shared_ptr<md::SyntaxNode>&)> visit;
        visit = [&](const std::shared_ptr<md::SyntaxNode>& node) {
            if (!node) return;
            if (node->getName() == "latex-math" || node->getName() == "latex-math-display") {
                result.emplace_back(node->getName(), node->getRawContent());
            }
            for (const auto& child : node->mChildren) visit(child);
        };
        visit(root);
        return result;
    };
    const std::string source = R"($\alpha + a_1$ and $$\begin{align*}a&=1\\b&=2\end{align*}$$)";
    const std::vector<std::pair<std::string, std::string>> expected = {
        {"latex-math", R"(\alpha + a_1)"},
        {"latex-math-display", R"(\begin{align*}a&=1\\b&=2\end{align*})"}
    };
    md::MarkdownParser parser;
    parser.parse(R"(\[literal\] and \(literal\))");
    check(mathNodes(parser.rootNode()).empty() && parser.getRawContent() == "[literal] and (literal)",
          "default parser consumed Markdown punctuation escapes as math");
    for (const auto preset : {md::MarkdownExtensionPreset::GitHub, md::MarkdownExtensionPreset::GitHubSafe}) {
        md::MarkdownExtensionOptions options;
        options.preset = preset;
        parser.setExtensionOptions(options);
        parser.parse("$x$ and $$y$$");
        check(mathNodes(parser.rootNode()).empty() && parser.getRawContent() == "$x$ and $$y$$",
              "preset unexpectedly enabled math parsing");
        options.overrides.push_back({md::MarkdownExtensionId::LatexMathSpans, true});
        parser.setExtensionOptions(options);
        parser.parse(source);
        check(mathNodes(parser.rootNode()) == expected, "explicit math enable lost formula contents");
    }
    md::MarkdownExtensionOptions commonmark;
    commonmark.preset = md::MarkdownExtensionPreset::CommonMark;
    parser.setExtensionOptions(commonmark);
    parser.parse("$x$ and $$y$$");
    check(mathNodes(parser.rootNode()).empty() && parser.getRawContent() == "$x$ and $$y$$",
          "CommonMark unexpectedly enabled math parsing");
    parser.setExtensionOptions(md::MarkdownExtensionOptions());
    parser.parse("`$x$` and `$$y$$`\n\n```math\n$z$\n```");
    check(mathNodes(parser.rootNode()).empty(), "math parsing escaped code boundaries");
    parser.parse(R"(\$x\$)");
    check(mathNodes(parser.rootNode()).empty() && parser.getRawContent() == "$x$", "escaped dollars became math");
    std::cout << "default math parsing regressions passed\n";
}

// Compare structure as well as visible text: a fallback must not swallow a
// list, change emphasis, or lose a reference definition outside the formula.
std::string syntaxSignature(const std::shared_ptr<md::SyntaxNode>& node) {
    if (!node) return "null";
    std::string result = "(" + node->getName() + ":" + node->getRawContent();
    const auto range = node->getSourceRange();
    result += ":" + std::to_string(range.start) + ":" + std::to_string(range.end);
    for (const auto& attribute : node->mAttributes) result += attribute.first + "=" + attribute.second + ";";
    for (const auto& child : node->mChildren) result += syntaxSignature(child);
    return result + ")";
}

void testPendingReferenceDestination() {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 360;
    const std::string prefix = "![image][ref]\n\nVisible body\n\n";
    const std::string definition = "[ref]: images/fixture.png";
    for (size_t length = 6; length <= definition.size(); ++length) {
        const std::string source = prefix + definition.substr(0, length);
        md::RenderDocumentBuilder builder(param);
        builder.parse(source);
        const auto boundary = md::StreamPresentation::analyze(source, builder.parsedRootNode());
        check(boundary.pending() && boundary.sourceEnd == prefix.size(), "unfinished reference definition was published");
        check(builder.preparePresentation(boundary.sourceEnd), "reference prefix prepare failed");
        md::MarkdownParser expected(param); expected.parse(prefix);
        check(builder.parsedRootNode()->getRawContent() == expected.getRawContent(), "partial reference URL affected earlier image");
    }
    for (const auto& source : {prefix + definition + "\n", std::string("```\n[ref]: partial"), std::string("    [ref]: partial")}) {
        md::MarkdownParser parser(param); parser.parse(source);
        check(!md::StreamPresentation::analyze(source, parser.rootNode()).pending(), "complete definition or literal code was held");
    }
    std::cout << "pending reference destinations: partial URLs wait for newline/finish\n";
}

void testMathDelimiters() {
    md::MarkdownParser parser;
    md::MarkdownExtensionOptions mathOptions;
    mathOptions.overrides.push_back({md::MarkdownExtensionId::LatexMathSpans, true});
    parser.setExtensionOptions(mathOptions);
    const auto findMath = [](const std::shared_ptr<md::SyntaxNode>& root) {
        std::vector<std::shared_ptr<md::SyntaxNode>> nodes;
        std::function<void(const std::shared_ptr<md::SyntaxNode>&)> walk;
        walk = [&](const std::shared_ptr<md::SyntaxNode>& node) {
            if (node->getName() == "latex-math" || node->getName() == "latex-math-display") nodes.push_back(node);
            for (const auto& child : node->mChildren) walk(child);
        };
        walk(root);
        return nodes;
    };
    const std::vector<std::pair<std::string, std::string>> delimiters = {
        {"$", "$"}, {"$$", "$$"}, {R"(\()", R"(\))"}, {R"(\[)", R"(\])"}
    };
    const std::vector<std::string> bodies = {
        "x+y", R"(a_1* b&=\frac{1}{2}\\z)", u8"中文 + α", "a < b > c", "[label](url)",
        "x ` y", "a &amp; b", R"(a\\)b)", ""
    };
    size_t cases = 0;
    for (const auto& delimiter : delimiters) {
        for (const auto& body : bodies) {
            if (body.empty() && delimiter.first[0] == '$') continue; // $$$$ is deliberately not a delimiter pair.
            const std::string source = "before " + delimiter.first + body + delimiter.second + " **after**";
            parser.parse(source);
            const auto nodes = findMath(parser.rootNode());
            check(nodes.size() == 1 && nodes.front()->getRawContent() == body, "math body changed: " + source);
            check(parser.rootNode()->getRawContent() == "before " + body + " after", "Markdown after math changed: " + source);
            check(syntaxSignature(parser.rootNode()->clone()) == syntaxSignature(parser.rootNode()), "math clone changed");
            ++cases;
        }
    }
    const std::string formula = R"(
\begin{align*}
1400+1500 - 45a&=2000\\
2900 - 45a&=2000\\
- 45a&=2000 - 2900\\
- 45a&=- 900\\
a&=20
\end{align*}
)";
    for (const auto& delimiter : {delimiters[1], delimiters[3]}) {
        for (const std::string prefix : {"", "> ", "> > ", "  "}) {
            std::string source = prefix + delimiter.first;
            for (const char ch : formula) { source += ch; if (ch == '\n') source += prefix; }
            source += delimiter.second + "\n\n**after**";
            parser.parse(source);
            auto nodes = findMath(parser.rootNode());
            check(nodes.size() == 1, "display block split: " + source);
            // Two leading spaces at top level are formula indentation, not a quote prefix.
            if (prefix != "  ") check(nodes.front()->getRawContent() == formula, "display math rewrote input: " + source);
            check(nodes.front()->getNodeType() == md::SyntaxNodeType::SyntaxNodeTypeBlock, "display math is not a block");
            const auto range = nodes.front()->getSourceRange();
            check(source.substr(range.start, 2) == delimiter.first && source.substr(range.end-2, 2) == delimiter.second,
                  "display source range lost delimiters");
            ++cases;
        }
    }
    parser.parse("- item\n\n  $$\n  a_1\n  - 2\n  $$\n\n- after");
    check(findMath(parser.rootNode()).size() == 1 && findMath(parser.rootNode())[0]->getRawContent() == "\na_1\n- 2\n",
          "math inside list lost container scope");
    parser.parse("$$\r\n\t a_1  \r\n- b\r\n$$");
    check(findMath(parser.rootNode()).size() == 1 && findMath(parser.rootNode())[0]->getRawContent() == "\r\n\t a_1  \r\n- b\r\n",
          "display math changed CRLF/tabs/trailing whitespace");
    for (const auto& prefix : {"", "> previous\n\n", "- previous\n\n"}) {
        for (const auto& delimiter : {delimiters[1], delimiters[3]}) {
            const std::string body = "a_1\n- 2\nx";
            const std::string source = std::string(prefix) + delimiter.first + body + delimiter.second;
            parser.parse(source);
            const auto nodes = findMath(parser.rootNode());
            check(nodes.size() == 1 && nodes.front()->getRawContent() == body, "math after container changed: " + source);
            ++cases;
        }
    }
    parser.parse("before \\(\na+1\n\\) after");
    check(findMath(parser.rootNode()).size() == 1 && findMath(parser.rootNode())[0]->getRawContent() == "\na+1\n",
          "inline math lost line endings adjacent to delimiters");
    md::MarkdownExtensionOptions disabled;
    disabled.overrides.push_back({md::MarkdownExtensionId::LatexMathSpans, false});
    md::MarkdownParser ordinary;
    ordinary.setExtensionOptions(disabled);
    const std::vector<std::string> markdown = {
        "# heading\n\n**bold** and _italic_\n\n- one\n- two", "[link][ref]\n\n[ref]: /docs",
        "| one | two |\n|---|---|\n| 1 | 2 |", R"(\(unclosed **bold** [link](/docs))",
        "\\[\n- list\n\n# Heading", "$$\n- list\n\n# Heading", R"(\\(literal\\) and \\[literal\\])",
        "> $$\n> x\n\n$$", "- $$\n  x\n- $$", "$$$\nx\n$$$", R"(\[x\))",
        "![image](/image.png)", "    \\[code\\]", "---\n\n> quote"
    };
    for (const auto& text : markdown) {
        for (const auto& wrap : std::vector<std::pair<std::string,std::string>>{
                 {"", ""}, {"`", "`"}, {"```\n", "\n```"}, {"~~~\n", "\n~~~"}}) {
            const std::string source = wrap.first + text + wrap.second;
            parser.parse(source);
            ordinary.parse(source);
            check(syntaxSignature(parser.rootNode()) == syntaxSignature(ordinary.rootNode()), "math damaged ordinary Markdown: " + source);
            ++cases;
        }
    }
    md::MarkdownExtensionOptions html;
    html.preset = md::MarkdownExtensionPreset::GitHub;
    html.overrides.push_back({md::MarkdownExtensionId::LatexMathSpans, true});
    parser.setExtensionOptions(html);
    html.overrides.front().enabled = false;
    ordinary.setExtensionOptions(html);
    const std::string rawHtml = "<div>\n\\(literal\\)\n$$\n- inside HTML\n$$\n</div>";
    parser.parse(rawHtml);
    ordinary.parse(rawHtml);
    check(syntaxSignature(parser.rootNode()) == syntaxSignature(ordinary.rootNode()), "math escaped raw HTML block boundaries");
    parser.setExtensionOptions(mathOptions);
    // Every ASCII byte boundary, including half a delimiter and list-like
    // formula rows, must agree with a fresh full parse at that revision.
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 360;
    param->enableMath = true;
    md::RenderDocumentBuilder builder(param);
    for (const auto& delimiter : {delimiters[1], delimiters[2], delimiters[3]}) {
        const std::string body = delimiter.first == R"(\()" ? "a_1 + 2" : formula;
        const std::string source = "# Heading\n\nstable\n\n" + delimiter.first + body + delimiter.second + "\n\n- after";
        md::StreamMarkdownDocument stream;
        for (size_t length = 1; length <= source.size(); ++length) {
            const std::string content = source.substr(0, length);
            auto prepared = stream.prepare(content, builder);
            parser.parse(content);
            check(prepared.ready() && syntaxSignature(prepared.root) == syntaxSignature(parser.rootNode()),
                  "stream/full math mismatch at byte " + std::to_string(length) + ": " + content);
            const bool committed = stream.commit(prepared);
            // A partial empty heading/marker can have no reusable source range.
            if (length == source.size()) check(committed, "completed math stream baseline commit failed");
            ++cases;
        }
    }
    std::cout << "math delimiter/block/fallback/stream regressions passed: " << cases << " inputs\n";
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
#if defined(DEBUG) && DEBUG
    check(decorated->styleToken() == "text.italic.bold", "nested styles changed");
#endif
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
    const std::string imageTag = "<IMG alt='a > b'\nsrc='https://example.com/mountain.jpg' width='240' height='160'>";
    md::HtmlTagParser tag(imageTag);
    check(tag.tagName() == "img" && tag.attributes().at("alt") == "a > b" &&
          tag.attributes().at("src") == "https://example.com/mountain.jpg", "quoted > truncated HTML attributes");
    md::MarkdownParser multiline;
    multiline.parse("Before " + imageTag + " after.");
    bool foundImage = false;
    const std::function<void(const std::shared_ptr<md::SyntaxNode>&)> inspectImage = [&](const std::shared_ptr<md::SyntaxNode>& node) {
        if (node->getName() == "img") {
            foundImage = true;
            check(node->mAttributes.at("src") == "https://example.com/mountain.jpg", "multiline callback lost image source");
            const auto range = node->getSourceRange();
            check(range.start == 7 && range.end == 7 + static_cast<int>(imageTag.size()), "multiline image source range incomplete");
        }
        for (const auto& child : node->mChildren) inspectImage(child);
    };
    inspectImage(multiline.rootNode());
    check(foundImage, "multiline HTML image missing from AST");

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

static void testNumericGlyphVersionContract() {
    auto glyphs = std::make_shared<md::GlyphRunPaintContract>();
    glyphs->glyphs.resize(1);
    md::FrameRenderPayload payload;
    payload.retainedGlyphRun = glyphs;
    payload.editTextData().fontGeneration = 1;
    check(!payload.hasRetainedGlyphPayload(), "unversioned glyph payload was accepted");
    payload.editTextData().glyphSchemaVersion = md::kGlyphPaintSchemaVersion;
    check(payload.hasRetainedGlyphPayload(), "current glyph version was rejected");
    payload.editTextData().glyphSchemaVersion = md::kGlyphPaintSchemaVersion + 1;
    check(!payload.hasRetainedGlyphPayload(), "unknown glyph version was accepted");
}

static void testTypedTableAlignment() {
    md::MarkdownParser parser;
    parser.parse("| Left | Middle | Right |\n| :--- | :---: | ---: |\n| a | b | c |\n");
    std::vector<md::Align> aligns;
    const auto walk = [&](const std::shared_ptr<md::SyntaxNode>& node, const auto& visit) -> void {
        if (!node) return;
        if (const auto header = std::dynamic_pointer_cast<md::ThSyntaxNode>(node)) {
            aligns.push_back(header->align);
            const auto cloned = std::dynamic_pointer_cast<md::ThSyntaxNode>(header->clone());
            check(cloned && cloned->align == header->align, "table alignment lost in streaming clone");
        }
        for (const auto& child : node->mChildren) visit(child, visit);
    };
    walk(parser.rootNode(), walk);
    check(aligns == std::vector<md::Align>{md::Align::Left, md::Align::Center, md::Align::Right}, "typed table alignment changed");
    md::ThSyntaxNode legacy("th", {{"align", "2"}});
    check(legacy.align == md::Align::Center, "external table attributes no longer supported");
}

void testSingleDecodeClusterBreaks() {
    std::vector<std::string> cases = {"", "a", "ab cd", "\n", "\r\n", "a\r\nb\tc", u8"中文（标点），下一行。", u8"éä", u8"👩🏽‍💻🇨🇳🇯🇵", u8"क्‍ष कक्षा", u8"العربية עברית", u8"a\u2028b\u2029c", std::string("a\0b", 3), std::string("\xf0\x80\xff", 3), std::string("a\xe2\x80", 3)};
    const std::vector<std::string> tokens = {"a", "b", " ", "\t", "\n", "\r", "(", ")", "-", u8"中", u8"。", u8"é", u8"👩🏽‍💻", u8"🇨🇳", u8"क्", u8"ا", u8"ב"};
    uint32_t seed = 0x4d4c2026;
    for (size_t i = 0; i < 128; ++i) {
        std::string text;
        for (size_t j = 0; j < 64; ++j) { seed = seed * 1664525u + 1013904223u; text += tokens[seed % tokens.size()]; }
        cases.push_back(std::move(text));
    }
    for (const auto& text : cases) for (const char* language : {static_cast<const char*>(nullptr), "en", "zh", "ja", "fr"}) {
        // Keep the original public collect+filter composition as an independent reference.
        const auto expected = md::LineBreakResolver::filterClusterUnsafe(text, md::LineBreakResolver::collect(text, language));
        const auto actual = md::LineBreakResolver::collectClusterSafe(text, language);
        check(actual.size() == expected.size(), "single-decode break count changed");
        for (size_t i = 0; i < expected.size(); ++i)
            check(actual[i].offset == expected[i].offset && actual[i].strength == expected[i].strength &&
                actual[i].source == expected[i].source && actual[i].penalty == expected[i].penalty,
                "single-decode break semantics changed");
    }
    std::cout << "single-decode line breaks: " << cases.size() * 5 << " reference comparisons passed\n";
}

void testParagraphPunctuationAcrossStyleRuns() {
    md::ParagraphLayoutTransactionExecutor executor(nullptr);
    md::ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = [](const md::InlineItem& item, const md::FontFallbackRuntimeOptions& input) {
        md::FontFallbackRuntimeResult result;
        result.ready = result.bidiSourceMapReady = result.fontFallbackCommitReady = result.fontIdentityReady = true;
        result.completeTextCoverage = true;
        result.committedShapingTransactionCount = 1;
        md::FontFallbackRuntimeRun run;
        run.textEnd = item.text.size(); run.sourceRange = item.sourceRange;

        run.font.familyName = "punctuation-fixture"; run.font.fontSize = input.shaperOptions.fontSize;
        auto shaping = std::make_shared<md::HarfBuzzAdapterResult>();
        shaping->retainedFont.cacheKey = "punctuation-fixture";
        shaping->shapedRun = md::FallbackTextShaper().shape(item, input.shaperOptions);
        run.shaping = std::move(shaping); result.runs.push_back(std::move(run));
        return result;
    };
    const std::vector<std::string> samples = {
        u8"中间正文支持 **粗体**、*斜体*、列表和 `行内代码`。",
        u8"点击**展开正文**，它会跟随卡片高度变化向下移动。",
        u8"甲乙（**内容**），后文。甲乙【*内容*】！",
        u8"甲乙[路线](https://example.com)，然后出发。",
        "abcdefghijklmnopqrstuvwx.",
        "before **abcdefghijklmnopqrstuvwx**! after",
        u8"普通正文，标点。下一句话！最后结束？"
    };
    const std::set<int32_t> closing = {',', '.', '!', '?', ':', ';', ')', ']', '}', 0x3001, 0x3002, 0xff0c, 0xff01, 0xff1f, 0xff1a, 0xff1b, 0xff09, 0x3011, 0x2019, 0x201d};
    const std::set<int32_t> opening = {'(', '[', '{', 0xff08, 0x3010, 0x2018, 0x201c};
    for (const auto& source : samples) {
        md::MarkdownParser parser; parser.parse(source);
        const auto items = md::buildInlineItems(*parser.rootNode());
        for (int width = 32; width <= 180; width += 4) {
            md::ParagraphLayoutTransactionRequest request;
            request.transactionId = "punctuation/" + std::to_string(width);
            request.items = items; request.fontFamily = "punctuation-fixture";
            request.fontSize = 10; request.lineHeight = 14; request.maxWidth = width;
            request.allowCacheReuse = false; request.cacheResult = false;
            const auto result = executor.execute(request, options);
            check(result.ready(), "punctuation fixture did not publish");
            std::string all;
            for (const auto& line : result.paragraphFrame.lines) {
                std::string text;
                for (const auto& frame : line.children) { const auto slice = frame.item.text(); text.append(slice.data(), slice.size()); }
                all += text;
                const auto points = md::decodeUtf8(text);
                size_t first = 0, end = points.size();
                while (first < end && (points[first].value == ' ' || points[first].value == '\t')) ++first;
                while (end > first && (points[end - 1].value == ' ' || points[end - 1].value == '\t')) --end;
                if (first == end) continue;
                check(!closing.count(points[first].value), "prohibited line start at width " + std::to_string(width) + ": " + text);
                check(!opening.count(points[end - 1].value), "prohibited line end at width " + std::to_string(width) + ": " + text);
            }
            check(all == parser.getRawContent(), "punctuation wrapping lost or changed visible text");
        }
    }
    std::cout << "paragraph-wide punctuation: inline code, emphasis, links and emergency word wrapping passed\n";
}

void testCopyPathOwnership();
void testInlineFrameGeometry();

int main() {
    testInlineFrameGeometry();
    testCopyPathOwnership();
    testParagraphPunctuationAcrossStyleRuns();
    {
        md::MarkdownParser html;
        html.parse("before <sup>2</sup> after");
        check(html.rootNode() != nullptr, "HTML parsing lost its tree");
        size_t infoCount = 0;
        for (const auto& entry : html.diagnostics()) {
            if (entry.kind == md::ParserDiagnosticKind::RawHtml || entry.kind == md::ParserDiagnosticKind::HtmlInline) ++infoCount;
        }
#if defined(DEBUG) && DEBUG
        check(infoCount > 0, "Debug HTML success diagnostics missing");
#else
        check(infoCount == 0, "Release retained HTML success diagnostics");
#endif
    }

    testCustomContentMeasurement();
    testSingleDecodeClusterBreaks();
    testNumericGlyphVersionContract();
    testTypedTableAlignment();
    testBlockSpacing();
    testDefaultMathParsing();
    testMathDelimiters();
    testPendingReferenceDestination();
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
    // Binary identities must retain string boundaries and embedded NUL bytes.
    auto binaryRequest = request;
    binaryRequest.transactionId = std::string("a\0b", 3);
    binaryRequest.fontFamily = "c";
    const auto binaryKey = binaryRequest.cacheIdentity();
    auto splitFields = binaryRequest;
    splitFields.transactionId = "a";
    splitFields.fontFamily = std::string("\0bc", 3);
    check(binaryKey != splitFields.cacheIdentity(), "cache identity lost string field boundaries");
    splitFields = binaryRequest;
    splitFields.transactionId.back() = 'c';
    check(binaryKey != splitFields.cacheIdentity(), "cache identity truncated embedded NUL");
    splitFields = binaryRequest;
    splitFields.maxWidth = -0.0;
    check(binaryKey != splitFields.cacheIdentity(), "cache identity lost signed zero");
    splitFields = binaryRequest;
    splitFields.wrapLines = !splitFields.wrapLines;
    check(binaryKey != splitFields.cacheIdentity(), "cache identity ignored wrapping");
    splitFields = binaryRequest;
    splitFields.items.push_back(md::InlineItem());
    check(binaryKey != splitFields.cacheIdentity(), "cache identity ignored item count");
    auto changedCacheRequest = request;
    changedCacheRequest.maxWidth = std::nextafter(request.maxWidth, 1.0);
    check(identity != changedCacheRequest.cacheIdentity(), "paragraph cache rounded width");
    changedCacheRequest = request;
    changedCacheRequest.lineHeight = std::nextafter(request.lineHeight, 1.0);
    check(identity != changedCacheRequest.cacheIdentity(), "paragraph cache rounded line height");
    changedCacheRequest = request;
    changedCacheRequest.tabWidth = std::nextafter(request.tabWidth, 1.0);
    check(identity != changedCacheRequest.cacheIdentity(), "paragraph cache rounded tab width");
    changedCacheRequest = request;
    changedCacheRequest.providerReceiptDigest = "receipt\\\"|font=other";
    check(identity != changedCacheRequest.cacheIdentity(), "paragraph cache ignored provider receipt");
    changedCacheRequest = request;
    changedCacheRequest.fontGeneration = request.generation + 1;
    check(identity != changedCacheRequest.cacheIdentity(), "paragraph cache ignored font generation");

    request.items[0].textSourceRanges = {{10, 12}, {12, 20}};
    check(identity != request.cacheIdentity(), "paragraph cache ignored internal mapping");
    request.items[0].textSourceRanges.clear();
    check(identity != request.cacheIdentity(), "paragraph cache ignored presence of mapping");

    md::FontFallbackRuntime runtime;
    md::FontFallbackRuntimeOptions runtimeOptions;
    const auto originalMapped = mapped;
    auto first = runtime.shapeParagraph(mapped, runtimeOptions);
    check(!first.runs.empty(), "runtime produced no runs");
    size_t clusterCount = 0;
    for (const auto& run : first.runs) {
        for (size_t ci = 0; ci < run.shapingResult().shapedRun.clusters.size(); ++ci) {
            const auto& cluster = run.shapingResult().shapedRun.clusters[ci];
            const auto expected = mapped.sourceRangeForTextRange(run.textStart + cluster.textStart, run.textStart + cluster.textEnd);
            rangeIs(run.clusterSourceRange(ci), expected.start, expected.end, "runtime cluster");
            ++clusterCount;
        }
    }
    check(clusterCount == 2, "runtime cluster coverage");
    mapped.textSourceRanges = {{10, 12}, {12, 20}};
    const auto second = runtime.shapeParagraph(mapped, runtimeOptions);
#if defined(DEBUG) && DEBUG
    check(runtime.stats().shapingHits > 0, "shaping cache was not exercised");
#else
    check(runtime.stats().shapingHits == 0, "Release collected shaping cache diagnostics");
#endif
    for (const auto& run : second.runs) {
        for (size_t ci = 0; ci < run.shapingResult().shapedRun.clusters.size(); ++ci) {
            const auto& cluster = run.shapingResult().shapedRun.clusters[ci];
            const auto expected = mapped.sourceRangeForTextRange(run.textStart + cluster.textStart, run.textStart + cluster.textEnd);
            rangeIs(run.clusterSourceRange(ci), expected.start, expected.end, "cached runtime cluster");
            for (size_t glyph = cluster.glyphStart; glyph < cluster.glyphEnd; ++glyph) {
                rangeIs(run.glyphSourceRange(glyph), expected.start, expected.end, "cached glyph");
            }
        }
    }
    check(first.runs.size() == second.runs.size(), "source mapping changed run count");
    for (size_t ri = 0; ri < first.runs.size(); ++ri) {
        const auto& original = first.runs[ri];
        const auto& rebound = second.runs[ri];
        check(original.shaping == rebound.shaping, "cache hit copied the immutable shaping result");
        check(original.sourceRanges != rebound.sourceRanges, "request-specific entity maps were shared");
        const auto& raw = original.shapingResult().shapedRun;
        check(!raw.glyphs.empty() && !raw.clusters.empty(), "cache payload is empty");
        auto editable = rebound.shapingResult().shapedRun;
        for (size_t i = 0; i < editable.glyphs.size(); ++i) editable.glyphs[i].sourceRange = rebound.glyphSourceRange(i);
        for (size_t i = 0; i < editable.clusters.size(); ++i) editable.clusters[i].sourceRange = rebound.clusterSourceRange(i);
        check(editable.glyphs.data() != raw.glyphs.data(), "mutable materialization aliases cached glyphs");
        rangeIs(editable.glyphs.front().sourceRange, rebound.glyphSourceRange(0).start,
            rebound.glyphSourceRange(0).end, "materialized source binding");
        const auto oldRange = original.clusterSourceRange(0);
        const auto rawGlyph = raw.glyphs.front().glyphId;
        editable.glyphs.front().glyphId = 999999;
        check(raw.glyphs.front().glyphId == rawGlyph, "editing copied run mutated cache");
        const auto& cluster = raw.clusters.front();
        const auto expected = originalMapped.sourceRangeForTextRange(original.textStart + cluster.textStart,
            original.textStart + cluster.textEnd);
        rangeIs(oldRange, expected.start, expected.end, "old entity map survived rebinding");
    }
    const auto relocated = runtime.shapeParagraph(md::InlineItem::textRun("ab", {100, 102}), runtimeOptions);
    check(!relocated.runs.empty(), "relocation produced no run");
    const auto& moved = relocated.runs.front();
    check(moved.shaping == first.runs.front().shaping, "source relocation copied cached result");
    check(!moved.sourceRanges, "plain source unnecessarily allocated an entity map");
    rangeIs(moved.clusterSourceRange(0), 100, 101, "relocated source view");
    rangeIs(moved.shapingResult().shapedRun.glyphs.front().sourceRange, 0, 1, "raw glyph remains relative");
    const auto retainedOwner = first.runs.front().shaping;
    runtime.clearCaches();
    check(first.runs.front().shaping == retainedOwner, "cache eviction invalidated retained shaping");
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
