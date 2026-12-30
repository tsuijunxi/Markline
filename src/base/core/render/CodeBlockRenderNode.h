//
//  CodeBlockRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"
#include "LeafRenderNode.h"

namespace md {

class CodeLineRenderNode final : public LeafRenderNode {
public:
    CodeLineRenderNode() : LeafRenderNode({}, RenderNodeKind::Text) { setSemantic(RenderSemantic::CodeBlock); }
    // Called on a newly parsed line, after validating the enclosing layout inputs.
    bool retainMeasurement(const CodeLineRenderNode& previous);
    void setTextSourceRanges(std::vector<SourceRange> ranges) { textSourceRanges_ = std::move(ranges); }
    bool requiresTransactionLayout() const override { return true; }
    const ParagraphLayoutTransactionResult* paragraphTransaction() const override { return transactionResult_.get(); }
    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    std::vector<SourceRange> textSourceRanges_;
    std::shared_ptr<const ParagraphLayoutTransactionResult> transactionResult_;
};

class CodeBlockRenderNode final : public BlockRenderNode {
public:
    explicit CodeBlockRenderNode(const RenderNodeMetadata& metadata = {});

    void retainLineNumbers(const CodeBlockRenderNode& previous);
    void detachBlock() override;
    void sealLines();
    // Mutable build passes operate only on the unshared suffix.
    const ConstChildren::Tail& pendingLines() { return children_; }
    void setLanguage(std::string language) { language_ = std::move(language); }
    const std::string& language() const { return language_; }
    void setCodeText(std::string text) { codeText_ = std::make_shared<const std::string>(std::move(text)); }
    std::unique_ptr<RenderNode> cloneForReuse() const override;
    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    friend class CodeBlockSpecNode;
    const ConstChildren::Pages* linePages() const override { return pages_.empty() ? nullptr : &pages_; }
    ConstChildren lines() const { return children(); }
    ConstChildren::Pages pages_;
    // Byte boundary after the last full page, zero for a non-linear prefix.
    size_t sealedEnd_ = 0;
    FrameRenderItem makeLineNumberItem(size_t lineIndex, size_t digits, const LayoutContext& context,
                                       const FrameRenderItem* previous) const;
    void updateBlockContainer(const LayoutContext& context, double viewportWidth, double gutterWidth, double headerHeight);

    std::weak_ptr<const std::vector<FrameRenderItem>> priorPaint_;
    std::string language_;
    std::shared_ptr<const std::string> codeText_;
};

} // namespace md
