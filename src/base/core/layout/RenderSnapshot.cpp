//
//  RenderSnapshot.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderSnapshot.h"
#include "DiagnosticTimer.h"

#include "GlyphRunPaint.h"
#include "TextGeometry.h"
#include "ParagraphFragmentBuilder.h"
#include "ParagraphRenderNode.h"
#include "RenderNode.h"
#include "CodeBlockRenderNode.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <unordered_set>

namespace md {

// Ranges refer to the owning snapshot's own immutable array. Never retain the
// previous tree or its snapshot after a stream revision has been built.
struct BlockProjectionIndex {
    struct Span {
        size_t begin;
        size_t end;
        int nextId;
        double x;
        double y;
        uint64_t generation;
        FramePublicationReceipt receipt;
        const ParagraphLayoutTransactionResult* transaction; // identity only while the previous tree is alive
    };
    // A completed fence batch is an indivisible immutable run. Keep one
    // receipt and a compact line index instead of copying a hash entry and
    // the complete publication receipt per line on every append.
    static constexpr size_t linesPerGroup = CodeLinePage::capacity;
    struct LineGroup {
        struct Line {
            size_t begin;
            int nextId;
            double x, y;
            const ParagraphLayoutTransactionResult* transaction;
        };
        Line lines[linesPerGroup];
        std::weak_ptr<const CodeLinePage> page;
        size_t end = 0;
        uint64_t generation = 0;
        FramePublicationReceipt receipt;
    };
    std::unordered_map<int, std::shared_ptr<const LineGroup>> groups;
    std::unordered_map<int, Span> byNode;
    std::weak_ptr<const BlockProjectionIndex> baseline;
    std::vector<bool> reusedHosts;
};

namespace {

struct LayoutProjection {
    SnapshotBlocks<FrameRenderItem> completed;
    std::vector<FrameRenderItem> fragments;
    size_t size() const { return completed.size() + fragments.size(); }
    void flush() {
        completed.append(std::move(fragments));
        fragments.clear();
    }
    std::vector<BlockContainerPlacement> blockContainerPlacements;
    std::vector<DocumentHeading> headings;
    uint64_t documentGeneration = 0;
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Committed;
    FramePublicationReceipt publicationReceipt;
    RenderBuildMetrics* metrics = nullptr;
    bool captureSpans = false;
    const RenderSnapshot* previous = nullptr;
    const BlockProjectionIndex* previousIndex = nullptr;
    std::shared_ptr<BlockProjectionIndex> index;
};

#if defined(DEBUG) && DEBUG
std::string resolvedStyleToken(const std::string& local, const std::string& inherited) {
    // Keep diagnostic labels readable without using them to resolve layout or paint behavior.
    if (local.empty()) return inherited;
    if (inherited.rfind("heading.", 0) == 0 && local.rfind("heading.", 0) != 0) return inherited + "." + local;
    return local;
}
#endif

std::string blockContainerIdentifier(const BlockContainerPlacement& placement, SourceRange sourceRange, size_t index) {
    if (!placement.identifier.empty()) return placement.identifier;
    const char* kind = placement.kind == BlockContainerKind::Table ? "table" : "code-block";
    if (sourceRange.isValid()) return std::string("block-container:") + kind + ":" + std::to_string(sourceRange.start);
    return std::string("block-container:") + kind + ":" + std::to_string(index);
}

BlockContainerPlacement absoluteBlockContainerPlacement(const RenderNode& object, const FrameRect& absoluteRect, size_t index) {
    BlockContainerPlacement placement = *object.blockContainerPlacement();
    placement.viewport.x += absoluteRect.x;
    placement.viewport.y += absoluteRect.y;
    placement.content.x += absoluteRect.x;
    placement.content.y += absoluteRect.y;
    if (placement.viewport.width <= 0.0 || placement.viewport.height <= 0.0) {
        placement.viewport.width = absoluteRect.width;
        placement.viewport.height = absoluteRect.height;
    }
    if (placement.content.width <= 0.0) placement.content.width = placement.viewport.width;
    if (placement.content.height <= 0.0) placement.content.height = placement.viewport.height;
    placement.identifier = blockContainerIdentifier(placement, object.sourceRange(), index);
    return placement;
}

void inheritEnvironment(FrameRenderItem& item, uint32_t foreground, bool hasForeground, const std::shared_ptr<Color>& foregroundColor) {
    if (item.hasForegroundColor || item.foregroundColor) return;
    item.foregroundRGBA = foreground;
    item.hasForegroundColor = hasForeground;
    item.foregroundColor = foregroundColor;
}

bool canMergeGlyphs(const FrameRenderItem& left, const FrameRenderItem& right) {
    return left.type == FrameTypeInline && right.type == FrameTypeInline && left.retainedGlyphRun && right.retainedGlyphRun &&
        left.retainedGlyphRun->direction == TextDirection::LeftToRight && right.retainedGlyphRun->direction == TextDirection::LeftToRight &&
        left.sourceRange.end == right.sourceRange.start && left.decodedTextOffset + left.textData().text.size() == right.decodedTextOffset &&
        left.textData().stableFontId == right.textData().stableFontId && left.textData().fontGeneration == right.textData().fontGeneration && left.textData().fontSize == right.textData().fontSize && left.textData().containsColorGlyphs == right.textData().containsColorGlyphs &&
        left.textData().fontStyle == right.textData().fontStyle && left.semantic == right.semantic && left.codeTokenKind == right.codeTokenKind && left.foregroundRGBA == right.foregroundRGBA &&
        left.textData().fontName == right.textData().fontName && left.lineIndex == right.lineIndex &&
        left.role == right.role && left.sameInteractionData(right) && left.stableNodeId == right.stableNodeId &&
        left.textData().textRuns.empty() && right.textData().textRuns.empty() &&
        left.hasForegroundColor == right.hasForegroundColor && left.foregroundColor == right.foregroundColor &&
        left.baseline == right.baseline && left.rect.y == right.rect.y && left.rect.height == right.rect.height &&
        std::abs(left.rect.x + left.rect.width - right.rect.x) < 1e-6;
}

enum class ParagraphProjectionResult {
    NotApplicable,
    Projected,
    Rejected
};

ParagraphProjectionResult projectParagraphTransaction(const RenderNode& object, const FrameRect& absoluteRect, const std::string& inheritedStyle, uint32_t foreground, bool hasForeground, const std::shared_ptr<Color>& foregroundColor, const std::shared_ptr<const std::string>& blockContainerId, int parentFragmentId, int& nextId, int& nextPaintOrder, LayoutProjection& projection, RenderSemantic semantic) {
    const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&object);
    if (!object.requiresTransactionLayout()) return ParagraphProjectionResult::NotApplicable;
    if (!object.paragraphTransaction()) {
        projection.publicationOutcome = TextPublicationOutcome::Fallback;
        projection.publicationReceipt.outcome = projection.publicationOutcome;
        return ParagraphProjectionResult::Rejected;
    }
    const auto cached = paragraph ? paragraph->fragmentProjection() : nullptr;
    ParagraphFragmentProjection generated;
    if (!cached) generated = ParagraphFragmentBuilder::build(*object.paragraphTransaction(), object.resolvedEnvironment(), absoluteRect.x, absoluteRect.y);
    const ParagraphFragmentProjection& paragraphProjection = cached ? *cached : generated;
#if defined(DEBUG) && DEBUG
    if (projection.metrics && !cached) projection.metrics->glyphCount += paragraphProjection.glyphCount;
#endif
    if (!paragraphProjection.ready()) {
        projection.publicationOutcome = TextPublicationOutcome::Fallback;
        projection.publicationReceipt = paragraphProjection.publicationReceipt;
        projection.publicationReceipt.outcome = projection.publicationOutcome;
        return ParagraphProjectionResult::Rejected;
    }
    projection.documentGeneration = std::max(projection.documentGeneration, paragraphProjection.documentGeneration);
    if (projection.publicationOutcome == TextPublicationOutcome::Committed) {
        projection.publicationOutcome = paragraphProjection.publicationOutcome;
        projection.publicationReceipt = paragraphProjection.publicationReceipt;
    }
    const bool codeLine = object.kind() == RenderNodeKind::Text && semantic == RenderSemantic::CodeBlock;
    bool previousCanMerge = false;
    std::shared_ptr<GlyphRunPaintContract> pendingGlyphs;
    for (size_t index = 0; index < paragraphProjection.fragments.size(); ++index) {
        FrameRenderItem item = cached ? paragraphProjection.fragments[index] : std::move(generated.fragments.edit(index));
        const RenderNode* owner = &object;
        if (item.type == FrameTypeCustomView) {
            owner = paragraph ? paragraph->inlineAttachment(item.stableNodeId) : nullptr;
            if (!owner) {
                projection.publicationOutcome = TextPublicationOutcome::Fallback;
                projection.publicationReceipt.outcome = projection.publicationOutcome;
                return ParagraphProjectionResult::Rejected;
            }
        }
        item.id = -1;
        item.parentId = -1;
        item.paintOrder = 0;
        const FrameRect localRect = item.rect;
        const bool resolvesParagraphRun = !object.textRuns().empty();
#if defined(DEBUG) && DEBUG
        if (projection.metrics && resolvesParagraphRun && item.textData().textRuns.empty()) projection.metrics->avoidedTextRunCount += owner->textRuns().size();
#endif
        // Do not copy a whole run list that the offset-based resolver immediately discards.
        owner->resolveLocalItem(absoluteRect, item, nextId++, nextPaintOrder++, inheritedStyle, !resolvesParagraphRun, semantic);
        // Uncaptured code (including unsupported languages) uses the host's plain-code color.
        // Highlighted ranges below override it without creating synthetic gap runs.
        if (codeLine && object.resolvedEnvironment().markdownStyle) {
#if defined(DEBUG) && DEBUG
            item.styleToken = "code.plain";
#endif
            item.foregroundRGBA = object.resolvedEnvironment().markdownStyle->codeTokenColors[0];
            item.hasForegroundColor = true;
            item.foregroundColor.reset();
        }
        if (resolvesParagraphRun) {
            if (!item.textData().textRuns.empty()) item.editTextData().textRuns.clear();
            const size_t offset = item.decodedTextOffset;
            const auto& runs = object.textRuns();
            auto run = std::upper_bound(runs.begin(), runs.end(), offset, [](size_t byte, const FrameRenderTextRun& value) { return byte < value.startByte; });
            if (run != runs.begin() && offset < (--run)->endByte) {
#if defined(DEBUG) && DEBUG
                item.styleToken = run->styleToken;
#endif
                item.codeTokenKind = run->codeTokenKind;
                item.foregroundRGBA = run->foregroundRGBA;
                item.hasForegroundColor = run->hasForegroundColor;
                if (run->hasForegroundColor) item.foregroundColor.reset();
            }
        }
        if (item.type == FrameTypeCustomView) {
            item.rect = {absoluteRect.x + localRect.x, absoluteRect.y + localRect.y, localRect.width, localRect.height};
            item.setAccessibilityLabel(owner->text());
        }
        item.parentId = parentFragmentId;
        item.containerIdentity = blockContainerId;
        if (!item.hasForegroundColor) inheritEnvironment(item, foreground, hasForeground, foregroundColor);
        const bool mergeText = codeLine || (paragraph && item.semantic != RenderSemantic::InlineCode);
        const bool canMerge = mergeText && item.retainedGlyphRun &&
            item.retainedGlyphRun->direction == TextDirection::LeftToRight && !item.retainedGlyphRun->clusters.empty();
        // The previous item is already in its final slot. Never retain a reference
        // across push_back, and never merge across paragraph boundaries.
        if (canMerge && previousCanMerge && canMergeGlyphs(projection.fragments.back(), item)) {
            auto& pending = projection.fragments.back();
            if (!pendingGlyphs) pendingGlyphs = std::make_shared<GlyphRunPaintContract>(*pending.retainedGlyphRun);
            pendingGlyphs->append(*item.retainedGlyphRun);
            pending.retainedGlyphRun = pendingGlyphs;
            pending.setTextData(std::shared_ptr<const FrameTextPaintData>(pendingGlyphs, &pendingGlyphs->textPaint));
            pending.rect.width += item.rect.width;
            pending.sourceRange.end = item.sourceRange.end;
            continue;
        }
        pendingGlyphs.reset();
        previousCanMerge = canMerge;
        projection.fragments.push_back(std::move(item));
    }
    return ParagraphProjectionResult::Projected;
}

// Only the stream builder can mark a block as a committed clone, after
// validating the source, parser configuration, layout and paint inputs.
// Reproject shifted blocks: glyph payloads include absolute paint positions.
bool appendCommittedBlock(const RenderNode& node, const FrameRect& rect, const std::shared_ptr<const std::string>& container,
                          int parent, int& nextId, int& nextPaintOrder, LayoutProjection& projection) {
    if (!projection.previousIndex) return false;
    const auto& spans = projection.previousIndex->byNode;
    const auto found = spans.find(node.nodeId());
    if (found == spans.end()) return false;
    const auto& span = found->second;
    if (span.x != rect.x || span.y != rect.y) return false;
    const auto& source = projection.previous->fragments();
    const auto& first = source[span.begin];
    if (first.parentId != parent || first.nodeId != node.nodeId() || (container ? first.blockContainerId() != *container : !first.blockContainerId().empty()) ||
        span.transaction != node.paragraphTransaction()) return false;
    if (node.kind() != RenderNodeKind::Text && first.stableNodeId != node.stableNodeId()) return false;
    const int shift = nextId - first.id;
    if (first.paintOrder + shift != nextPaintOrder || (shift && node.kind() != RenderNodeKind::Text)) return false;
    if (node.kind() == RenderNodeKind::Text) {
        // Copy only the incomplete or changed batch. Its IDs, source region
        // and stable identity may have changed since the previous publication.
        for (size_t i = span.begin; i < span.end; ++i) {
            projection.fragments.push_back(source[i]);
            auto& item = projection.fragments.back();
            item.stableNodeId = node.stableNodeId();
            item.id += shift;
            item.paintOrder += shift;
            item.markdownRegion.reset(); // Inherit this revision's copy source.
        }
    } else if (!projection.completed.share(source, span.begin, span.end)) {
        for (size_t i = span.begin; i < span.end; ++i) projection.fragments.push_back(source[i]);
    }
    // Merged glyphs leave gaps. The number of fragments is not the ID delta.
    nextPaintOrder += span.nextId - first.id;
    nextId = span.nextId + shift;
    projection.documentGeneration = span.generation;
    projection.publicationReceipt = span.receipt;
#if defined(DEBUG) && DEBUG
    if (projection.metrics) ++projection.metrics->reusedBlockProjectionCount;
#endif
    return true;
}

// Validate every retained transaction before borrowing a complete batch.
// The host background and pinned numbers change with the fence's extent.
// Aim for 4 KiB of plain text fragments per batch. Highlighted lines
// typically produce several fragments each.
constexpr size_t codeBatch = BlockProjectionIndex::linesPerGroup;
bool shareCodeBatch(ConstChildren lines, size_t start, const FrameRect& origin, const std::string& container,
                    int parent, int& nextId, int& nextPaintOrder, LayoutProjection& projection) {
    if (!projection.previousIndex || lines.size() - start < codeBatch ||
        projection.publicationOutcome != TextPublicationOutcome::Committed) return false;
    if (!lines[start]) return false;
    const int key = lines[start]->nodeId();
    const auto& groups = projection.previousIndex->groups;
    const auto found = groups.find(key);
    if (found == groups.end()) return false;
    const auto& batch = *found->second;
    const auto& source = projection.previous->fragments();
    const size_t begin = projection.size();
    if (batch.lines[0].begin != begin || batch.end > source.size()) return false;
    int id = nextId;
    // Page identity covers the immutable transactions, IDs and local geometry.
    // Check the translation and the host-specific fragment numbering separately.
    const bool samePage = start < lines.prefix() && batch.page.lock() == lines.page(start);
    if (samePage) {
        const auto& span = batch.lines[0];
        const auto& first = source[begin];
        if (span.x != origin.x + lines[start]->rect().x || span.y != origin.y + lines[start]->rect().y ||
            first.parentId != parent || first.blockContainerId() != container || first.id != nextId ||
            first.paintOrder != nextPaintOrder || first.markdownRegion) return false;
        id = batch.lines[codeBatch - 1].nextId;
    } else {
        for (size_t i = 0; i < codeBatch; ++i) {
            const auto* line = lines[start + i];
            const auto& span = batch.lines[i];
            if (!line || !line->reusesCommittedLayout() || !span.transaction ||
                span.transaction != line->paragraphTransaction() ||
                span.x != origin.x + line->rect().x || span.y != origin.y + line->rect().y) return false;
            const auto& first = source[span.begin];
            if (first.nodeId != line->nodeId() || first.id != id || first.paintOrder != nextPaintOrder + (id - nextId) ||
                first.parentId != parent || first.markdownRegion || first.stableNodeId != line->stableNodeId() ||
                first.blockContainerId() != container) return false;
            id = span.nextId;
        }
    }
    if (!projection.completed.share(source, begin, batch.end)) return false;
    if (!projection.index) projection.index = std::make_shared<BlockProjectionIndex>();
    if (!samePage && start < lines.prefix()) {
        // The old tail became a sealed page. Bind the checked spans once so
        // later appends no longer revalidate this group line by line.
        auto sealed = std::make_shared<BlockProjectionIndex::LineGroup>(batch);
        sealed->page = lines.page(start);
        projection.index->groups.emplace(key, std::move(sealed));
    } else {
        projection.index->groups.emplace(key, found->second);
    }
    projection.documentGeneration = std::max(projection.documentGeneration, batch.generation);
    projection.publicationReceipt = batch.receipt;
    nextPaintOrder += id - nextId;
    nextId = id;
#if defined(DEBUG) && DEBUG
    if (projection.metrics) projection.metrics->reusedBlockProjectionCount += codeBatch;
#endif
    return true;
}

// A partially valid group is never borrowed as a unit. Preserve the
// individual spans for the usual per-line fallback on the next revision.
void recordCodeGroup(BlockProjectionIndex& index, ConstChildren lines, size_t start,
                     const BlockProjectionIndex::Span (&group)[codeBatch]) {
    for (size_t i = 0; i < codeBatch; ++i) {
        if (!group[i].transaction || (i && group[i - 1].end != group[i].begin)) {
            for (size_t j = 0; j < codeBatch; ++j)
                if (group[j].generation) index.byNode.emplace(lines[start + j]->nodeId(), group[j]);
            return;
        }
    }
    auto batch = std::make_shared<BlockProjectionIndex::LineGroup>();
    for (size_t i = 0; i < codeBatch; ++i) {
        const auto& span = group[i];
        batch->lines[i] = {span.begin, span.nextId, span.x, span.y, span.transaction};
        batch->generation = std::max(batch->generation, span.generation);
    }
    if (start < lines.prefix()) batch->page = lines.page(start);
    batch->end = group[codeBatch - 1].end;
    batch->receipt = group[codeBatch - 1].receipt;
    index.groups.emplace(lines[start]->nodeId(), std::move(batch));
}

void collectFragments(const RenderNode& object, const FrameRect& origin, const std::string& inheritedStyle, uint32_t inheritedForeground, bool inheritedHasForeground, const std::shared_ptr<Color>& inheritedForegroundColor, const std::shared_ptr<const std::string>& inheritedBlockContainerId, int parentFragmentId, int& nextId, int& nextPaintOrder, LayoutProjection& projection, RenderSemantic inheritedSemantic = RenderSemantic::None, bool parentCommitted = false,
                      BlockProjectionIndex::Span* groupLine = nullptr) {
    const FrameRect absoluteRect = {origin.x + object.rect().x, origin.y + object.rect().y, object.rect().width, object.rect().height};
    if (object.headingLevel() > 0) {
        DocumentHeading heading;
        heading.level = object.headingLevel();
        heading.sourceRange = object.sourceRange();
        heading.rect = absoluteRect;
        const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&object);
        if (paragraph) for (const auto& item : paragraph->inlineItems()) {
            if (item.isAttachment()) {
                const auto alt = item.metadata.find("alt");
                if (alt != item.metadata.end()) heading.title += alt->second;
            } else if (item.type == InlineItemType::SoftBreak || item.type == InlineItemType::HardBreak) heading.title += ' ';
            else if (item.type != InlineItemType::Penalty) heading.title += item.text;
        }
        else heading.title = object.text();
        projection.headings.push_back(std::move(heading));
    }
#if defined(DEBUG) && DEBUG
    const std::string style = resolvedStyleToken(object.styleToken(), inheritedStyle);
#else
    const std::string& style = inheritedStyle;
#endif
    const RenderSemantic semantic = object.semantic() == RenderSemantic::None ? inheritedSemantic : object.semantic();
    const uint32_t foreground = object.hasForegroundColor() ? object.foregroundRGBA() : inheritedForeground;
    const bool hasForeground = object.hasForegroundColor() || inheritedHasForeground;
    const std::shared_ptr<Color> objectForeground = object.foregroundColor() ? object.foregroundColor() : object.resolvedForegroundColor();
    const std::shared_ptr<Color> foregroundColor = objectForeground ? objectForeground : inheritedForegroundColor;
    std::shared_ptr<const std::string> hostIdentity;
    if (object.blockContainerPlacement()) {
        BlockContainerPlacement placement = absoluteBlockContainerPlacement(object, absoluteRect, projection.blockContainerPlacements.size());
        hostIdentity = std::make_shared<const std::string>(placement.identifier);
        projection.blockContainerPlacements.push_back(std::move(placement));
    }

    const auto& blockContainerId = hostIdentity ? hostIdentity : inheritedBlockContainerId;
    const bool codeLine = object.kind() == RenderNodeKind::Text && semantic == RenderSemantic::CodeBlock &&
        object.requiresTransactionLayout();
    const bool host = object.blockContainerPlacement() &&
        (object.kind() == RenderNodeKind::Table || object.kind() == RenderNodeKind::CodeBlock);
    // A top-level paragraph retains its immutable transaction and absolute
    // projection only when the builder accepted the exact same source block.
    const bool paragraph = object.parentNodeId() == 0 && object.kind() == RenderNodeKind::Paragraph &&
        object.paragraphTransaction() && object.supportsStructuralReuse();
    // Keep table rows independent. Only rows that retained all paragraph
    // transactions and column geometry are marked reusable by TableRenderNode.
    const bool row = object.kind() == RenderNodeKind::TableRow && blockContainerId;
    const bool indexed = projection.captureSpans && (codeLine || host || paragraph || row) &&
        projection.publicationOutcome == TextPublicationOutcome::Committed;
    // Keep each complete host in an independently owned buffer.
    if (indexed && (host || paragraph || row)) projection.flush();
    const size_t begin = projection.size();
    const size_t placements = projection.blockContainerPlacements.size();
    const size_t headings = projection.headings.size();
    const uint64_t priorGeneration = projection.documentGeneration;
    if (indexed) projection.documentGeneration = 0;
    const bool reused = indexed && (object.reusesCommittedLayout() || (codeLine && parentCommitted)) &&
        appendCommittedBlock(object, absoluteRect, blockContainerId, parentFragmentId, nextId, nextPaintOrder, projection);
    auto project = [&] {
        const DiagnosticTimer paragraphTimer(projection.metrics && object.requiresTransactionLayout());
        const ParagraphProjectionResult paragraphResult = projectParagraphTransaction(object, absoluteRect, inheritedStyle, foreground, hasForeground, foregroundColor, blockContainerId, parentFragmentId, nextId, nextPaintOrder, projection, semantic);
        if (projection.metrics && paragraphResult != ParagraphProjectionResult::NotApplicable) {
            const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(&object);
#if defined(DEBUG) && DEBUG
            if (!paragraph || !paragraph->fragmentProjection()) ++projection.metrics->paragraphCount;
            projection.metrics->paragraphProjectionNanoseconds += paragraphTimer.elapsedNanoseconds();
#endif
        }
        if (paragraphResult != ParagraphProjectionResult::NotApplicable) return;

        int objectFragmentId = parentFragmentId;
        if (object.localRenderItems().empty()) {
            FrameRenderItem item = object.renderItem(absoluteRect, nextId++, nextPaintOrder++, inheritedStyle, semantic);
            item.parentId = parentFragmentId;
            item.containerIdentity = blockContainerId;
            inheritEnvironment(item, foreground, hasForeground, foregroundColor);
            objectFragmentId = item.id;
            projection.fragments.push_back(std::move(item));
        } else {
            const auto& locals = object.localRenderItems();
            const auto emit = [&](const FrameRenderItem& local) {
                FrameRenderItem item = object.renderLocalItem(absoluteRect, local, nextId++, nextPaintOrder++, inheritedStyle, true, semantic);
                item.parentId = parentFragmentId;
                item.containerIdentity = blockContainerId;
                inheritEnvironment(item, foreground, hasForeground, foregroundColor);
                if (objectFragmentId == parentFragmentId) objectFragmentId = item.id;
                projection.fragments.push_back(std::move(item));
            };
            if (host && object.kind() == RenderNodeKind::CodeBlock && locals.front().type == FrameTypeCode) {
                // Number fragments carry the entire fence range. Place them
                // after the body so appending numbers cannot shift text IDs.
                emit(locals.front());
                const auto lines = object.children();
                const bool batches = indexed && lines.size() >= codeBatch;
                if (batches) projection.flush();
                size_t hint = codeBatch;
                for (size_t i = 0; i < lines.size();) {
                    if (batches && shareCodeBatch(lines, i, absoluteRect, *blockContainerId, objectFragmentId,
                                                  nextId, nextPaintOrder, projection)) {
                        i += codeBatch;
                        continue;
                    }
                    const size_t end = std::min(lines.size(), i + codeBatch);
                    // The last line may still grow. Keep its group indexed by line until
                    // the next group starts, so one edit cannot invalidate its siblings.
                    const bool full = batches && end < lines.size();
                    const size_t start = i;
                    // Stage complete groups locally. No mutable pointer escapes
                    // the build. Partial groups continue using individual spans.
                    BlockProjectionIndex::Span group[codeBatch]{};
                    if (full) projection.fragments.reserve(hint);
                    for (; i < end; ++i) {
                        if (lines[i]) collectFragments(*lines[i], absoluteRect, style, foreground, hasForeground,
                            foregroundColor, blockContainerId, objectFragmentId, nextId, nextPaintOrder, projection,
                            semantic, object.reusesCommittedLayout(), full ? &group[i - start] : nullptr);
                    }
                    if (full && projection.index) recordCodeGroup(*projection.index, lines, start, group);
                    if (batches) {
                        hint = std::min(projection.fragments.size(), 4 * codeBatch);
                        projection.flush();
                    }
                }
                if (batches) projection.fragments.reserve(locals.size() - 1);
                for (size_t j = 1; j < locals.size(); ++j) emit(locals[j]);
                return;
            }
            for (const auto& local : locals) emit(local);
        }
        for (const auto& child : object.children()) {
            if (child) collectFragments(*child, absoluteRect, style, foreground, hasForeground, foregroundColor, blockContainerId, objectFragmentId, nextId, nextPaintOrder, projection, semantic, object.reusesCommittedLayout());
        }
    };
    if (!reused) {
        // Only unbatched projections need a whole-block capacity hint.
        if (indexed && (paragraph || (host && object.kind() == RenderNodeKind::CodeBlock &&
            object.children().size() < codeBatch)) && projection.previousIndex) {
            const auto& spans = projection.previousIndex->byNode;
            const auto last = spans.find(object.nodeId());
            if (last != spans.end()) {
                const auto count = last->second.end - last->second.begin;
                projection.fragments.reserve(count + std::min<size_t>(count / 8, 64));
            }
        }
        project();
    }
    if (indexed && (host || paragraph || row)) projection.flush();
    if (indexed) {
        // Skip empty content and subtrees with additional publication side effects.
        if (projection.documentGeneration && begin < projection.size() &&
            placements == projection.blockContainerPlacements.size() && headings == projection.headings.size() &&
            projection.publicationOutcome == TextPublicationOutcome::Committed) {
            if (!projection.index) projection.index = std::make_shared<BlockProjectionIndex>();
            if (host && reused) {
                // appendCommittedBlock reused this entire host without translating
                // fragments. Nested containers and partial line reuse do not qualify.
                projection.index->reusedHosts.resize(placements);
                projection.index->reusedHosts[placements - 1] = true;
            }
            const BlockProjectionIndex::Span span{
                begin, projection.size(), nextId, absoluteRect.x, absoluteRect.y,
                projection.documentGeneration, projection.publicationReceipt, object.paragraphTransaction()};
            if (groupLine && codeLine) *groupLine = span;
            else projection.index->byNode.emplace(object.nodeId(), span);
        }
        projection.documentGeneration = std::max(priorGeneration, projection.documentGeneration);
    }
}

void appendRecord(const RenderNode& object, std::vector<LayoutNodeRecord>& nodes) {
    nodes.emplace_back();
    auto& node = nodes.back();
    node.nodeId = object.nodeId();
    node.parentNodeId = object.parentNodeId();
    node.stableNodeId = object.stableNodeId();
    node.sourceRange = object.sourceRange();
    node.interaction = object.interaction();
    node.headingLevel = object.headingLevel();
    node.paragraph = object.kind() == RenderNodeKind::Paragraph;
}

void collectNodes(const RenderNode& object, std::vector<LayoutNodeRecord>& nodes) {
    appendRecord(object, nodes);
    for (const auto& child : object.children()) {
        if (child) collectNodes(*child, nodes);
    }
}

std::string headingIdentifier(const std::string& title) {
    std::string result;
    bool separator = false;
    for (const auto& point : decodeUtf8(normalizeUtf8(title, UnicodeNormalizationForm::NFC))) {
        const auto category = unicodeCategory(point.value);
        if (point.value == ' ' || point.value == '\t' || point.value == '\n' || (!category.empty() && category[0] == 'Z')) {
            separator = !result.empty();
            continue;
        }
        if (!point.valid || category.empty() || (category[0] != 'L' && category[0] != 'N' && category[0] != 'M' && point.value != '-' && point.value != '_')) continue;
        if (separator) { result += '-'; separator = false; }
        appendUtf8(point.value >= 'A' && point.value <= 'Z' ? point.value + ('a' - 'A') : point.value, result);
    }
    return result.empty() ? "section" : result;
}

} // namespace

void RenderNode::freezeBlock() {
    if (frozen_ || (kind_ != RenderNodeKind::CodeBlock && kind_ != RenderNodeKind::Table) ||
        !supportsStructuralReuse()) return;
    if (auto* code = dynamic_cast<CodeBlockRenderNode*>(this)) code->sealLines();
    auto records = std::make_shared<std::vector<LayoutNodeRecord>>();
    collectNodes(*this, *records);
    frozen_ = std::make_shared<const FrozenBlock>(
        FrozenBlock{rect_, std::move(children_), std::move(localRenderItems_), std::move(records)});
}

bool RenderSnapshot::reusedHost(size_t index, const RenderSnapshot& previous) const {
    return blockProjectionIndex_ && index < blockProjectionIndex_->reusedHosts.size() &&
        blockProjectionIndex_->reusedHosts[index] && previous.blockProjectionIndex_ &&
        blockProjectionIndex_->baseline.lock() == previous.blockProjectionIndex_;
}

std::shared_ptr<const RenderSnapshot> RenderSnapshot::build(const RenderNode& root, BuildProfile* profile, const RenderSnapshot* previous, size_t nodeCount) {
    if (profile) *profile = BuildProfile();
#if !defined(DEBUG) || !DEBUG
    profile = nullptr;
#endif
    const DiagnosticTimer projectionTimer;
    std::shared_ptr<RenderSnapshot> snapshot(new RenderSnapshot());
    LayoutProjection projection;
    // A one-shot build has no streaming prefix and will never consume this index.
    projection.captureSpans = root.hasResolvedEnvironment() && root.resolvedEnvironment().reusableSourcePrefixEnd >= 0;
    projection.previous = previous;
    projection.previousIndex = previous ? previous->blockProjectionIndex_.get() : nullptr;
    // Only the index spans all fragments. Reserve payload storage per host.
    if (projection.captureSpans && projection.previousIndex && root.resolvedEnvironment().reusableSourcePrefixEnd > 0) {
        const size_t count = previous->fragments().size();
        const auto capacity = count + std::min<size_t>(count / 8, 64);
        projection.completed.reserve(capacity);
        if (projection.previousIndex->byNode.empty()) projection.fragments.reserve(capacity);
        projection.blockContainerPlacements.reserve(previous->blockContainerPlacements().size() + 1);
    }
    projection.metrics = profile ? &profile->metrics : nullptr;
    int nextId = 0;
    int nextPaintOrder = 0;
    collectFragments(root, {0.0, 0.0, 0.0, 0.0}, std::string(), 0, false, std::shared_ptr<Color>(), {}, -1, nextId, nextPaintOrder, projection);
    if (projection.index && previous) projection.index->baseline = previous->blockProjectionIndex_;
    snapshot->blockProjectionIndex_ = std::move(projection.index);
    projection.flush();
    snapshot->fragments_ = std::move(projection.completed);
    std::unordered_map<int, std::shared_ptr<const MarkdownRegionSource>> regions;
    for (size_t i = 0; i < snapshot->fragments_.size(); ++i) {
        const auto& item = snapshot->fragments_[i];
        if (!item.markdownRegion && !regions.empty()) {
            const auto parent = regions.find(item.parentId);
            if (parent != regions.end()) snapshot->fragments_.edit(i).markdownRegion = parent->second;
        }
        const auto& resolved = snapshot->fragments_[i];
        if (resolved.markdownRegion) regions[resolved.id] = resolved.markdownRegion;
    }
    snapshot->buildTextScopes();
    snapshot->blockContainerPlacements_ = std::move(projection.blockContainerPlacements);
    snapshot->headings_ = std::move(projection.headings);
    const DiagnosticTimer headingTimer;
    std::unordered_set<std::string> headingIds;
    std::unordered_map<std::string, size_t> headingSuffixes;
    for (auto& heading : snapshot->headings_) {
        const std::string base = headingIdentifier(heading.title);
        heading.identifier = base;
        auto& suffix = headingSuffixes[base];
        while (!headingIds.insert(heading.identifier).second) heading.identifier = base + "-" + std::to_string(++suffix);
    }
#if defined(DEBUG) && DEBUG
    if (profile) {
        profile->metrics.headingResolutionNanoseconds = headingTimer.elapsedNanoseconds();
        profile->metrics.fragmentCount = snapshot->fragments_.size();
    }
#endif
    snapshot->layoutWidth_ = root.rect().width;
    snapshot->layoutHeight_ = root.rect().height;
    snapshot->documentGeneration_ = projection.documentGeneration;
    snapshot->publicationOutcome_ = projection.publicationOutcome;
    snapshot->publicationReceipt_ = projection.publicationReceipt;
#if defined(DEBUG) && DEBUG
    if (profile) profile->fragmentProjectionNanoseconds = projectionTimer.elapsedNanoseconds();
#endif
    const DiagnosticTimer indexTimer;
    snapshot->nodes_.reserve(nodeCount);
    std::vector<LayoutNodeRecord> pending;
    appendRecord(root, pending);
    for (const auto* child : root.children()) {
        if (!child) continue;
        if (auto records = child->frozenRecords()) {
            snapshot->nodes_.append(std::move(pending));
            pending.clear();
            snapshot->nodes_.appendFrozen(std::move(records), previous ? &previous->nodes_ : nullptr);
        } else collectNodes(*child, pending);
    }
    snapshot->nodes_.append(std::move(pending));
    snapshot->nodes_.freeze();
#if defined(DEBUG) && DEBUG
    if (profile) {
        profile->metrics.nodeCollectionNanoseconds = indexTimer.elapsedNanoseconds();
        profile->metrics.nodeCount = snapshot->nodes_.size();
    }
#endif
    const DiagnosticTimer lookupTimer;
    bool hasInteractions = false;
    snapshot->nodes_.visitRuns([&](const auto& metrics, size_t first, size_t end) {
        // Dense IDs need no lookup map. Preserve the standalone snapshot
        // fallback if a relocated run or external ID breaks that invariant.
        if (snapshot->nodeIndex_.empty() &&
            (!metrics.consecutive || static_cast<size_t>(metrics.firstId) != first)) {
            for (size_t i = 0; i < snapshot->nodes_.size(); ++i)
                snapshot->nodeIndex_[snapshot->nodes_[i].nodeId] = i;
        }
        if (!metrics.hasInteractions) return;
        hasInteractions = true;
        for (size_t i = first; i < end; ++i) {
            const auto& node = snapshot->nodes_[i];
            if (node.interaction.active() && !node.interaction.ownerId().empty())
                snapshot->interactionOwnerIndex_.emplace(node.interaction.ownerId(), node.nodeId);
        }
    });
#if defined(DEBUG) && DEBUG
    if (profile) profile->metrics.nodeLookupNanoseconds = lookupTimer.elapsedNanoseconds();
#endif
    const DiagnosticTimer regionTimer;
    if (hasInteractions) {
        snapshot->buildInteractionIndex();
    } else {
        auto& fragments = snapshot->fragments_;
        fragments.visitPotentialTargets([&](size_t i) {
            if (fragments[i].interactionTargetId != -1) fragments.edit(i).interactionTargetId = -1;
        });
    }
    snapshot->fragments_.freeze();
#if defined(DEBUG) && DEBUG
    if (profile) {
        profile->metrics.interactionRegionNanoseconds = regionTimer.elapsedNanoseconds();
        profile->metrics.interactionRegionCount = snapshot->interactionRegions_.size();
    }
    if (profile) profile->interactionIndexNanoseconds = indexTimer.elapsedNanoseconds();
#endif
    return snapshot;
}

bool RenderSnapshot::containsPoint(const FrameRect& rect, double x, double y) {
    return rect.width > 0.0 && rect.height > 0.0 && x >= rect.x && x <= rect.x + rect.width && y >= rect.y && y <= rect.y + rect.height;
}

bool RenderSnapshot::rangesOverlap(SourceRange left, SourceRange right) {
    return left.isValid() && right.isValid() && left.start < right.end && right.start < left.end;
}

const LayoutNodeRecord* RenderSnapshot::findNode(int id) const {
    if (nodeIndex_.empty())
        return id >= 0 && static_cast<size_t>(id) < nodes_.size() ? &nodes_[id] : nullptr;
    const auto it = nodeIndex_.find(id);
    return it == nodeIndex_.end() ? nullptr : &nodes_[it->second];
}

int RenderSnapshot::nearestInteractionAncestor(int nodeId) const {
    int current = nodeId;
    while (current >= 0) {
        const auto* node = findNode(current);
        if (!node) return -1;
        if (node->interaction.active()) return node->nodeId;
        current = node->parentNodeId;
    }
    return -1;
}

int RenderSnapshot::matchingInteractionTarget(const FrameRenderItem& fragment) const {
    const std::string& ownerId = fragment.interactionData().interactionOwnerId;
    if (!ownerId.empty()) {
        const auto owner = interactionOwnerIndex_.find(ownerId);
        if (owner != interactionOwnerIndex_.end()) return owner->second;
    }
    return nearestInteractionAncestor(fragment.nodeId);
}

EventTarget RenderSnapshot::eventTarget(int nodeId, const FrameRenderItem* fragment) const {
    const auto* found = findNode(nodeId);
    if (!found) return EventTarget();
    const auto& node = *found;
    if (!node.interaction.active()) return EventTarget();
    SourceRange sourceRange = node.interaction.sourceRange();
    if (!sourceRange.isValid()) sourceRange = node.sourceRange;
    std::string label;
    const auto storedLabel = targetLabels_.find(nodeId);
    if (storedLabel != targetLabels_.end()) label = storedLabel->second;
    if (label.empty() && fragment) label = !fragment->interactionData().accessibilityLabel.empty() ? fragment->interactionData().accessibilityLabel : fragment->textData().text;
    return EventTarget(node.nodeId, node.parentNodeId, node.interaction.role(), sourceRange, node.interaction.url(), std::move(label), node.interaction.taskMark());
}

EventPath RenderSnapshot::eventPath(int nodeId) const {
    std::vector<int> path;
    int current = nodeId;
    while (current >= 0) {
        const auto* node = findNode(current);
        if (!node) break;
        path.push_back(current);
        current = node->parentNodeId;
    }
    std::reverse(path.begin(), path.end());
    return EventPath(std::move(path));
}

void RenderSnapshot::buildTextScopes() {
    fragmentTextScopes_.resize(fragments_.size());
    int largestId = -1;
    for (const auto& item : fragments_) largestId = std::max(largestId, item.id);
    // Projection assigns monotonic IDs; coalescing can leave gaps. This lookup
    // is temporary and does not keep pointers into a mutable projection.
    std::vector<size_t> byId(static_cast<size_t>(largestId + 1), fragments_.size());
    for (size_t i = 0; i < fragments_.size(); ++i)
        if (fragments_[i].id >= 0) byId[fragments_[i].id] = i;
    for (size_t i = 0; i < fragments_.size(); ++i) {
        const auto& item = fragments_[i];
        auto& scope = fragmentTextScopes_[i];
        if (item.type == FrameTypeTableCell) scope.tableCellId = item.id;
        else if (item.parentId >= 0 && static_cast<size_t>(item.parentId) < byId.size()) {
            const size_t parent = byId[item.parentId];
            if (parent < i) scope.tableCellId = fragmentTextScopes_[parent].tableCellId;
        }
        if (!textgeometry::isSelectable(item)) continue;
        int ancestor = item.parentId;
        while (ancestor >= 0 && static_cast<size_t>(ancestor) < byId.size()) {
            const size_t parent = byId[ancestor];
            if (parent >= fragments_.size()) break;
            if (textgeometry::isSelectable(fragments_[parent])) fragmentTextScopes_[parent].selectableContainer = true;
            ancestor = fragments_[parent].parentId;
        }
    }
}

void RenderSnapshot::buildInteractionIndex() {
    interactionRegions_.clear();
    targetLabels_.clear();
    // Plain text has no activation regions; allocate only when one is emitted.
    for (size_t fragmentIndex = 0; fragmentIndex < fragments_.size(); ++fragmentIndex) {
        const int targetNodeId = matchingInteractionTarget(fragments_[fragmentIndex]);
        if (fragments_[fragmentIndex].interactionTargetId != targetNodeId)
            fragments_.edit(fragmentIndex).interactionTargetId = targetNodeId;
        if (targetNodeId < 0 || fragments_[fragmentIndex].rect.width <= 0.0 ||
            fragments_[fragmentIndex].rect.height <= 0.0) continue;
        const auto* targetNode = findNode(targetNodeId);
        if (!targetNode) continue;
        const auto& node = *targetNode;
        const InteractionSpec& interaction = node.interaction;
        const SourceRange sourceRange = interaction.sourceRange().isValid() ? interaction.sourceRange() : node.sourceRange;
        if (!interaction.active() || !sourceRange.isValid()) continue;
        const auto& data = fragments_[fragmentIndex].interactionData();
        const bool inherit = fragments_[fragmentIndex].role == HitRegionRoleNone;
        if (inherit || (data.interactionOwnerId.empty() && !interaction.ownerId().empty())) {
            auto& local = fragments_.edit(fragmentIndex);
            local.setInteractionData(data.interactionOwnerId.empty() ? interaction.ownerId() : data.interactionOwnerId,
                                        inherit ? interaction.url() : data.url, inherit ? interaction.taskMark() : data.taskMark,
                                        data.accessibilityLabel, data.imageResourceId);
            if (inherit) local.role = interaction.role();
        }
        const auto& fragment = fragments_[fragmentIndex];
        InteractionRegion region;
        region.targetNodeId = targetNodeId;
        region.rect = fragment.rect;
        region.sourceRange = fragment.sourceRange;
        region.paintOrder = fragment.paintOrder;
        region.fragmentIndex = fragmentIndex;
        interactionRegions_.push_back(region);

        const std::string& fragmentLabel = fragment.interactionData().accessibilityLabel.empty() ? fragment.textData().text : fragment.interactionData().accessibilityLabel;
        std::string& targetLabel = targetLabels_[targetNodeId];
        if (!fragmentLabel.empty()) targetLabel += fragmentLabel;
    }
    std::stable_sort(interactionRegions_.begin(), interactionRegions_.end(), [](const InteractionRegion& left, const InteractionRegion& right) {
        return left.paintOrder < right.paintOrder;
    });
}

const FrameRenderItem* RenderSnapshot::fragmentAt(double x, double y) const {
    for (size_t i = fragments_.size(); i > 0; --i) {
        const auto& item = fragments_[i - 1];
        if (containsPoint(item.rect, x, y)) return &item;
    }
    return nullptr;
}

HitTestResult RenderSnapshot::hitTest(double x, double y) const {
    HitTestResult result;
    if (const auto* item = fragmentAt(x, y)) {
        result.hit = true;
        result.raw = *item; // The full value API still owns its fragment after publication changes.
    }
    result.hasTarget = targetAt(x, y, result.target, result.path);
    return result;
}

bool RenderSnapshot::targetAt(double x, double y, EventTarget& target, EventPath& path) const {
    target = EventTarget();
    path = EventPath();
    for (auto region = interactionRegions_.rbegin(); region != interactionRegions_.rend(); ++region) {
        if (!containsPoint(region->rect, x, y)) continue;
        const FrameRenderItem* fragment = region->fragmentIndex < fragments_.size() ? &fragments_[region->fragmentIndex] : nullptr;
        target = eventTarget(region->targetNodeId, fragment);
        path = eventPath(region->targetNodeId);
        if (target.valid()) return true;
    }
    return false;
}

bool RenderSnapshot::targetForIdentifier(int targetIdentifier, EventTarget& target, EventPath& path) const {
    target = eventTarget(targetIdentifier);
    if (!target.valid()) return false;
    path = eventPath(targetIdentifier);
    return true;
}

SourceRange RenderSnapshot::sourceRangeAt(double x, double y) const {
    const auto* fragment = fragmentAt(x, y);
    return fragment ? fragment->sourceRange : SourceRange();
}

std::vector<FrameRenderItem> RenderSnapshot::fragmentsInSourceRange(SourceRange sourceRange) const {
    std::vector<FrameRenderItem> result;
    for (const FrameRenderItem& fragment : fragments_) {
        if (rangesOverlap(fragment.sourceRange, sourceRange)) result.push_back(fragment);
    }
    return result;
}

} // namespace md
