//
//  RenderDocumentBuilder.cpp
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderDocumentBuilder.h"
#include "StreamPresentation.h"
#include "StreamDocumentSnapshot.h"
#include "BuildAccessGuard.h"
#include "DiagnosticTimer.h"
#include "DiagnosticTrace.h"
#include "DocumentSpecNode.h"
#include "RenderDocument.h"
#include "BlockContainerMountSpec.h"
#include "RenderNode.h"
#include "InlineTextMeasurer.h"
#include "ParagraphLayoutRuntime.h"
#include "MLLayoutConfig.h"
#include "Font.h"
#include "RenderPlan.h"
#include "ParagraphRenderNode.h"
#include "CodeBlockRenderNode.h"
#include "CodeBlockSpecNode.h"
#include "TableCellRenderNode.h"
#include "TableRenderNode.h"
#include "TableSyntaxNode.h"
#include "ParagraphSyntaxNode.h"
#include "ParagraphFragmentBuilder.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>
#include <tuple>
#include <vector>

namespace md {

namespace {

uint64_t nextParserGeneration() {
    static std::atomic<uint64_t> generation{1};
    return generation.fetch_add(1, std::memory_order_relaxed);
}

bool sameInsets(const LayoutInsets& a, const LayoutInsets& b) {
    return std::tie(a.top, a.left, a.bottom, a.right) == std::tie(b.top, b.left, b.bottom, b.right);
}

bool sameGeometryStyle(const MarkdownLayoutStyle& a, const MarkdownLayoutStyle& b) {
    const auto values = [](const MarkdownLayoutStyle& s) {
        return std::tie(s.typography.headingFontScales, s.typography.headingSpacingBeforeFactor, s.typography.headingSpacingAfterFactor, s.typography.paragraphSpacingFactor,
            s.typography.codeBlockFontScale, s.tableBorderWidth, s.quoteRuleWidth, s.showsCodeBlockLineNumbers,
            s.showsCodeBlockLanguage, s.showsCodeBlockCopyButton, s.wrapsCodeBlockLines, s.listLeftPadding,
            s.underlineWidth, s.underlineBottomPaddingFactor, s.strikeThroughWidth);
    };
    return values(a) == values(b) && sameInsets(a.tableCellInsets, b.tableCellInsets)
        && sameInsets(a.quoteContentInsets, b.quoteContentInsets) && sameInsets(a.codeContentInsets, b.codeContentInsets);
}

RenderReuseFailure layoutReuseFailure(const LayoutEnvironment& a, const LayoutEnvironment& b) {
    if (std::tie(a.constraints.minWidth, a.constraints.maxWidth, a.constraints.minHeight, a.constraints.maxHeight) !=
        std::tie(b.constraints.minWidth, b.constraints.maxWidth, b.constraints.minHeight, b.constraints.maxHeight))
        return RenderReuseFailure::ConstraintsChanged;
    const auto typography = [](const LayoutEnvironment& e) {
        return std::tie(e.fontName, e.fontSize, e.scale, e.rasterScale, e.lineHeight, e.codeCharWidth, e.fontStyle, e.alignment, e.rtl);
    };
    if (typography(a) != typography(b)) return RenderReuseFailure::TypographyChanged;
    if (!a.markdownStyle || !b.markdownStyle || !sameGeometryStyle(*a.markdownStyle, *b.markdownStyle))
        return RenderReuseFailure::LayoutStyleChanged;
    const bool sameRuntime = !a.paragraphLayoutRuntime || !b.paragraphLayoutRuntime
        ? a.paragraphLayoutRuntime == b.paragraphLayoutRuntime
        : a.paragraphLayoutRuntime->sharesLayoutInputsWith(*b.paragraphLayoutRuntime);
    return sameRuntime ? RenderReuseFailure::None : RenderReuseFailure::TextRuntimeChanged;
}

bool samePaintInputs(const LayoutEnvironment& a, const LayoutEnvironment& b) {
    if (a.foreground != b.foreground || a.background != b.background || !a.markdownStyle || !b.markdownStyle) return false;
    const auto values = [](const MarkdownLayoutStyle& s) {
        return std::tie(s.tableBackgroundRGBA, s.tableHeaderBackgroundRGBA, s.tableBorderColor, s.quoteRuleColor, s.quoteForegroundColor, s.codeBackgroundColor,
            s.codeLineNumberRGBA, s.codeTokenColors, s.linkForegroundColor, s.underlineColor, s.strikeThroughColor);
    };
    return values(*a.markdownStyle) == values(*b.markdownStyle);
}

// Shared gate for unchanged presentations and retained build blocks. Paint-only
// changes invalidate nodes/projections but leave paragraph geometry reusable.
RenderReuseFailure environmentReuseFailure(const LayoutEnvironment& current, const RenderNode* previous) {
    if (!previous || !previous->hasResolvedEnvironment()) return RenderReuseFailure::MissingLayout;
    const auto& before = previous->resolvedEnvironment();
    const auto geometry = layoutReuseFailure(current, before);
    if (geometry != RenderReuseFailure::None) return geometry;
    return samePaintInputs(current, before) ? RenderReuseFailure::None : RenderReuseFailure::PaintChanged;
}

// Top-level table only. Only consecutive, verified rows can contribute cached column maxima.
// Custom content and interactive paragraphs stay on the full layout path.
void retainTableCells(RenderNode& table, const RenderNode& previous) {
    if (previous.kind() != RenderNodeKind::Table || !table.sourceRange().isValid() ||
        table.sourceRange().start != previous.sourceRange().start) return;
    const auto& sections = table.editChildren();
    const auto oldSections = previous.children();
    bool prefix = true;
    size_t matchedRows = 0;
    for (size_t i = 0; i < std::min(sections.size(), oldSections.size()); ++i) {
        const auto& rows = sections[i]->editChildren();
        const auto priorRows = oldSections[i]->children();
        for (size_t j = 0; j < std::min(rows.size(), priorRows.size()); ++j) {
            const auto& cells = rows[j]->editChildren();
            const auto priorCells = priorRows[j]->children();
            if (cells.size() != priorCells.size()) prefix = false;
            for (size_t k = 0; k < std::min(cells.size(), priorCells.size()); ++k) {
                auto* cell = dynamic_cast<TableCellRenderNode*>(cells[k].get());
                const auto* prior = dynamic_cast<const TableCellRenderNode*>(priorCells[k]);
                if (!cell || !prior || cell->alignment() != prior->alignment() || cell->semantic() != prior->semantic() ||
                    cell->editChildren().size() != 1 || prior->children().size() != 1) {
                    prefix = false;
                    continue;
                }
                auto* text = dynamic_cast<ParagraphRenderNode*>(cell->editChildren().front().get());
                const auto* old = dynamic_cast<const ParagraphRenderNode*>(prior->children().front());
                if (text && old && text->retainTableMeasurement(*old)) {
                    cell->retainIntrinsicSize(*prior);
                    // Local coordinates only. The table verifies the final column
                    // origins and widths after measuring the incoming rows.
                    cell->setRect(prior->rect());
                    text->setRect(old->rect());
                } else prefix = false;
            }
            if (prefix) ++matchedRows;
        }
        if (rows.size() != priorRows.size()) prefix = false;
    }
    if (matchedRows) {
        auto* current = dynamic_cast<TableRenderNode*>(&table);
        const auto* prior = dynamic_cast<const TableRenderNode*>(&previous);
        if (current && prior) current->retainColumnWidths(*prior, matchedRows);
    }
}

void retainPartialBlocks(RenderNode& root, const RenderNode& previous, size_t stableBlocks) {
    const auto before = previous.children();
    const auto& after = root.editChildren();
    for (size_t i = stableBlocks; i < std::min(before.size(), after.size()); ++i) {
        if (after[i]->kind() == RenderNodeKind::Table && !after[i]->reusesCommittedLayout()) {
            retainTableCells(*after[i], *before[i]);
            continue;
        }
        auto* block = dynamic_cast<CodeBlockRenderNode*>(after[i].get());
        if (!block || block->reusesCommittedLayout()) continue;
        const auto* prior = dynamic_cast<const CodeBlockRenderNode*>(before[i]);
        if (!prior || !block->sourceRange().isValid() || block->sourceRange().start != prior->sourceRange().start ||
            block->language() != prior->language()) continue;
        block->retainLineNumbers(*prior);
        const auto lines = prior->children();
        const auto& current = block->pendingLines();
        const auto offset = static_cast<const RenderNode&>(*block).children().prefix();
        for (size_t j = offset; j < std::min(lines.size(), offset + current.size()); ++j) {
            auto* line = dynamic_cast<CodeLineRenderNode*>(current[j - offset].get());
            const auto* old = dynamic_cast<const CodeLineRenderNode*>(lines[j]);
            if (!line || !old || !line->retainMeasurement(*old)) break;
        }
    }
}

class ReusedBlockSpecNode final : public SpecNode {
public:
    ReusedBlockSpecNode(std::shared_ptr<const RenderNode> prototype, RenderDocumentBuilder::BuildProfile& profile) : prototype_(std::move(prototype)) {
#if defined(DEBUG) && DEBUG
        profile_ = &profile;
#else
        (void)profile;
#endif
    }

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& = {}) const override {
        const DiagnosticTimer timer;
        std::unique_ptr<RenderNode> block = prototype_->cloneForReuse();
        block->setReusesCommittedLayout(true);
#if defined(DEBUG) && DEBUG
        profile_->cloneNanoseconds += timer.elapsedNanoseconds();
#endif

        return block;
    }

private:
    std::shared_ptr<const RenderNode> prototype_;
#if defined(DEBUG) && DEBUG
    RenderDocumentBuilder::BuildProfile* profile_ = nullptr;
#endif

};

} // namespace

RenderDocumentBuilder::RenderDocumentBuilder() : parserGeneration_(nextParserGeneration()) {
    parser = std::make_unique<MarkdownParser>();
}

RenderDocumentBuilder::RenderDocumentBuilder(const std::shared_ptr<MLBuildParam>& param) : parserGeneration_(nextParserGeneration()) {
    if (param) param->normalize();
    parser = std::make_unique<MarkdownParser>(param);
    mBuildParam = param;
}

void RenderDocumentBuilder::setBuildParam(const std::shared_ptr<MLBuildParam>& param) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    if (param) param->normalize();
    mBuildParam = param;
    parser->setBuildParam(param);
    parserGeneration_ = nextParserGeneration();
}

void RenderDocumentBuilder::setParagraphLayoutRuntime(const std::shared_ptr<ParagraphLayoutRuntime>& runtime) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    paragraphLayoutRuntime_ = runtime;
}

void RenderDocumentBuilder::setPrefersSplitPlan(bool enabled) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    prefersSplitPlan_ = enabled;
}

void RenderDocumentBuilder::setLayoutStyle(const MarkdownLayoutStyle& style) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    MarkdownLayoutStyle normalized = style;
    normalized.normalize();
    layoutStyle_ = std::make_shared<const MarkdownLayoutStyle>(std::move(normalized));
}

void RenderDocumentBuilder::resetLayoutStyle() {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    layoutStyle_.reset();
}

void RenderDocumentBuilder::setCustomNodeFactory(const CustomNodeFactory& factory) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    parser->setCustomNodeFactory(factory);
    parserGeneration_ = nextParserGeneration();
}

void RenderDocumentBuilder::setCustomHtmlTagPredicate(const MarkdownParser::CustomHtmlTagPredicate& predicate) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    parser->setCustomHtmlTagPredicate(predicate);
    parserGeneration_ = nextParserGeneration();
}

void RenderDocumentBuilder::setExtensionOptions(const MarkdownExtensionOptions& options) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    parser->setExtensionOptions(options);
    parserGeneration_ = nextParserGeneration();
}

void RenderDocumentBuilder::parse(const std::string& str) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    parseInternal(str);
}

void RenderDocumentBuilder::parseInternal(const std::string& str) {
    presentationSourceEnd_ = std::string::npos;
    reusedBlockRenderObjectCount_ = 0;
    buildProfile_ = BuildProfile();
    parser->setParseErrorCallback(callback);
    parser->parse(str);
}

std::shared_ptr<RenderDocument> RenderDocumentBuilder::build(const std::string& str, size_t presentationSourceEnd) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    parseInternal(str);
    if (!preparePresentationInternal(presentationSourceEnd)) return {};
    return buildParsedInternal();
}

std::shared_ptr<RenderDocument> RenderDocumentBuilder::buildParsed(RenderBuildInputs inputs) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    return buildParsedInternal(std::move(inputs));
}

bool RenderDocumentBuilder::canReusePresentation(const RenderDocument& document) const {
    const auto tree = document.getRenderTree();
    const auto root = tree ? tree->layoutRoot() : nullptr;
    if (!root || !root->hasResolvedEnvironment()) return false;
    return environmentReuseFailure(layoutEnvironment(0), root.get()) == RenderReuseFailure::None;
}

std::shared_ptr<RenderDocument> RenderDocumentBuilder::buildParsedInternal(RenderBuildInputs inputs) {
    buildProfile_ = BuildProfile();
    reusedBlockRenderObjectCount_ = 0;
    if (inputs.paragraphRuntime) paragraphLayoutRuntime_ = std::move(inputs.paragraphRuntime);
    if (inputs.delta) {
        inputs.reusableBlockCount = inputs.delta->sourceStableBlocks;
        inputs.reusableSourcePrefixEnd = inputs.delta->paragraphPrefixEnd;
    }
    inputs.reusableBlockCount = inputs.previousRoot ? std::min(inputs.reusableBlockCount, inputs.previousRoot->children().size()) : 0;
    if (paragraphLayoutRuntime_ && !paragraphLayoutRuntime_->fontGenerationIsCurrent()) {
        reusedBlockRenderObjectCount_ = 0;
        return rejectBuild("layout", "font-generation-changed");
    }
    try {
        const DiagnosticTimer setupTimer;
        MeasureContext context = layoutEnvironment(inputs.reusableSourcePrefixEnd);
        if (inputs.previousRoot) {
            const auto failure = environmentReuseFailure(context, inputs.previousRoot.get());
#if defined(DEBUG) && DEBUG
            buildProfile_.reuseFailure = failure;
#endif
            if (inputs.delta) {
                inputs.delta->paintInvalidated = failure != RenderReuseFailure::None;
                inputs.delta->layoutInvalidated = failure != RenderReuseFailure::None &&
                    failure != RenderReuseFailure::PaintChanged;
            }
            if (failure != RenderReuseFailure::None) {
                inputs.previousRoot.reset();
                inputs.reusableBlockCount = 0;
                // Paint is reprojected from fresh nodes; unchanged paragraphs can retain their geometry.
                if (failure != RenderReuseFailure::PaintChanged) context.reusableSourcePrefixEnd = 0;
            }
        }
#if defined(DEBUG) && DEBUG
        buildProfile_.layoutSetupNanoseconds = setupTimer.elapsedNanoseconds();
#endif
        if (inputs.delta) {
            inputs.delta->renderBlockLimit = inputs.reusableBlockCount;
            inputs.delta->paragraphPrefixEnd = context.reusableSourcePrefixEnd;
        }
        const DiagnosticTimer constructionTimer;
        std::unique_ptr<RenderNode> root = createRenderRoot(inputs);
        const auto* previous = inputs.previousRoot && inputs.previousTree && inputs.previousTree->layoutRoot() == inputs.previousRoot
            ? inputs.previousTree.get() : nullptr;
        if (root && previous) retainPartialBlocks(*root, *inputs.previousRoot, inputs.reusableBlockCount);
#if defined(DEBUG) && DEBUG
        buildProfile_.renderObjectBuildNanoseconds = constructionTimer.elapsedNanoseconds();
#endif
        const DiagnosticTimer layoutTimer;
        std::shared_ptr<ParagraphLayoutRuntime::ProjectionBatch> batch;
        if (context.reusableSourcePrefixEnd >= 0 && context.paragraphLayoutRuntime && parser) {
            batch = std::make_shared<ParagraphLayoutRuntime::ProjectionBatch>();
            const auto& source = parser->sourceContent();
            batch->sourceEnd = std::min(presentationSourceEnd_, source.size());
            // The parser excludes a trailing space from the open paragraph.
            // Keep its checkpoint until the next packet. Only the compaction
            // boundary moves, never the source, presentation or break rules.
            const auto end = batch->sourceEnd;
            if (end > 1 && source[end - 1] == ' ' && source[end - 2] != ' ')
                --batch->sourceEnd;
            // Only the changed terminal paragraph can borrow a checkpoint.
            // A different tree, environment, position or source start is a miss.
            if (previous && root && inputs.previousSyntax && inputs.delta && !inputs.delta->resourcesChanged) {
                const auto next = static_cast<const RenderNode&>(*root).children();
                const auto old = inputs.previousRoot->children();
                if (next.size() == old.size() && next.size() == inputs.reusableBlockCount + 1) {
                    const auto* target = dynamic_cast<const ParagraphRenderNode*>(next.back());
                    const auto* prior = dynamic_cast<const ParagraphRenderNode*>(old.back());
                    if (target && prior && target->sourceRange().isValid() &&
                        target->sourceRange().start == prior->sourceRange().start &&
                        target->sourceRange().end > prior->sourceRange().end &&
                        (prior->inlineItems().size() >= 3 || (prior->inlineItems().size() == 1 &&
                         prior->inlineItems().front().text.size() >= 128))) {
                        batch->target = target;
                        batch->previous = prior->transactionResult();
                        batch->previousNode = prior;
                    }
                }
            }
            context.paragraphLayoutRuntime = std::make_shared<ParagraphLayoutRuntime>(*context.paragraphLayoutRuntime);
            context.paragraphLayoutRuntime->projectionBatch_ = batch;
        }
        const auto tree = layout(std::move(root), context, previous);
        if (batch && tree && tree->renderSnapshot()) batch->finish();
        batch.reset();
#if defined(DEBUG) && DEBUG
        buildProfile_.measureLayoutNanoseconds = layoutTimer.elapsedNanoseconds();
#endif
        const DiagnosticTimer publicationTimer;
        std::shared_ptr<RenderDocument> document = publish(tree, previous ? inputs.previousSplit.get() : nullptr,
                                                           previous ? inputs.previousPlan.get() : nullptr);
#if defined(DEBUG) && DEBUG
        buildProfile_.publicationNanoseconds = publicationTimer.elapsedNanoseconds();
#endif
        return document;
    } catch (const TextMeasurementError& error) {
        reusedBlockRenderObjectCount_ = 0;
        return rejectBuild("measurement", error.what());
    }
}

std::shared_ptr<RenderDocument> RenderDocumentBuilder::publish(const std::shared_ptr<const RenderTree>& tree, const BlockContainerRenderPlanSplit* previous, const RenderPlan* previousPlan) {
#if MARKLINE_STREAM_PROFILING_ENABLED
    const diagnostics::StreamWorkScope work(diagnostics::StreamWorkStage::Publish);
#endif
    if (!tree || !tree->layoutRoot()) return parsedDocumentReady() ? rejectBuild("publish", "render-tree-missing") : nullptr;

    std::shared_ptr<RenderDocument> document = std::make_shared<RenderDocument>();
    const DiagnosticTimer commandTimer;
    std::shared_ptr<const BlockContainerRenderPlanSplit> split;
    const auto configure = [&](RenderPlan& plan) {
        plan.fontSize = mBuildParam ? mBuildParam->fontSize : 14.0;
        plan.fontName = mBuildParam && !mBuildParam->fontName.empty() ? mBuildParam->fontName : "Serif";
        if (paragraphLayoutRuntime_) plan.documentGeneration = paragraphLayoutRuntime_->documentGeneration();
        plan.publicationReceipt.documentGeneration = plan.documentGeneration;
    };
    RenderPlan plan;
    if (prefersSplitPlan_ && tree->renderSnapshot() && !tree->renderSnapshot()->blockContainerPlacements().empty()) {
        plan = RenderPlanBuilder::metadata(*tree);
        configure(plan);
        split = BlockContainerPlanner::buildSplit(plan, previous);
    }
    if (!split) {
        plan = RenderPlanBuilder::build(*tree, previousPlan);
        configure(plan);
    }
#if defined(DEBUG) && DEBUG
    buildProfile_.metrics.commandBuildNanoseconds = commandTimer.elapsedNanoseconds();
    buildProfile_.metrics.commandCount = split ? tree->queryIndex().size() : plan.commands.size();
#endif
    const DiagnosticTimer sourceTimer;
    document->setRawContent(parser ? parser->getRawContent() : std::string());
    if (parser) document->setSourceSnapshot(parser->sourceSnapshot(), presentationSourceEnd_);
    else document->setSourceContent({}, presentationSourceEnd_);
#if defined(DEBUG) && DEBUG
    buildProfile_.metrics.sourceCopyNanoseconds = sourceTimer.elapsedNanoseconds();
#endif
    if (paragraphLayoutRuntime_ && !paragraphLayoutRuntime_->fontGenerationIsCurrent()) return rejectBuild("publish", "font-generation-changed");
    std::string rejectionReason;
    const bool committed = split
        ? document->publishRenderDocument(std::make_shared<const RenderPlan>(std::move(plan)), tree,
                                          &buildProfile_.metrics, &rejectionReason, std::move(split))
        : document->commitRenderDocument(std::move(plan), tree, &buildProfile_.metrics, &rejectionReason);
    if (!committed) {
        const auto collectIssues = [&](const auto& self, const RenderNode& node) -> void {
            if (const auto* transaction = node.paragraphTransaction()) {
                for (const auto& issue : transaction->issues) rejectionReason += "; " + issue.message;
                for (const auto& runtime : transaction->textRuntimes()) {
                    for (const auto& issue : runtime.issues) rejectionReason += "; " + issue;
                }
            }
            if (const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&node)) {
                if (const auto& projection = paragraph->fragmentProjection()) {
                    for (const auto& issue : projection->issues) rejectionReason += "; " + issue.machineReason;
                }
            }
            for (const auto& child : node.children()) self(self, *child);
        };
        collectIssues(collectIssues, *tree->layoutRoot());
        diagnostics::renderPlanRejected(rejectionReason);
        return rejectBuild("publish", rejectionReason);
    }
    return document;
}

std::shared_ptr<RenderDocument> RenderDocumentBuilder::rejectBuild(const std::string& stage, const std::string& reason) const {
    if (callback) callback(stage + ": " + reason);
    return {};
}

MeasureContext RenderDocumentBuilder::layoutEnvironment(int reusableSourcePrefixEnd) const {
    const double maxWidth = mBuildParam ? mBuildParam->maxWidth : 0.0;
    MeasureContext measureContext;
    measureContext.constraints.maxWidth = maxWidth;
    measureContext.fontName = mBuildParam && !mBuildParam->fontName.empty() ? mBuildParam->fontName : "Serif";
    measureContext.fontSize = mBuildParam ? mBuildParam->fontSize : 14.0;
    measureContext.fontStyle = (mBuildParam ? mBuildParam->style : 0) | Font::PLAIN;
    measureContext.rasterScale = mBuildParam ? mBuildParam->screenScale : 1.0;
    measureContext.foreground = foreground_;
    measureContext.background = background_;
    if (mBuildParam && mBuildParam->lineHeightMultiple > 0.0) {
        measureContext.lineHeight = measureContext.fontSize * (1.0 + mBuildParam->lineHeightMultiple);
    }
    measureContext.alignment = mBuildParam ? mBuildParam->align : Align::Natural;
    measureContext.rtl = mBuildParam && mBuildParam->enableRTL;
    measureContext.markdownStyle = layoutStyle_ ? layoutStyle_ : std::make_shared<const MarkdownLayoutStyle>(MLLayoutConfig::Instance().snapshot());
    measureContext.paragraphLayoutRuntime = paragraphLayoutRuntime_;
    measureContext.reusableSourcePrefixEnd = reusableSourcePrefixEnd;
    return measureContext;
}

std::shared_ptr<const RenderTree> RenderDocumentBuilder::layout(std::unique_ptr<RenderNode> root, const MeasureContext& measureContext, const RenderTree* previous) {
#if MARKLINE_STREAM_PROFILING_ENABLED
    const diagnostics::StreamWorkScope work(diagnostics::StreamWorkStage::Layout);
#endif
    if (!root) return {};
    LayoutContext layoutContext = measureContext;
    const DiagnosticTimer measureTimer;
    root->measure(measureContext);
#if defined(DEBUG) && DEBUG
    buildProfile_.measureNanoseconds = measureTimer.elapsedNanoseconds();
#endif
    const DiagnosticTimer placementTimer;
    root->layout(layoutContext);
#if defined(DEBUG) && DEBUG
    buildProfile_.placementNanoseconds = placementTimer.elapsedNanoseconds();
#endif
    RenderTree::BuildProfile treeProfile;
    std::shared_ptr<const RenderTree> tree = RenderTree::build(std::move(root), &treeProfile, previous);
#if defined(DEBUG) && DEBUG
    buildProfile_.nodeIdentityNanoseconds = treeProfile.nodeIdentityNanoseconds;
    buildProfile_.fragmentProjectionNanoseconds = treeProfile.fragmentProjectionNanoseconds;
    buildProfile_.interactionIndexNanoseconds = treeProfile.interactionIndexNanoseconds;
    buildProfile_.metrics = treeProfile.metrics;
#endif
    return tree;
}

std::unique_ptr<RenderNode> RenderDocumentBuilder::createRenderRoot(const RenderBuildInputs& inputs) {
    const auto& previousRoot = inputs.previousRoot;
    const size_t reusableBlockCount = inputs.reusableBlockCount;
    reusedBlockRenderObjectCount_ = 0;
    if (!parsedDocumentReady()) return {};
    const std::shared_ptr<SyntaxNode> rootNode = parsedRootNode();
    std::vector<std::shared_ptr<SpecNode>> children;
    children.reserve(rootNode->mChildren.size());
    for (size_t index = 0; index < rootNode->mChildren.size(); ++index) {
        const std::shared_ptr<SyntaxNode>& node = rootNode->mChildren[index];
        if (!node) continue;
        const bool rebuild = index < inputs.rebuildBlocks.size() && inputs.rebuildBlocks[index];
        const RenderNode* prototype = previousRoot && index < reusableBlockCount && !rebuild
            ? previousRoot->children()[index] : nullptr;
        bool reusable = false;
        if (prototype) {
            const DiagnosticTimer timer;
            reusable = prototype->supportsStructuralReuse() && prototype->stableNodeId() == node->stableNodeId() && prototype->sourceRange().start == node->getSourceRange().start && prototype->sourceRange().end == node->getSourceRange().end;
            // A previously terminal paragraph gains spacing when a sibling appears.
            if (reusable && dynamic_cast<ParagraphSyntaxNode*>(node.get())) {
                const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(prototype);
                reusable = paragraph && paragraph->hasParagraphSpacing() == (index + 1 < rootNode->mChildren.size());
            }
#if defined(DEBUG) && DEBUG
            buildProfile_.reuseCheckNanoseconds += timer.elapsedNanoseconds();
#endif
        }
        if (reusable) {
            // This alias is temporary. The new tree retains only the block content.
            children.push_back(std::make_shared<ReusedBlockSpecNode>(std::shared_ptr<const RenderNode>(previousRoot, prototype), buildProfile_));
            ++reusedBlockRenderObjectCount_;
        } else {
            const bool partial = previousRoot && inputs.previousTree && inputs.previousTree->layoutRoot() == previousRoot &&
                index == reusableBlockCount && index + 1 == rootNode->mChildren.size() &&
                index + 1 == previousRoot->children().size() && !rebuild;
            std::shared_ptr<SpecNode> element;
            if (partial && inputs.previousSyntax && index < inputs.previousSyntax->mChildren.size()) {
                auto* table = dynamic_cast<TableSyntaxNode*>(node.get());
                const auto* prior = dynamic_cast<const TableSyntaxNode*>(inputs.previousSyntax->mChildren[index].get());
                const auto* rendered = dynamic_cast<const TableRenderNode*>(previousRoot->children()[index]);
                if (table && prior && rendered)
                    element = table->buildWithPrevious(*prior, std::shared_ptr<const RenderNode>(previousRoot, rendered));
            }
            if (!element) element = node->buildSpecNode();
            if (partial) {
                auto* spec = dynamic_cast<CodeBlockSpecNode*>(element.get());
                const auto* old = dynamic_cast<const CodeBlockRenderNode*>(previousRoot->children()[index]);
                if (spec && old) spec->setPreviousBlock(std::shared_ptr<const CodeBlockRenderNode>(previousRoot, old));
            }
            if (element) children.push_back(element);
        }
    }
    DocumentSpecNode document(std::move(children));
    document.sourceRange = rootNode->getSourceRange();
    document.stableNodeId = rootNode->stableNodeId();
    return document.buildRenderNode();
}

bool RenderDocumentBuilder::parsedDocumentReady() const {
    return parser && parser->rootNode() && !parser->budgetExceeded();
}

std::shared_ptr<SyntaxNode> RenderDocumentBuilder::parsedRootNode() const {
    return parser ? parser->rootNode() : std::shared_ptr<SyntaxNode>();
}

std::shared_ptr<const std::string> RenderDocumentBuilder::parsedSourceSnapshot() const {
    return parser ? parser->sourceSnapshot() : nullptr;
}

void RenderDocumentBuilder::adoptParsedRootNode(std::shared_ptr<SyntaxNode> rootNode, std::string sourceContent) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    presentationSourceEnd_ = std::string::npos;
    if (parser) parser->adoptRootNode(std::move(rootNode), std::move(sourceContent));
}

bool RenderDocumentBuilder::preparePresentation(size_t sourceEnd) {
    const BuildAccessGuard access(activeOperation_, "RenderDocumentBuilder");
    return preparePresentationInternal(sourceEnd);
}

bool RenderDocumentBuilder::preparePresentationInternal(size_t sourceEnd) {
    if (!parsedDocumentReady()) return false;
    if (presentationSourceEnd_ != std::string::npos) {
        if (presentationSourceEnd_ == sourceEnd) return true;
        parser->parse(parser->sourceContent());
        presentationSourceEnd_ = std::string::npos;
        if (!parsedDocumentReady()) return false;
    }
    if (sourceEnd == std::string::npos || sourceEnd >= parser->sourceContent().size()) return true;
    auto source = parser->sourceSnapshot();
    auto prefix = sourceEnd == 0 ? std::shared_ptr<SyntaxNode>() : StreamPresentation::prefixRoot(parser->rootNode(), sourceEnd, mBuildParam, *source);
    if (!prefix) {
        // Uncloneable extensions or synthetic text ranges use the same configured parser.
        parser->parse(source->substr(0, sourceEnd));
        if (!parsedDocumentReady()) return false;
        prefix = parser->rootNode();
        prefix->snapshotBuildParams(mBuildParam);
    }
    parser->adoptSnapshot(std::move(prefix), std::move(source));
    presentationSourceEnd_ = sourceEnd;
    return true;
}


void RenderDocumentBuilder::setCustomElementRegistry(std::shared_ptr<const CustomElementRegistrySnapshot> registry) {
    const BuildAccessGuard guard(activeOperation_, "RenderDocumentBuilder");
    parser->setCustomElementRegistry(std::move(registry));
    parserGeneration_ = nextParserGeneration();
}

void RenderDocumentBuilder::setRootColors(std::shared_ptr<Color> foreground, std::shared_ptr<Color> background) {
    const BuildAccessGuard guard(activeOperation_, "RenderDocumentBuilder");
    foreground_ = std::move(foreground);
    background_ = std::move(background);
}

} // namespace md
