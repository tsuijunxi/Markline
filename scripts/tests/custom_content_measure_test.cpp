//
//  custom_content_measure_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CustomContainerSpecNode.h"
#include "MarkdownParser.h"
#include "RenderDocumentBuilder.h"
#include "RenderDocument.h"
#include "RenderTree.h"
#include "SelectionResolver.h"
#include "ParagraphLayoutRuntime.h"
#include "HarfBuzzShaperAdapter.h"
#include "TextShaper.h"
#include "PlaybackPlan.h"
#include "StreamDocumentBuildContext.h"
#include "StreamRenderSession.h"
#include "CustomSpecNode.h"
#include "CustomViewRenderNode.h"
#include "QuoteRenderNode.h"
#include "TableRenderNode.h"
#include "TableCellRenderNode.h"
#include "TableRowRenderNode.h"
#include "TableSectionRenderNode.h"
#include <cassert>
#include <cmath>
#include <iostream>

namespace {
class DeferredView final : public md::View {
public:
    int mutations = 0;
    void* getNativeView() override { assert(false && "measurement created a native view"); return nullptr; }
    void setX(double) override { ++mutations; }
    void setY(double) override { ++mutations; }
    void setSize(double, double, double) override { ++mutations; }
    double getWidth() override { return 24; }
    double getHeight() override { return 16; }
    double getDepth() override { return 4; }
    void setForegroundColor(const std::shared_ptr<md::Color>&) override { ++mutations; }
    void setBackgroundColor(const std::shared_ptr<md::Color>&) override { ++mutations; }
};
}

namespace {
class ContainerSyntaxFixture final : public md::SyntaxNode {
public:
    using SyntaxNode::SyntaxNode;
    std::string source;
    bool isCustomContainer() const override { return true; }
    md::SyntaxNodeType getNodeType() override { return md::SyntaxNodeType::SyntaxNodeTypeBlock; }
    std::shared_ptr<md::SyntaxNode> cloneShallow() const override { return std::make_shared<ContainerSyntaxFixture>(*this); }
    void prepareCustomContent(const std::string& body, const std::function<std::shared_ptr<md::SyntaxNode>(const std::string&)>& parse) override {
        const auto opening = body.find("<markdown>");
        if ((mAttributes.count("title") && mAttributes.at("title") == "external")) source = "External **business** body.";
        else if (opening == std::string::npos) source.clear();
        else {
            const auto start = opening + 10;
            const auto close = body.find("</markdown>", start);
            source = body.substr(start, close == std::string::npos ? std::string::npos : close - start);
        }
        replaceChildren(parse(source)->mChildren);
    }
    std::shared_ptr<md::SpecNode> buildSpecNode() override {
        std::vector<std::shared_ptr<md::SpecNode>> children;
        for (const auto& child : mChildren) children.push_back(child->buildSpecNode());
        auto region = std::make_shared<md::MarkdownRegionSource>();
        region->identifier = stableNodeId() + "/body"; region->source = source; region->ownerRange = mSourceRange;
        return bindSpecNode(std::make_shared<md::CustomContainerSpecNode>(std::move(children), std::make_shared<DeferredView>(), region,
            [](const md::CustomContainerLayoutContext& context) {
                const auto width = context.maxWidth - 32;
                const auto height = context.measureMarkdown(width);
                return md::CustomContainerGeometry{{16, 24, width, height}, height + 56};
            }, md::CustomContainerGeometrySink{}));
    }
};

void testSameDocumentContainers() {
    auto factory = [](const std::string& name, const std::map<std::string, std::string>& attrs) -> std::shared_ptr<md::SyntaxNode> {
        return name == "card" ? std::make_shared<ContainerSyntaxFixture>(name, attrs) : nullptr;
    };
    md::MarkdownExtensionOptions extensions; extensions.allowedCustomHtmlTags = {"card"};
    md::MarkdownParser parser;
    parser.setExtensionOptions(extensions); parser.setCustomNodeFactory(factory);
    const std::string source = "Before.\n\n<card id=\"trip\">\n<native-view>SHOULD NOT COPY</native-view>\n<markdown>\n\n## Inside\n\nBody **bold** &amp; `code`.\n\n</markdown>\n<actions />\n</card>\n\nAfter.";
    parser.parse(source);
    auto root = parser.rootNode();
    assert(root && root->mChildren.size() == 3);
    auto card = root->mChildren[1];
    assert(card->isCustomContainer() && card->mChildren.size() == 2);
    assert(card->getSourceRange().start == static_cast<int>(source.find("<card")));
    assert(card->mChildren[0]->getSourceRange().start == static_cast<int>(std::dynamic_pointer_cast<ContainerSyntaxFixture>(card)->source.find("Inside")));
    assert(root->clone()->mChildren[1]->isCustomContainer());
    parser.parse("<card>\n<markdown>First</markdown>\n</card>\n\n<card>\n<markdown>Second</markdown>\n</card>");
    assert(parser.rootNode()->mChildren.size() == 2);
    assert(parser.rootNode()->mChildren[0]->getRawContent().find("First") != std::string::npos);
    assert(parser.rootNode()->mChildren[1]->getRawContent().find("Second") != std::string::npos);
    parser.parse("```html\n<card>\ntext\n</card>\n```\n\n    <card>\n    literal\n    </card>");
    for (const auto& child : parser.rootNode()->mChildren) assert(!child->isCustomContainer());
    parser.parse("<card>\n<markdown>\n\nGrowing **body**");
    assert(parser.rootNode()->mChildren.size() == 1 && parser.rootNode()->mChildren[0]->isCustomContainer());

    auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 280; param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    builder->setLayoutStyle(md::MarkdownLayoutStyle{});
    builder->setCustomNodeFactory(factory); builder->setExtensionOptions(extensions);
    auto executor = std::make_shared<md::ParagraphLayoutTransactionExecutor>(nullptr);
    md::ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = [](const md::InlineItem& item, const md::FontFallbackRuntimeOptions& options) {
        md::FontFallbackRuntimeResult result;
        result.ready = result.bidiSourceMapReady = result.fontFallbackCommitReady = result.fontIdentityReady = true;
        result.completeTextCoverage = true; result.committedShapingTransactionCount = 1;
        md::FontFallbackRuntimeRun run; run.textEnd = item.text.size(); run.sourceRange = item.sourceRange;
         run.font.familyName = "container-fixture"; run.font.fontSize = options.shaperOptions.fontSize;
        auto shaped = std::make_shared<md::HarfBuzzAdapterResult>();
        shaped->retainedFont.cacheKey = "container-fixture"; shaped->shapedRun = md::FallbackTextShaper().shape(item, options.shaperOptions);
        run.shaping = shaped; result.runs.push_back(std::move(run)); return result;
    };
    builder->setParagraphLayoutRuntime(std::make_shared<md::ParagraphLayoutRuntime>(executor, options, md::ParagraphLayoutRuntime::nextDocumentGeneration(), 1));
    builder->callback = [](const std::string& message) { std::cerr << "container build: " << message << '\n'; };
    auto document = builder->build(source);
    assert(document && document->getRenderTree());
    const auto snapshot = document->getRenderTree()->renderSnapshot();
    const auto selected = md::SelectionResolver(*snapshot, source).selectAll();
    assert(selected.selectedText.find("Before.") < selected.selectedText.find("Inside"));
    assert(selected.selectedText.find("Inside") < selected.selectedText.find("Body bold & code."));
    assert(selected.selectedText.find("Body bold & code.") < selected.selectedText.find("After."));
    assert(selected.selectedText.find("<card") == std::string::npos);
    assert(selected.selectedText.find("SHOULD NOT COPY") == std::string::npos);
    assert(selected.selectedText.find("[图片]") == std::string::npos);
    const auto before = document->findText("Before."); const auto inside = document->findText("Body bold"); const auto after = document->findText("After.");
    assert(before.size() == 1 && inside.size() == 1 && after.size() == 1);
    assert(!inside[0].startPosition.sourceRegionIdentifier.empty());
    assert(inside[0].startPosition.sourceRegionOffset == static_cast<int>(std::dynamic_pointer_cast<ContainerSyntaxFixture>(card)->source.find("Body")));
    const auto first = before[0].fragments.front().rect; const auto last = after[0].fragments.back().rect;
    const auto cross = document->resolveSelection(first.x, first.y + first.height / 2, last.x + last.width, last.y + last.height / 2, md::SelectionGranularity::Grapheme);
    assert(cross.selectedText.find("Body bold & code.") != std::string::npos);
    assert(inside[0].fragments.front().rect.x >= 16);
    for (const auto& item : snapshot->fragments()) if (item.isContainerChrome)
        assert(item.type == md::FrameTypeCustomView && item.textData().text.empty());
    const auto playback = md::PlaybackPlan::build(*snapshot);
    const double playbackTotal = playback.frame(0).total;
    bool partialBody = false;
    for (double progress = 0; progress < playbackTotal; progress += 0.5) {
        const auto frame = playback.frame(progress);
        partialBody = partialBody || (frame.text.find("Body") != std::string::npos && frame.text.find("code") == std::string::npos);
    }
    assert(partialBody && "native chrome must not turn the entire body into one atomic playback step");
    const auto summary = md::SelectionResolver::summarize(*snapshot, source, 2);
    assert(summary.truncated && summary.text.find("After.") == std::string::npos);
    const auto external = builder->build("Before.\n\n<card title=\"external\" />\n\nAfter.");
    assert(external);
    const auto externalAll = md::SelectionResolver(*external->getRenderTree()->renderSnapshot(), "Before.\n\n<card title=\"external\" />\n\nAfter.").selectAll();
    assert(externalAll.selectedText.find("Before.") < externalAll.selectedText.find("External business body."));
    assert(externalAll.selectedText.find("External business body.") < externalAll.selectedText.find("After."));
    const std::string streamed = "Before.\n\n<card>\n<markdown>\n\nInside **bold**.\n\n</markdown>\n</card>\n\nAfter.";
    for (bool reuse : {false, true}) for (size_t chunkSize : {size_t(1), size_t(7), size_t(64)}) {
        md::StreamRenderSession session;
        md::StreamDocumentBuildContext context(builder, builder->paragraphLayoutRuntime(), {}, {}, reuse);
        const auto publish = [&](const md::StreamRenderRequest& request) {
            md::StreamPreparedDocument prepared;
            const auto result = session.render(request, [&](const std::string& input, uint64_t revision) {
                prepared = context.prepare(input, revision, session);
                return prepared.document;
            });
            assert(result.published() && context.commit(prepared));
            return result.document();
        };
        for (size_t offset = 0; offset < streamed.size(); offset += chunkSize)
            publish(session.append(streamed.substr(offset, chunkSize)));
        const auto final = publish(session.finish());
        const auto full = builder->build(streamed);
        assert(full && final->getRawContent() == full->getRawContent());
        const auto finalSelection = md::SelectionResolver(*final->getRenderTree()->renderSnapshot(), streamed).selectAll();
        const auto fullSelection = md::SelectionResolver(*full->getRenderTree()->renderSnapshot(), streamed).selectAll();
        assert(finalSelection.selectedText == fullSelection.selectedText);
    }
    std::cout << "same-document containers: business-owned HTML, explicit/external Markdown, code exclusion, region-local source mapping, cross-container copy, playback and 6 stream configurations passed\n";
}
}

void testCustomContentMeasurement() {
    testSameDocumentContainers();
    auto view = std::make_shared<DeferredView>();
    int calls = 0;
    md::CustomContentMeasureContext received;
    md::CustomSpecNode spec("widget", {}, view, [&](const md::CustomContentMeasureContext& context) {
        ++calls;
        received = context;
        return md::ResourceSize{context.constraints.maxWidth, 4800 / context.constraints.maxWidth, 4};
    });
    auto node = spec.buildRenderNode();
    assert(calls == 0);
    md::LayoutContext context;
    context.constraints.maxWidth = 240;
    context.fontName = "custom-font";
    context.fontSize = 18;
    context.fontStyle = md::Font::BOLD;
    auto first = node->measure(context);
    node->layout(context);
    assert(calls == 1);
    assert(first.height == 24 && first.ascent == 20 && first.descent == 4);
    assert(received.fontName == "custom-font" && received.fontSize == 18 && received.fontStyle == md::Font::BOLD);
    context.constraints.maxWidth = 120;
    node->layout(context);
    assert(calls == 2 && node->rect().width == 120 && node->rect().height == 44);
    auto copy = node->clone();
    context.constraints.maxWidth = 80;
    copy->measure(context);
    assert(calls == 3 && copy->intrinsicSize().height == 64 && node->intrinsicSize().height == 44);
    assert(view->mutations == 0);
    md::CustomViewRenderNode legacy(view);
    auto fixed = legacy.measure(context);
    assert(fixed.maxContentWidth == 24 && fixed.height == 20 && fixed.descent == 4);

    md::QuoteRenderNode quote;
    quote.appendChild(spec.buildRenderNode());
    context.constraints.maxWidth = 240;
    quote.measure(context);
    quote.layout(context);
    assert(received.constraints.maxWidth == 228); // 4pt rule + 8pt content inset
    assert(view->mutations == 0);
    // Table layout chooses the final content width after its intrinsic-width pass.
    md::TableRenderNode table;
    auto section = std::make_unique<md::TableSectionRenderNode>(md::RenderNodeKind::TableSection);
    auto row = std::make_unique<md::TableRowRenderNode>();
    auto cell = std::make_unique<md::TableCellRenderNode>();
    md::CustomContentMeasureContext cellContext;
    auto custom = std::make_unique<md::CustomViewRenderNode>(view, md::RenderNodeMetadata{},
        [&](const md::CustomContentMeasureContext& input) {
            cellContext = input;
            return md::ResourceSize{std::min(80.0, input.constraints.maxWidth), 4800 / input.constraints.maxWidth, 4};
        });
    auto* retained = custom.get();
    cell->appendChild(std::move(custom));
    row->appendChild(std::move(cell));
    section->appendChild(std::move(row));
    table.appendChild(std::move(section));
    table.measure(context);
    table.layout(context);
    assert(cellContext.constraints.maxWidth == 80);
    assert(retained->rect().height == 64 && view->mutations == 0);
    std::cout << "custom content: deferred, cached, constraint-aware measurement and fixed-size compatibility passed\n";
}
