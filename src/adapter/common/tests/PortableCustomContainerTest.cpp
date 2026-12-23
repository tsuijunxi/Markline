//
//  PortableCustomContainerTest.cpp
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableCustomContainer.h"
#include "PortablePlatform.h"
#include "RenderDocumentBuilder.h"
#include "RenderDocument.h"
#include "MLBuildParam.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cmath>
using namespace md;
// A deferred host attachment: building never creates/accesses an actual UI view.
class DeferredChrome final : public View {
public:
    void* getNativeView() override { return nullptr; }
    void setX(double) override {} void setY(double) override {}
    void setSize(double w, double h, double d) override { width=w; height=h; depth=d; }
    double getWidth() override { return width; } double getHeight() override { return height; }
    double getDepth() override { return depth; }
    void setForegroundColor(const std::shared_ptr<Color>&) override {}
    void setBackgroundColor(const std::shared_ptr<Color>&) override {}
private: double width=0, height=0, depth=0;
};

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream input(argv[1], std::ios::binary); assert(input);
    HarfBuzzFontBlob font; font.familyName = "Body";
    font.data.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    auto fonts = PortableFontCollection::create({font}); assert(fonts);
    PortablePlatformScope scope(fonts);
    auto parameters = std::make_shared<MLBuildParam>(); parameters->fontName = "Body";
    parameters->maxWidth = 240; parameters->fontSize = 16;
    RenderDocumentBuilder builder(parameters);
    builder.callback = [](const std::string& reason) { std::cerr << reason << "\n"; };
    builder.setParagraphLayoutRuntime(fonts->createLayoutRuntime(16));
    MarkdownExtensionOptions extensions; extensions.allowedCustomHtmlTags = {"business-card"};
    builder.setExtensionOptions(extensions);
    bool called = false; FrameRect body;
    const std::string markdown = "## Card heading\n\nInside **body** with [link](https://example.test/card).";
    builder.setCustomNodeFactory([&](const std::string& name, const std::map<std::string,std::string>& attrs) -> std::shared_ptr<SyntaxNode> {
        if (name != "business-card") return nullptr;
        return std::make_shared<PortableCustomContainer>(name, attrs,
            [&](const std::map<std::string,std::string>& attributes, const std::string& raw) {
                assert(attributes.at("id") == "example");
                assert(raw.find("opaque business payload") != std::string::npos);
                called = true;
                PortableContainerContent content;
                content.chrome = std::make_shared<DeferredChrome>();
                content.markdown = {"description", markdown};
                content.layout = [](const CustomContainerLayoutContext& context) {
                    const double width = context.maxWidth - 24;
                    const double height = context.measureMarkdown(width);
                    return CustomContainerGeometry{{12, 100, width, height}, height + 144};
                };
                content.geometry = [&](const FrameRect& value) { body = value; };
                return content;
            });
    });
    const std::string source = "Before.\n\n<business-card id=\"example\">\nopaque business payload\n</business-card>\n\nAfter.";
    auto doc = builder.build(source); assert(doc && called);
    assert(body.x == 12 && body.y == 100 && body.width == 216 && body.height > 0);
    const auto selection = doc->createSelectAllEvent(); assert(selection);
    const auto text = selection->selectedText();
    assert(text.find("Before.") != std::string::npos && text.find("Inside body") != std::string::npos && text.find("After.") != std::string::npos);
    assert(text.find("opaque business payload") == std::string::npos);
    assert(text.find("**") == std::string::npos);
    const auto before = doc->findText("Before."); const auto after = doc->findText("After.");
    assert(before.size() == 1 && after.size() == 1);
    const auto first = before[0].fragments.front().rect, last = after[0].fragments.back().rect;
    const auto cross = doc->resolveSelection(first.x, first.y + first.height / 2,
        last.x + last.width, last.y + last.height / 2, SelectionGranularity::Grapheme);
    assert(cross.selectedText.find("Inside body") != std::string::npos);
    const auto inside = doc->findText("Inside"); assert(inside.size() == 1);
    assert(inside[0].startPosition.sourceRegionIdentifier.find("/description") != std::string::npos);
    assert(inside[0].startPosition.sourceRegionOffset == static_cast<int>(markdown.find("Inside")));
    const auto matches = doc->findText("link"); assert(matches.size() == 1 && !matches[0].fragments.empty());
    const auto rect = matches[0].fragments[0].rect;
    auto activation = doc->createActivateEvent(rect.x + rect.width / 2, rect.y + rect.height / 2);
    assert(activation && activation->target().url() == "https://example.test/card");
    bool region = false;
    for (const auto& fragment : doc->getRenderTree()->renderSnapshot()->fragments()) {
        if (fragment.markdownRegion && fragment.markdownRegion->source == markdown) region = true;
    }
    assert(region);
    // A second publication goes through clone/rebuild with the same concrete node type.
    auto next = builder.build(source + "\n\nMore."); assert(next);
    assert(next->createSelectAllEvent()->selectedText().find("Inside body") != std::string::npos);
    assert(selection->selectedText() == text);
    // Portable measured leaves use the native context, not root-width guesses.
    // Keep old snapshots alive while rebuilding width/style to catch view sharing.
    auto measuredDefinitions = std::make_shared<std::vector<PortableCustomViewDefinition>>();
    std::vector<CustomContentMeasureContext> requests;
    PortableCustomViewDefinition badge;
    badge.tag = "badge"; badge.key = "offer";
    badge.measure = [&requests](const std::map<std::string,std::string>& attributes,
        const CustomContentMeasureContext& context) {
        assert(attributes.at("title") == "Offer");
        assert(context.fontName == "Body");
        requests.push_back(context);
        // Tables can probe intrinsic size without a maximum before assigning
        // column widths. Match the native protocol's unconstrained convention.
        const double width = context.constraints.maxWidth > 0 ? context.constraints.maxWidth : 80;
        return ResourceSize{width / 2, context.fontSize, 3};
    };
    measuredDefinitions->push_back(badge);
    RenderDocumentBuilder measuredBuilder(parameters);
    measuredBuilder.setParagraphLayoutRuntime(fonts->createLayoutRuntime(16));
    configurePortableContainers(measuredBuilder, {}, measuredDefinitions);
    const std::string measuredSource = "<badge id=\"offer\" title=\"Offer\"/>";
    auto attachmentRect = [](const std::shared_ptr<RenderDocument>& document) {
        assert(document);
        for (const auto& fragment : document->getRenderTree()->renderSnapshot()->fragments()) {
            if (std::dynamic_pointer_cast<PortableCustomView>(fragment.platformView)) return fragment.rect;
        }
        assert(false && "missing measured custom view");
        return FrameRect{};
    };
    auto measured = measuredBuilder.build(measuredSource);
    const auto wide = attachmentRect(measured);
    assert(!requests.empty());
    const auto firstRequest = requests.back();
    assert(std::abs(wide.width - firstRequest.constraints.maxWidth / 2) < 0.001);
    assert(std::abs(wide.height - (firstRequest.fontSize + 3)) < 0.001);
    parameters->maxWidth = 120;
    auto narrowDocument = measuredBuilder.build(measuredSource);
    const auto narrow = attachmentRect(narrowDocument);
    assert(narrow.width < wide.width);
    assert(attachmentRect(measured).width == wide.width);
    parameters->fontSize = 20;
    auto restyled = measuredBuilder.build(measuredSource);
    assert(attachmentRect(restyled).height > narrow.height);
    assert(attachmentRect(narrowDocument).height == narrow.height);
    assert(attachmentRect(measured).height == wide.height);
    const auto inlineRequestCount = requests.size();
    const auto tableDocument = measuredBuilder.build(
        "| Badge | Text |\n| --- | --- |\n| " + measuredSource + " | hello |\n");
    const auto tableAttachment = attachmentRect(tableDocument);
    assert(tableAttachment.width > 0 && tableAttachment.height > 0);
    assert(requests.size() > inlineRequestCount);
    bool hasCellConstraint = false;
    for (size_t i = inlineRequestCount; i < requests.size(); ++i) {
        const auto maximum = requests[i].constraints.maxWidth;
        if (maximum > 0 && maximum < parameters->maxWidth) hasCellConstraint = true;
    }
    assert(hasCellConstraint && "custom leaf must receive the table cell constraint");
    assert(attachmentRect(measured).width == wide.width);
    std::cout << "Portable measured leaves: actual inline/table constraints/style, width rebuild and immutable old geometry OK\n";
    std::cout << "Portable custom container: business-owned source, measured child region, cross-card selection, queries and activation OK\n";
}
