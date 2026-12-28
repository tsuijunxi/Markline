//
//  ParagraphRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"
#include "InlineItem.h"

#include <memory>
#include <vector>

namespace md {

struct ParagraphLayoutTransactionResult;
struct ParagraphFragmentProjection;

class ParagraphRenderNode final : public BlockRenderNode {
public:
    explicit ParagraphRenderNode(bool paragraphSpacing = false, const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::Paragraph, metadata), paragraphSpacing_(paragraphSpacing) {}

    ParagraphRenderNode(std::vector<InlineItem> items, bool paragraphSpacing, const RenderNodeMetadata& metadata = {})
        : ParagraphRenderNode(paragraphSpacing, metadata) { setInlineItems(std::move(items)); }

    void setInlineItems(std::vector<InlineItem> items);
    // Borrowed storage; do not retain this reference across setInlineItems().
    const std::vector<InlineItem>& inlineItems() const {
        static const std::vector<InlineItem> empty;
        return inlineItems_ ? *inlineItems_ : empty;
    }
    bool hasParagraphSpacing() const { return paragraphSpacing_; }
    bool requiresTransactionLayout() const override;
    const ParagraphLayoutTransactionResult* paragraphTransaction() const override { return transactionResult_.get(); }
    RenderNode* inlineAttachment(const std::string& stableNodeId);
    const RenderNode* inlineAttachment(const std::string& stableNodeId) const;
    bool usesTransactionLayout() const { return static_cast<bool>(transactionResult_); }
    const std::shared_ptr<const ParagraphLayoutTransactionResult>& transactionResult() const { return transactionResult_; }
    // Called only while the tree is privately owned, before RenderTree publishes it.
    bool retainTableMeasurement(const ParagraphRenderNode& previous);
    bool prepareFragmentProjection(double x, double y, bool allowReuse);
    const std::shared_ptr<const ParagraphFragmentProjection>& fragmentProjection() const { return fragmentProjection_; }
    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;
    double trailingSpacing(const LayoutEnvironment& environment) const;

private:
    bool paragraphSpacing_ = false;
    // Setters replace the complete immutable input; clones can share it safely.
    std::shared_ptr<const std::vector<InlineItem>> inlineItems_;
    std::shared_ptr<const ParagraphLayoutTransactionResult> transactionResult_;
    std::shared_ptr<const ParagraphFragmentProjection> fragmentProjection_;
    std::shared_ptr<const MarkdownLayoutStyle> projectionStyle_;
    double projectionX_ = 0.0;
    double projectionY_ = 0.0;
};

} // namespace md
