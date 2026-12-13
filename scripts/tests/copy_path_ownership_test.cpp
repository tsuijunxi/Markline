// Owned results must survive caller mutation, cancellation and publication replacement.
#include "RenderTree.h"
#include "LeafRenderNode.h"
#include "EventDispatcher.h"
#include "SelectionController.h"
#include "BlockContainerMountSpec.h"
#include "CodeBlockRenderNode.h"
#include "ParagraphLayoutTransaction.h"
#include "FontFallbackRuntime.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <iostream>

namespace {
std::shared_ptr<const md::RenderTree> linkTree(const std::string& text) {
    auto root = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{}, md::RenderNodeKind::Document);
    root->setRect({0, 0, 320, 30});
    root->setSourceRange({0, static_cast<int>(text.size())});
    root->setInteraction(md::HitRegionRoleLink, "https://example.com/" + std::string(128, 'u'), {0, static_cast<int>(text.size())}, "owner");
    md::FrameRenderItem item;
    item.type = md::FrameTypeText; item.text = text; item.accessibilityLabel = text;
    item.rect = {0, 0, 320, 20}; item.sourceRange = {0, static_cast<int>(text.size())};
    root->setLocalRenderItems({item});
    return md::RenderTree::build(std::move(root));
}
}

void testCopyPathOwnership() {
    const std::string text = u8"中文 😀 " + std::string(4096, 'a');
    auto tree = linkTree(text);
    auto snapshot = tree->renderSnapshot();
    const auto full = snapshot->hitTest(1, 1);
    assert(full.hit && full.hasTarget && full.raw.text == text);
    md::EventTarget target; md::EventPath path;
    assert(snapshot->targetAt(1, 1, target, path));
    assert(target.identifier() == full.target.identifier() && target.label() == full.target.label());
    assert(snapshot->sourceRangeAt(1, 1).end == full.raw.sourceRange.end);
    assert(!snapshot->targetAt(9999, 9999, target, path) && !target.valid());
    assert(!snapshot->sourceRangeAt(9999, 9999).isValid());
    md::EventDispatcher dispatcher;
    const auto event = dispatcher.createActivateEvent(*tree, 1, {1, 1}, md::EventOrigin());
    assert(event && event->target().label() == text);

    md::SelectionResolver resolver(*snapshot, text);
    md::SelectionController selection;
    const auto retained = selection.selectAll(resolver, 1);
    assert(retained.active() && retained.snapshot.selectedText == text);
    const auto cancelled = selection.transition(resolver, 1, md::SelectionPhase::Cancel, {}, {});
    assert(!cancelled.active() && cancelled.snapshot.selectedText == text);
    assert(!selection.current(1).active());
    assert(retained.active() && retained.snapshot.selectedText == text);
    tree.reset(); snapshot.reset();
    assert(event->target().label() == text && full.raw.text == text);

    const std::string code = u8"let value = '中文 😀';\n" + std::string(8192, 'x');
    md::LayoutContext environment;
    environment.constraints.maxWidth = 320; environment.fontSize = 14; environment.lineHeight = 18; environment.codeCharWidth = 8;
    environment.markdownStyle = std::make_shared<const md::MarkdownLayoutStyle>();
    md::CodeBlockRenderNode node; node.setCodeText(code); node.layout(environment);
    auto placement = node.blockContainerPlacement();
    assert(placement && placement->codeText() == code);
    auto clone = node.clone();
    const auto retainedPlacement = clone->blockContainerPlacement();
    assert(retainedPlacement && retainedPlacement->codeText().data() == placement->codeText().data());
    node.setCodeText("replacement"); node.layout(environment);
    assert(retainedPlacement->codeText() == code && node.blockContainerPlacement()->codeText() == "replacement");

    md::RenderPlan source; source.usesRenderTree = true;
    md::BlockContainerPlacement host = *retainedPlacement;
    host.identifier = "code-" + std::string(96, 'h'); host.viewport = {10, 30, 320, 100}; host.content = {0, 0, 640, 100};
    source.blockContainerPlacements.push_back(host);
    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawText; command.frameType = md::FrameTypeText;
    command.blockContainerId = host.identifier; command.payload.text = text;
    command.payload.rect = {50, 40, 80, 18}; command.payload.visibleRect = command.payload.rect; command.payload.baseline = 55;
    source.commands.push_back(command);
    const auto split = md::BlockContainerPlanner::split(source);
    assert(split.containers.size() == 1 && split.mainPlan.commands.empty());
    const auto& mounted = split.containers[0];
    assert(mounted.spec.codeText().data() == host.codeText().data());
    assert(mounted.renderPlan.commands[0].blockContainerId.empty());
    assert(mounted.renderPlan.commands[0].payload.rect.x == 40 && mounted.renderPlan.commands[0].payload.baseline == 25);
    source.commands[0].payload.text = "changed"; source.blockContainerPlacements.clear();
    assert(mounted.renderPlan.commands[0].payload.text == text && mounted.spec.codeText() == code);

    std::ifstream font("src/base/thirdparty/harfbuzz/src/wasm/sample/c/test.ttf", std::ios::binary);
    auto bytes = std::make_shared<const std::vector<uint8_t>>(std::istreambuf_iterator<char>(font), std::istreambuf_iterator<char>());
    assert(!bytes->empty());
    auto runtime = std::make_shared<md::FontFallbackRuntime>([bytes](const md::PlatformFontBridgeRequest& request) {
        md::HarfBuzzFontBlob blob; blob.familyName = request.familyName; blob.unitsPerEm = 2048; blob.sharedData = bytes; return blob;
    }, [](const md::PlatformFontCoverageRequest& request) {
        md::PlatformFontCoverageResult result; result.covered = true; result.resolvedFamilyName = request.font.familyName; return result;
    });
    md::ParagraphLayoutTransactionExecutor executor(runtime);
    md::ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeOptions.platform = md::PlatformFontBridgeKind::StaticFixture;
    options.textRuntimeOptions.shaperOptions.fontName = "Fixture";
    options.textRuntimeOptions.fallbackOptions.primaryFont.familyName = "Fixture";
    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "copy-path-request"; request.generation = 1; request.fontGeneration = 1;
    request.fontFamily = "Fixture"; request.fontSize = 14; request.maxWidth = 320; request.lineHeight = 18;
    auto item = md::InlineItem::textRun("independent cached paragraph");
    item.sourceRange = {0, static_cast<int>(item.text.size())}; item.metadata["opaque"] = std::string(256, 'v');
    request.items.push_back(item);
    const std::string namespaceKey("runtime|with\0bytes", 18);
    assert(request.cacheIdentityInNamespace(namespaceKey) == namespaceKey + '|' + request.cacheIdentity());
    assert(request.cacheIdentityInNamespace({}) == request.cacheIdentity());
    const auto original = executor.execute(request, options);
    assert(original.ready() && !original.cacheHit);
    request.generation = 2;
    auto reused = executor.execute(request, options);
    assert(reused.ready() && reused.cacheHit && reused.request.generation == 2);
    assert(reused.request.items[0].metadata == request.items[0].metadata);
    assert(reused.shapingCommitReady == original.shapingCommitReady && reused.bidiCommitReady == original.bidiCommitReady);
    assert(reused.fontFallbackCommitReady == original.fontFallbackCommitReady && reused.textRuntimeResults == original.textRuntimeResults);
    reused.request.items[0].metadata["opaque"] = "mutated";
    reused.paragraphFrame.lines[0].children[0].item.text = "mutated frame";
    const auto independent = executor.execute(request, options);
    assert(independent.ready() && independent.cacheHit);
    assert(independent.request.items[0].metadata == request.items[0].metadata);
    assert(independent.paragraphFrame.lines[0].children[0].item.text != "mutated frame");
    assert(original.request.generation == 1);
    executor.cancel(request.transactionId);
    assert(executor.execute(request, options).cancelledBeforePublish);
    std::cout << "copy paths: owned events/selection, cache isolation, immutable code sharing and host coordinates passed\n";
}
