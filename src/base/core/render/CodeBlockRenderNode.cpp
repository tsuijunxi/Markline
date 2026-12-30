//
//  CodeBlockRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CodeBlockRenderNode.h"

#include "RenderNodeLayoutSupport.h"
#include "ParagraphLayoutTransaction.h"
#include "ParagraphLayoutRuntime.h"
#include "InlineTextMeasurer.h"
#include "VerticalMetrics.h"
#include "Font.h"

#include <algorithm>
#include <cmath>

namespace md {
namespace {
double codeHeaderHeight(const MarkdownLayoutStyle& style, double fontSize) {
    if (!style.showsCodeBlockLanguage && !style.showsCodeBlockCopyButton) return 0.0;
    const double minimumHeight = style.showsCodeBlockCopyButton ? 44.0 : 28.0;
    return std::max(minimumHeight, fontSize + 12.0);
}
} // namespace

std::unique_ptr<RenderNode> CodeLineRenderNode::clone() const {
    auto result = std::make_unique<CodeLineRenderNode>();
    result->textSourceRanges_ = textSourceRanges_;
    result->transactionResult_ = transactionResult_;
    cloneInto(*result);
    return result;
}

bool CodeLineRenderNode::retainMeasurement(const CodeLineRenderNode& previous) {
    if (!previous.transactionResult_ || !sourceRange_.isValid() || sourceRange_.start != previous.sourceRange_.start ||
        sourceRange_.end != previous.sourceRange_.end || text_ != previous.text_ ||
        textSourceRanges_.size() != previous.textSourceRanges_.size() || textRuns_.size() != previous.textRuns_.size()) return false;
    for (size_t i = 0; i < textSourceRanges_.size(); ++i) {
        const auto& a = textSourceRanges_[i];
        const auto& b = previous.textSourceRanges_[i];
        if (a.start != b.start || a.end != b.end) return false;
    }
    // Outside confirmed pages, compare freshly computed runs. A multiline
    // token may change earlier paint even if the bytes on this line match.
    for (size_t i = 0; i < textRuns_.size(); ++i) {
        const auto& a = textRuns_[i];
        const auto& b = previous.textRuns_[i];
        if (a.startByte != b.startByte || a.endByte != b.endByte || a.codeTokenKind != b.codeTokenKind) return false;
    }
    transactionResult_ = previous.transactionResult_;
    intrinsicSize_ = previous.intrinsicSize_;
    setReusesCommittedLayout(true);
    return true;
}

IntrinsicSize CodeLineRenderNode::measure(const MeasureContext& context) {
    const MeasureContext resolved = resolveEnvironment(context);
    const auto& colors = RenderNodeLayoutSupport::style(resolved).codeTokenColors;
    for (auto& run : textRuns_) {
        const auto kind = static_cast<size_t>(run.codeTokenKind);
        run.foregroundRGBA = colors[kind < colors.size() ? kind : 0];
        run.hasForegroundColor = true;
    }
    if (!resolved.paragraphLayoutRuntime) throw TextMeasurementError("code-line-runtime-unavailable");
    const bool wrap = RenderNodeLayoutSupport::style(resolved).wrapsCodeBlockLines;
    const double width = wrap ? std::max(1.0, resolved.constraints.maxWidth) : 1.0;
    if (reusesCommittedLayout() && transactionResult_) {
        // Crossing a line-number digit boundary changes the gutter and can
        // reflow every line, even if the outer document width is unchanged.
        const auto& prior = transactionResult_->request;
        if (prior.maxWidth == width && prior.wrapLines == wrap && prior.tabWidth == resolved.codeCharWidth * 4.0 &&
            prior.fontFamily == resolved.fontName && prior.fontStyle == resolved.fontStyle &&
            prior.fontSize == std::max(1, static_cast<int>(std::lround(resolved.fontSize))) &&
            prior.lineHeight == RenderNodeLayoutSupport::lineHeight(resolved)) return intrinsicSize_;
        setReusesCommittedLayout(false);
    }
    transactionResult_.reset();
    ParagraphLayoutTransactionRequest request;
    request.transactionId = "code-line/" + (stableNodeId_.empty() ? std::to_string(sourceRange_.start) : stableNodeId_);
    request.items = InlineItemBuilder::fromText(text_, sourceRange_.isValid() ? sourceRange_.start : 0);
    if (request.items.empty()) request.items.push_back(InlineItem::glue(0.0, sourceRange_.isValid() ? sourceRange_ : SourceRange{0, 0}));
    size_t offset = 0;
    for (auto& item : request.items) {
        const size_t bytes = static_cast<size_t>(item.sourceRange.end - item.sourceRange.start);
        if (item.type == InlineItemType::HardBreak) item.text = text_.substr(offset, bytes);
        if (textSourceRanges_.size() == text_.size() && !item.text.empty()) {
            item.textSourceRanges.assign(textSourceRanges_.begin() + offset, textSourceRanges_.begin() + offset + item.text.size());
            item.sourceRange = item.sourceRangeForTextRange(0, item.text.size());
        }
        offset += bytes;
    }
    request.fontFamily = resolved.fontName;
    request.fontStyle = resolved.fontStyle;
    request.fontSize = std::max(1, static_cast<int>(std::lround(resolved.fontSize)));
    request.lineHeight = RenderNodeLayoutSupport::lineHeight(resolved);
    request.align = Align::Left;
    request.wrapLines = wrap;
    request.maxWidth = width;
    request.tabWidth = resolved.codeCharWidth * 4.0;
    // The stream already retains measured code lines in its committed tree.
    // Do not also cache every partial spelling of a line in the mutable suffix.
    // Standalone layout and the stable prefix keep the normal paragraph cache.
    if (resolved.reusableSourcePrefixEnd >= 0) {
        request.allowCacheReuse = sourceRange_.isValid() && sourceRange_.end <= resolved.reusableSourcePrefixEnd;
        request.cacheResult = request.allowCacheReuse;
    }
    transactionResult_ = resolved.paragraphLayoutRuntime->executeForProjection(std::move(request), sourceRange_);
    if (!transactionResult_ || !transactionResult_->ready()) {
        const std::string reason = transactionResult_ && !transactionResult_->issues.empty()
            ? transactionResult_->issues.front().message : "code-line-transaction-failed";
        throw TextMeasurementError(reason);
    }
    const auto& frame = transactionResult_->paragraphFrame;
    intrinsicSize_ = {frame.width, frame.width, frame.height, frame.lines.front().baseline, frame.height - frame.lines.front().baseline};
    return intrinsicSize_;
}

void CodeLineRenderNode::layout(const LayoutContext&) {
    rect_.width = intrinsicSize_.maxContentWidth;
    rect_.height = intrinsicSize_.height;
    baseline_ = intrinsicSize_.ascent;
}

CodeBlockRenderNode::CodeBlockRenderNode(const RenderNodeMetadata& metadata) : BlockRenderNode(RenderNodeKind::CodeBlock, metadata) {
    setSemantic(RenderSemantic::CodeBlock);
}

std::unique_ptr<RenderNode> CodeBlockRenderNode::clone() const {
    auto result = std::make_unique<CodeBlockRenderNode>();
    result->language_ = language_;
    result->codeText_ = codeText_;
    cloneInto(*result);
    return result;
}

std::unique_ptr<RenderNode> CodeBlockRenderNode::cloneForReuse() const {
    auto result = std::make_unique<CodeBlockRenderNode>();
    result->language_ = language_;
    result->codeText_ = codeText_;
    result->sealedEnd_ = sealedEnd_;
    if (hasFrozenBlock()) result->pages_ = pages_;
    cloneInto(*result, true);
    return result;
}

void CodeBlockRenderNode::detachBlock() {
    RenderNode::detachBlock();
    if (pages_.empty()) return;
    ConstChildren::Tail copy;
    copy.reserve(lines().size());
    for (const auto& page : pages_)
        for (const auto& line : page->lines_) copy.push_back(line->clone());
    for (auto& child : children_) copy.push_back(std::move(child));
    pages_.clear();
    children_ = std::move(copy);
    sealedEnd_ = 0;
}

void CodeBlockRenderNode::sealLines() {
    if (!sealedEnd_ || children_.empty()) return;
    // Keep the mutable final line out of the reusable prefix. Pages line up
    // exactly with fragment groups, even after a partially filled tail grows.
    const size_t count = (children_.size() - 1) / CodeLinePage::capacity;
    if (!count) return;
    pages_.reserve(pages_.size() + count);
    for (size_t p = 0; p < count; ++p) {
        auto page = std::make_shared<CodeLinePage>();
        if (!pages_.empty()) {
            page->heightThroughPage_ = pages_.back()->heightThroughPage_;
            page->widthThroughPage_ = pages_.back()->widthThroughPage_;
        }
        for (size_t i = 0; i < CodeLinePage::capacity; ++i) {
            page->lines_[i] = std::move(children_[p * CodeLinePage::capacity + i]);
            const auto& size = page->lines_[i]->intrinsicSize();
            page->heightThroughPage_ += size.height;
            page->widthThroughPage_ = std::max(page->widthThroughPage_, size.maxContentWidth);
        }
        pages_.push_back(std::move(page));
    }
    children_.erase(children_.begin(), children_.begin() + count * CodeLinePage::capacity);
}

IntrinsicSize CodeBlockRenderNode::measure(const MeasureContext& context) {
    if (hasFrozenBlock()) detachBlock();
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(context);
    if (style.codeBackgroundColor) setBackgroundColor(style.codeBackgroundColor);
    MeasureContext childContext = RenderNodeLayoutSupport::codeTextEnvironment(resolveEnvironment(context), style);
    childContext.codeCharWidth = InlineTextMeasurer(childContext).measureWidth(InlineItem::textRun("M"));
    const LayoutInsets& insets = style.codeContentInsets;
    const double lineHeight = RenderNodeLayoutSupport::lineHeight(childContext);
    const double gutterWidth = RenderNodeLayoutSupport::codeLineNumberGutterWidth(lines().size(), childContext, style);
    childContext.constraints.maxWidth = std::max(1.0, context.constraints.maxWidth - gutterWidth - insets.left - insets.right);
    intrinsicSize_ = {};
    if (lines().empty()) intrinsicSize_.height = lineHeight;
    if (!pages_.empty()) {
        intrinsicSize_.height = pages_.back()->heightThroughPage_;
        intrinsicSize_.maxContentWidth = pages_.back()->widthThroughPage_;
    }
    for (const auto& child : children_) {
        const auto size = child->measure(childContext);
        intrinsicSize_.maxContentWidth = std::max(intrinsicSize_.maxContentWidth, size.maxContentWidth);
        intrinsicSize_.height += size.height;
    }
    if (!lines().empty()) intrinsicSize_.maxContentWidth += gutterWidth + insets.left + insets.right;
    intrinsicSize_.minContentWidth = intrinsicSize_.maxContentWidth;
    const double headerHeight = codeHeaderHeight(style, childContext.fontSize);
    intrinsicSize_.height += insets.top + insets.bottom + headerHeight;
    const TextVerticalMetrics metrics = VerticalMetricsResolver::fallback(lineHeight);
    intrinsicSize_.ascent = headerHeight + insets.top + (lines().empty() ? metrics.baseline : lines().front()->intrinsicSize().ascent);
    intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
    return intrinsicSize_;
}

// Borrow the published paint only during layout. Nothing in the new
// publication keeps the preceding block or its children alive.
void CodeBlockRenderNode::retainLineNumbers(const CodeBlockRenderNode& previous) {
    priorPaint_ = previous.frozenPaint();
}

void CodeBlockRenderNode::layout(const LayoutContext& context) {
    if (hasFrozenBlock()) detachBlock();
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(context);
    if (style.codeBackgroundColor) setBackgroundColor(style.codeBackgroundColor);
    LayoutContext childContext = RenderNodeLayoutSupport::codeTextEnvironment(resolveEnvironment(context), style);
    if (!lines().empty() && lines().front()->hasResolvedEnvironment()) {
        childContext.codeCharWidth = lines().front()->resolvedEnvironment().codeCharWidth;
    }
    const LayoutInsets& insets = style.codeContentInsets;
    const double gutterWidth = RenderNodeLayoutSupport::codeLineNumberGutterWidth(lines().size(), childContext, style);
    const size_t lineNumberDigits = RenderNodeLayoutSupport::decimalDigitCount(std::max<size_t>(1, lines().size()));
    const double viewportWidth = context.constraints.maxWidth > 0.0
        ? context.constraints.maxWidth : intrinsicSize_.maxContentWidth;
    const double headerHeight = codeHeaderHeight(style, childContext.fontSize);

    // Reserve the first paint item for the background, avoiding a later insertion.
    std::vector<FrameRenderItem> paintItems;
    const auto current = lines();
    const auto prior = priorPaint_.lock();
    priorPaint_.reset();
    const auto numberAt = [&](size_t i) -> const FrameRenderItem* {
        if (!prior || i + 1 >= prior->size()) return nullptr;
        const auto& item = (*prior)[i + 1];
        return item.semantic == RenderSemantic::CodeLineNumber && item.lineIndex == static_cast<int>(i) &&
            item.textData().fontName == childContext.fontName && item.textData().fontSize == childContext.fontSize
            ? &item : nullptr;
    };
    paintItems.reserve(style.showsCodeBlockLineNumbers ? current.size() + 1 : 1);
    paintItems.emplace_back();
    double y = headerHeight + insets.top;
    if (style.showsCodeBlockLineNumbers) {
        for (size_t i = 0; i < current.prefix(); ++i) {
            // A sealed page has identical layout inputs and gutter width.
            // Only the extent of the containing fence can have grown.
            if (const auto* old = numberAt(i)) {
                paintItems.push_back(*old);
                paintItems.back().sourceRange = sourceRange_;
            } else {
                paintItems.push_back(makeLineNumberItem(i, lineNumberDigits, childContext, nullptr));
            }
        }
    }
    if (current.prefix()) {
        const auto& last = current[current.prefix() - 1]->rect();
        y = last.y + last.height;
    }
    for (size_t lineIndex = current.prefix(); lineIndex < current.size(); ++lineIndex) {
        const auto& child = children_[lineIndex - current.prefix()];
        const double childWidth = child->intrinsicSize().maxContentWidth;
        childContext.constraints = {childWidth, childWidth, 0.0, 0.0};
        child->layout(childContext);
        FrameRect childRect = child->rect();
        childRect.x = insets.left + gutterWidth;
        childRect.y = y;
        childRect.width = childWidth;
        child->setRect(childRect);
        if (style.showsCodeBlockLineNumbers) {
            paintItems.push_back(makeLineNumberItem(lineIndex, lineNumberDigits, childContext, numberAt(lineIndex)));
        }
        y += childRect.height;
    }
    rect_.width = std::max(intrinsicSize_.maxContentWidth, viewportWidth);
    rect_.height = y + insets.bottom;
    if (rect_.height <= insets.top + insets.bottom) rect_.height = 18.0 + insets.top + insets.bottom;
    baseline_ = intrinsicSize_.ascent;

    FrameRenderItem& background = paintItems.front();
    background.type = FrameTypeCode;
    background.rect = {0.0, 0.0, rect_.width, rect_.height};
#if defined(DEBUG) && DEBUG
    background.styleToken = "code.block";
#endif
    background.semantic = RenderSemantic::CodeBlock;
    background.sourceRange = sourceRange_;
    localRenderItems_ = std::move(paintItems);
    updateBlockContainer(childContext, viewportWidth, gutterWidth, headerHeight);
}

FrameRenderItem CodeBlockRenderNode::makeLineNumberItem(size_t lineIndex, size_t digits, const LayoutContext& context,
                                                         const FrameRenderItem* previous) const {
    const RenderNode& line = *lines()[lineIndex];
    const auto& style = RenderNodeLayoutSupport::style(context);
    const auto& insets = style.codeContentInsets;
    FrameRenderItem item;
    if (previous) {
        item.shareTextData(*previous);
    } else {
        auto& textPaint = item.editTextData();
        textPaint.text = std::to_string(lineIndex + 1);
        textPaint.fontName = context.fontName;
        textPaint.fontSize = context.fontSize;
        textPaint.fontStyle = Font::PLAIN;
    }
    const auto& number = item.textData().text;
    item.type = FrameTypeText;
    const double numberWidth = static_cast<double>(number.size()) * context.codeCharWidth;
    const double numberX = insets.left + static_cast<double>(digits - number.size()) * context.codeCharWidth;
    item.rect = {numberX, line.rect().y, numberWidth,
                 std::min(line.rect().height, RenderNodeLayoutSupport::lineHeight(context))};
    item.baseline = line.rect().y + line.baseline();
    item.lineIndex = static_cast<int>(lineIndex);
#if defined(DEBUG) && DEBUG
    item.styleToken = "code.block.line-number";
#endif
    item.semantic = RenderSemantic::CodeLineNumber;
    item.foregroundRGBA = style.codeLineNumberRGBA;
    item.hasForegroundColor = true;
    item.sourceRange = sourceRange_;
    return item;
}

void CodeBlockRenderNode::updateBlockContainer(const LayoutContext& context, double viewportWidth,
                                             double gutterWidth, double headerHeight) {
    const auto& style = RenderNodeLayoutSupport::style(context);
    const auto& insets = style.codeContentInsets;
    BlockContainerPlacement containerPlacement;
    containerPlacement.kind = BlockContainerKind::CodeBlock;
    containerPlacement.viewport = {0.0, 0.0, std::min(rect_.width, viewportWidth), rect_.height};
    containerPlacement.content = {0.0, 0.0, rect_.width, rect_.height};
    containerPlacement.rightToLeft = RenderNodeLayoutSupport::resolvesRightToLeft(*this, context);
    containerPlacement.pinnedLeadingWidth = style.showsCodeBlockLineNumbers ? std::min(viewportWidth, gutterWidth + insets.left) : 0.0;
    containerPlacement.headerHeight = headerHeight;
    containerPlacement.showsCodeLanguage = style.showsCodeBlockLanguage;
    containerPlacement.showsCodeCopyButton = style.showsCodeBlockCopyButton;
    containerPlacement.codeLanguage = language_;
    containerPlacement.codeTextStorage = codeText_;
    setBlockContainerPlacement(std::move(containerPlacement));
}

} // namespace md
