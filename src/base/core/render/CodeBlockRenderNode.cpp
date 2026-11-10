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
std::unique_ptr<RenderNode> CodeLineRenderNode::clone() const {
    auto result = std::make_unique<CodeLineRenderNode>();
    result->textSourceRanges_ = textSourceRanges_;
    result->transactionResult_ = transactionResult_;
    cloneInto(*result);
    return result;
}

IntrinsicSize CodeLineRenderNode::measure(const MeasureContext& context) {
    transactionResult_.reset();
    const MeasureContext resolved = resolveEnvironment(context);
    if (!resolved.paragraphLayoutRuntime) throw TextMeasurementError("code-line-runtime-unavailable");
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
    request.wrapLines = RenderNodeLayoutSupport::style(resolved).wrapsCodeBlockLines;
    request.maxWidth = request.wrapLines ? std::max(1.0, resolved.constraints.maxWidth) : 1.0;
    request.tabWidth = resolved.codeCharWidth * 4.0;
    // Exact line inputs are cacheable even while their containing block is mutable.
    request.allowCacheReuse = true;
    transactionResult_ = resolved.paragraphLayoutRuntime->execute(std::move(request));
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

IntrinsicSize CodeBlockRenderNode::measure(const MeasureContext& context) {
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(context);
    if (style.codeBackgroundColor) setBackgroundColor(style.codeBackgroundColor);
    MeasureContext childContext = RenderNodeLayoutSupport::codeTextEnvironment(resolveEnvironment(context), style);
    childContext.fontName = "monospace";
    childContext.fontStyle = Font::PLAIN;
    childContext.codeCharWidth = InlineTextMeasurer(childContext).measureWidth(InlineItem::textRun("M"));
    const LayoutInsets& insets = style.codeContentInsets;
    const double lineHeight = RenderNodeLayoutSupport::lineHeight(childContext);
    const double gutterWidth = RenderNodeLayoutSupport::codeLineNumberGutterWidth(children_.size(), childContext, style);
    childContext.constraints.maxWidth = std::max(1.0, context.constraints.maxWidth - gutterWidth - insets.left - insets.right);
    intrinsicSize_ = {};
    if (children_.empty()) intrinsicSize_.height = lineHeight;
    for (const auto& child : children_) {
        const auto size = child->measure(childContext);
        intrinsicSize_.maxContentWidth = std::max(intrinsicSize_.maxContentWidth, size.maxContentWidth);
        intrinsicSize_.height += size.height;
    }
    if (!children_.empty()) intrinsicSize_.maxContentWidth += gutterWidth + insets.left + insets.right;
    intrinsicSize_.minContentWidth = intrinsicSize_.maxContentWidth;
    const double headerHeight = style.showsCodeBlockLanguage || style.showsCodeBlockCopyButton ? std::max(style.showsCodeBlockCopyButton ? 44.0 : 28.0, childContext.fontSize + 12.0) : 0.0;
    intrinsicSize_.height += insets.top + insets.bottom + headerHeight;
    const TextVerticalMetrics metrics = VerticalMetricsResolver::fallback(lineHeight);
    intrinsicSize_.ascent = headerHeight + insets.top + (children_.empty() ? metrics.baseline : children_.front()->intrinsicSize().ascent);
    intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
    return intrinsicSize_;
}

void CodeBlockRenderNode::layout(const LayoutContext& context) {
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(context);
    if (style.codeBackgroundColor) setBackgroundColor(style.codeBackgroundColor);
    LayoutContext childContext = RenderNodeLayoutSupport::codeTextEnvironment(resolveEnvironment(context), style);
    childContext.fontName = "monospace";
    childContext.fontStyle = Font::PLAIN;
    if (!children_.empty() && children_.front()->hasResolvedEnvironment()) childContext.codeCharWidth = children_.front()->resolvedEnvironment().codeCharWidth;
    const LayoutInsets& insets = style.codeContentInsets;
    const double gutterWidth = RenderNodeLayoutSupport::codeLineNumberGutterWidth(children_.size(), childContext, style);
    const size_t lineNumberDigits = RenderNodeLayoutSupport::decimalDigitCount(std::max<size_t>(1, children_.size()));
    const double viewportWidth = context.constraints.maxWidth > 0.0 ? context.constraints.maxWidth : intrinsicSize_.maxContentWidth;
    const double width = std::max(intrinsicSize_.maxContentWidth, viewportWidth);
    const double headerHeight = style.showsCodeBlockLanguage || style.showsCodeBlockCopyButton ? std::max(style.showsCodeBlockCopyButton ? 44.0 : 28.0, childContext.fontSize + 12.0) : 0.0;
    double y = headerHeight + insets.top;
    std::vector<FrameRenderItem> paintItems;
    paintItems.reserve(children_.size() + 1);
    for (size_t lineIndex = 0; lineIndex < children_.size(); ++lineIndex) {
        const auto& child = children_[lineIndex];
        const double childWidth = child->intrinsicSize().maxContentWidth;
        childContext.constraints = {childWidth, childWidth, 0.0, 0.0};
        child->layout(childContext);
        FrameRect childRect = child->rect();
        childRect.x = insets.left + gutterWidth;
        childRect.y = y;
        childRect.width = childWidth;
        child->setRect(childRect);
        if (style.showsCodeBlockLineNumbers) {
            const std::string number = std::to_string(lineIndex + 1);
            FrameRenderItem item;
            item.type = FrameTypeText;
            item.rect = {insets.left + static_cast<double>(lineNumberDigits - number.size()) * childContext.codeCharWidth, childRect.y, static_cast<double>(number.size()) * childContext.codeCharWidth, std::min(childRect.height, RenderNodeLayoutSupport::lineHeight(childContext))};
            item.baseline = childRect.y + child->baseline();
            item.lineIndex = static_cast<int>(lineIndex);
            item.text = number;
            item.styleToken = "code.block.line-number";
            item.semantic = RenderSemantic::CodeLineNumber;
            item.fontName = childContext.fontName;
            item.fontSize = childContext.fontSize;
            item.fontStyle = Font::PLAIN;
            item.foregroundRGBA = style.codeLineNumberRGBA;
            item.hasForegroundColor = true;
            item.sourceRange = sourceRange_;
            paintItems.push_back(std::move(item));
        }
        y += childRect.height;
    }
    rect_.width = width;
    rect_.height = y + insets.bottom;
    if (rect_.height <= insets.top + insets.bottom) rect_.height = 18.0 + insets.top + insets.bottom;
    baseline_ = intrinsicSize_.ascent;
    FrameRenderItem background;
    background.type = FrameTypeCode;
    background.rect = {0.0, 0.0, rect_.width, rect_.height};
    background.styleToken = "code.block";
    background.semantic = RenderSemantic::CodeBlock;
    background.sourceRange = sourceRange_;
    paintItems.insert(paintItems.begin(), std::move(background));
    setLocalRenderItems(std::move(paintItems));
    BlockContainerPlacement containerPlacement;
    containerPlacement.kind = BlockContainerKind::CodeBlock;
    containerPlacement.viewport = {0.0, 0.0, std::min(width, viewportWidth), rect_.height};
    containerPlacement.content = {0.0, 0.0, width, rect_.height};
    containerPlacement.rightToLeft = RenderNodeLayoutSupport::resolvesRightToLeft(*this, childContext);
    containerPlacement.pinnedLeadingWidth = style.showsCodeBlockLineNumbers ? std::min(viewportWidth, gutterWidth + insets.left) : 0.0;
    containerPlacement.headerHeight = headerHeight;
    containerPlacement.showsCodeLanguage = style.showsCodeBlockLanguage;
    containerPlacement.showsCodeCopyButton = style.showsCodeBlockCopyButton;
    containerPlacement.codeLanguage = language_;
    containerPlacement.codeText = codeText_;
    setBlockContainerPlacement(std::move(containerPlacement));
}

} // namespace md
