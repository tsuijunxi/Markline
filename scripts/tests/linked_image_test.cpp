//
//  linked_image_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownParser.h"
#include "InlineContent.h"
#include "SpecNode.h"
#include "RenderTree.h"
#include "RenderNode.h"
#include "RenderPlan.h"
#include "AccessibilitySnapshot.h"
#include "ParagraphLayoutRuntime.h"
#include "DefaultAction.h"
#include "SelectionResolver.h"

#include <cstdlib>
#include <algorithm>
#include <iostream>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "linked image: " << message << '\n';
        std::exit(1);
    }
}

std::shared_ptr<const md::RenderTree> build(md::MarkdownParser& parser) {
    auto root = parser.buildSpecNode()->buildRenderNode();
    require(root != nullptr, "missing render root");
    md::LayoutEnvironment environment;
    environment.constraints.maxWidth = 320;
    auto executor = std::make_shared<md::ParagraphLayoutTransactionExecutor>(std::make_shared<md::FontFallbackRuntime>());
    environment.paragraphLayoutRuntime = std::make_shared<md::ParagraphLayoutRuntime>(executor,
        md::ParagraphLayoutTransactionExecutionOptions{}, md::ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
    root->measure(environment);
    root->layout(environment);
    auto tree = md::RenderTree::build(std::move(root));
    require(tree && tree->renderSnapshot(), "missing render snapshot");
    return tree;
}
}

void testLinkedImages() {
    // Preserve the complete action contract when deriving actions without storage.
    const unsigned actionMasks[] = {0, 0, 8, 0, 8, 3, 18, 4, 8, 0, 0, 16, 16, 0, 0, 8};
    for (int role = 0; role < 16; ++role) {
        md::AccessibilityNode node;
        node.role = static_cast<md::AccessibilityRole>(role);
        for (bool interactive : {false, true}) {
            node.interactive = interactive;
            const unsigned mask = role == 14 && interactive ? 1 : actionMasks[role];
            for (int action = 0; action < 5; ++action) {
                require(node.supportsAction(static_cast<md::AccessibilityAction>(action)) == ((mask & (1u << action)) != 0),
                    "accessibility role/action contract changed");
            }
            require(!node.supportsAction(static_cast<md::AccessibilityAction>(99)), "unknown accessibility action accepted");
        }
    }
    const std::string href = "https://example.org/exhibition/record";
    const std::string src = "images/fixture.png";
    struct Case { std::string source; std::string target; size_t images; };
    const std::vector<Case> cases = {
        {"[![Fixture image](" + src + ")](" + href + ")", href, 1},
        {"![Fixture image](" + src + ")", src, 1},
        {"[![Fixture image][picture]][record]\n\n[picture]: " + src + "\n[record]: " + href, href, 1},
        {"<a href=\"" + href + "\"><img src=\"" + src + "\" alt=\"Fixture image\" width=\"160\" height=\"96\"></a>", href, 1},
        {"[![Fixture image](" + src + ")![Second image](images/second.png)](" + href + ")", href, 2},
        {"[![Fixture image](" + src + ")![Second image](" + src + ")](" + href + ")", href, 2},
        {"[![Fixture image](" + src + ")](javascript:blocked)", src, 1}
    };
    for (size_t caseIndex = 0; caseIndex < cases.size(); ++caseIndex) {
        const auto& test = cases[caseIndex];
        const bool linked = test.target == href;
        md::MarkdownParser parser;
        parser.parse(test.source);
        require(parser.rootNode() && !parser.budgetExceeded(), "parse failed");
        const auto items = md::buildInlineItems(*parser.rootNode());
        size_t inlineImages = 0;
        std::vector<std::string> expectedResources;
        for (const auto& item : items) {
            if (item.type != md::InlineItemType::InlineImage) continue;
            ++inlineImages;
            require(item.role == (linked ? md::HitRegionRoleLink : md::HitRegionRoleImage), "wrong inline role, case " + std::to_string(caseIndex));
            const auto resource = item.metadata.find("src");
            require(resource != item.metadata.end() && !resource->second.empty(), "missing resource src");
            if (std::find(expectedResources.begin(), expectedResources.end(), resource->second) == expectedResources.end()) expectedResources.push_back(resource->second);
            require(item.url == (linked ? href : resource->second), "wrong activation URL");
            require(linked ? item.interactionOwnerId != item.stableNodeId : item.interactionOwnerId == item.stableNodeId,
                "interaction owner and attachment identity were mixed");
        }
        require(inlineImages == test.images, "inline image count changed");
        const auto tree = build(parser);
        size_t resources = 0;
        for (const auto& frame : tree->queryIndex()) {
            if (frame.type != md::FrameTypeCustomView || frame.interactionData().imageResourceId.empty()) continue;
            ++resources;
            require(frame.rect.width > 0 && frame.rect.height > 0, "image geometry is empty");
            require(frame.interactionData().imageResourceId == src || frame.interactionData().imageResourceId == "images/second.png", "resource source changed");
            const auto hit = tree->hitTest(frame.rect.x + frame.rect.width / 2, frame.rect.y + frame.rect.height / 2);
            require(hit.hit && hit.hasTarget, "image center has no real hit target");
            require(hit.target.role() == (linked ? md::HitRegionRoleLink : md::HitRegionRoleImage), "wrong hit target role");
            require(hit.target.url() == (linked ? href : frame.interactionData().imageResourceId), "hit target lost href/src");
            require(md::DefaultAction::kindForRole(hit.target.role()) ==
                (linked ? md::DefaultActionKind::NavigateLink : md::DefaultActionKind::OpenImage), "wrong default action");
            md::SelectionResolver selection(*tree->renderSnapshot(), test.source);
            const md::EventPoint center(frame.rect.x + frame.rect.width / 2, frame.rect.y + frame.rect.height / 2);
            for (const auto granularity : {md::SelectionGranularity::Grapheme, md::SelectionGranularity::Word}) {
                const auto selected = selection.resolve(center, center, granularity);
                require(selected.valid() && selected.selectedText == "[图片]", "image is not atomically selectable");
                require(selected.fragments.size() == 1 && selected.fragments.front().rect.width == frame.rect.width &&
                    selected.fragments.front().rect.height == frame.rect.height, "image selection must cover its full bounds");
                require(selected.sourceRange.start == frame.sourceRange.start && selected.sourceRange.end == frame.sourceRange.end,
                    "image selection source mapping changed");
            }
            require(selection.findText("[图片]").empty() && selection.findText("Fixture image").empty(),
                "image copy placeholder or alt leaked into text search");
            const auto command = md::RenderCommandFactory::commandFor(frame);
            require(static_cast<bool>(command.payload.resourceSizing), "missing resource sizing payload");
            // Published plan copies retain one immutable sizing request, independent
            // of later source-frame edits and other plan copies.
            auto copied = command;
            require(copied.payload.resourceSizing == command.payload.resourceSizing, "plan copy duplicated resource sizing");
            auto changedFrame = frame;
            const auto& data = frame.interactionData();
            changedFrame.setInteractionData(data.interactionOwnerId, data.url, data.taskMark,
                                            data.accessibilityLabel, "images/replacement.png");
            const auto changed = md::RenderCommandFactory::commandFor(changedFrame);
            require(changed.payload.resourceSizing->resourceId == "images/replacement.png", "replacement lost resource identity");
            require(copied.payload.resourceSizing->resourceId == frame.interactionData().imageResourceId, "source mutation changed published resource");
            copied.payload.resourceSizing.reset();
            require(command.payload.hasResourcePayload(), "releasing plan copy invalidated retained resource");
            const auto& request = *command.payload.resourceSizing;
            require(request.kind == md::ResourceSizingKind::Image && request.resourceId == frame.interactionData().imageResourceId && request.url == frame.interactionData().imageResourceId,
                "resource sizing used activation href");
        }
        require(resources == test.images, "frame resource image count changed");
        const auto accessibility = md::buildAccessibilitySnapshot(*tree, 1, test.source);
        size_t targets = 0;
        for (const auto& node : accessibility.nodes) {
            if (node.role != (linked ? md::AccessibilityRole::Link : md::AccessibilityRole::Image)) continue;
            ++targets;
            require(node.url == test.target, "accessibility lost activation URL");
            require(node.imageResourceIds == expectedResources,
                "merged accessibility target lost image resources");
            require(node.label.find("Fixture image") != std::string::npos, "accessibility lost image alt");
            require(node.supportsAction(md::AccessibilityAction::Open), "accessibility cannot open target");
            md::EventTarget target;
            md::EventPath path;
            require(tree->renderSnapshot()->targetForIdentifier(node.targetIdentifier, target, path) && target.url() == node.url,
                "accessibility target is not the actual hit target");
        }
        require(targets == 1, "accessibility must expose one actionable target");
    }

    // A valid link must not turn a blocked/empty image source into an attachment.
    for (const std::string source : {"javascript:blocked", ""}) {
        md::MarkdownParser parser;
        parser.parse("[![Fixture image](" + source + ")](" + href + ")");
        const auto items = md::buildInlineItems(*parser.rootNode());
        std::string text;
        for (const auto& item : items) {
            require(!item.isAttachment(), "blocked image became a resource attachment");
            require(item.role == md::HitRegionRoleLink && item.url == href, "blocked image alt lost valid link");
            text += item.text;
        }
        require(text == "Fixture image", "blocked image alt fallback changed");
    }
    md::FrameRenderItem text;
    text.type = md::FrameTypeText;
    text.editTextData().text = "plain text";
    const auto plain = md::RenderCommandFactory::commandFor(text);
    require(!plain.payload.resourceSizing && !plain.payload.hasResourcePayload(), "text retained image sizing data");
    std::cout << "linked image: 7 parser/layout/hitTest/accessibility/resource cases and 2 blocked-source fallbacks passed\n";
}
