//
//  SyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef SyntaxNode_H
#define SyntaxNode_H

#include <memory>
#include <functional>
#include <map>
#include <string>
#include <stack>
#include <vector>
#include <utility>
#include <stdexcept>
#include <typeinfo>
#include "Constants.h"
#include "InteractionTypes.h"
#include "SyntaxNodeCode.h"


namespace md {
struct MLBuildParam;
class SpecNode;
enum class SyntaxNodeType {
    SyntaxNodeTypeBlock,
    SyntaxNodeTypeInline,
    SyntaxNodeTypeEmpty
};

class UnsupportedSyntaxNodeClone : public std::logic_error {
public:
    UnsupportedSyntaxNodeClone() : std::logic_error("SyntaxNode subclass must override cloneShallow without slicing") {}
};

class SyntaxNode : public std::enable_shared_from_this<SyntaxNode> {
public:
    SyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {});
    virtual ~SyntaxNode() = default;

    // Copies semantic state; each revision owns its nodes and mutable build parameters.
    std::shared_ptr<SyntaxNode> clone() const {
        return cloneWithBuildParam(nullptr);
    }

    std::shared_ptr<SyntaxNode> cloneWithBuildParam(const std::shared_ptr<MLBuildParam>& buildParam) const {
        auto node = cloneShell(buildParam);
        for (const auto& child : mChildren) {
            auto copy = child ? child->cloneWithBuildParam(buildParam) : nullptr;
            if (copy) copy->mParent = node;
            node->mChildren.push_back(std::move(copy));
        }
        return node;
    }

    // Fresh parser output is already exclusive; snapshot only its external configuration.
    void snapshotBuildParams(const std::shared_ptr<MLBuildParam>& buildParam) {
        snapshotBuildParam(buildParam);
        for (const auto& child : mChildren) if (child) child->snapshotBuildParams(buildParam);
    }
    
    void addChild(const std::shared_ptr<SyntaxNode>& child);
    void replaceChildren(std::vector<std::shared_ptr<SyntaxNode>> children);

    virtual std::string getRawContent();
    virtual std::shared_ptr<SpecNode> buildSpecNode();
    virtual SyntaxNodeType getNodeType();
    virtual void setParent(const std::shared_ptr<SyntaxNode>& parent);
    std::weak_ptr<SyntaxNode>& getParent();

    void setSourceRange(const SourceRange& sourceRange);
    SourceRange getSourceRange() const;
    void setTextSourceIsAtomic(bool atomic) { textSourceIsAtomic_ = atomic; }
    bool textSourceIsAtomic() const { return textSourceIsAtomic_; }
    void setStableNodeId(std::string stableNodeId);
    const std::string& stableNodeId() const;
    // Unchanged children at the same positions retain their existing identity paths.
    void finalizeSubtreeIdentity(const std::string& path = "0", size_t stableChildPrefix = 0);
    virtual void shiftSourceRanges(int offset);
    size_t subtreeNodeCount() const;
    virtual bool isCustomInline() const { return false; }
    virtual bool isCustomContainer() const { return false; }
    // Opaque business blocks explicitly supply their engine-owned Markdown body.
    virtual void prepareCustomContent(const std::string& body,
        const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) {}
    
    std::string& getName();
    const std::string& getName() const { return mName; }
    void setName(const std::string& name);
    
    void setBorthOrder(int borthOrder);
    int getBorthOrder();
    
    std::vector<std::shared_ptr<SyntaxNode>> mChildren;
    std::map<std::string, std::string> mAttributes;
    SourceRange mSourceRange;
    
    virtual NodeCode getNodeCode();
    
private:
    friend class StreamMarkdownDocument;
    std::shared_ptr<SyntaxNode> cloneShell(const std::shared_ptr<MLBuildParam>& buildParam) const {
        auto node = cloneShallow();
        const auto* clonedNode = node.get();
        if (!clonedNode || typeid(*clonedNode) != typeid(*this)) {
            throw UnsupportedSyntaxNodeClone();
        }
        node->mParent.reset();
        node->mChildren.clear();
        node->snapshotBuildParam(buildParam);
        node->mChildren.reserve(mChildren.size());
        return node;
    }

protected:
    virtual void snapshotBuildParam(const std::shared_ptr<MLBuildParam>&) {}
    // Derived nodes must preserve their concrete type and isolate mutable resources.
    virtual std::shared_ptr<SyntaxNode> cloneShallow() const {
        return std::make_shared<SyntaxNode>(*this);
    }
    std::shared_ptr<SpecNode> bindSpecNode(std::shared_ptr<SpecNode> element) const;
    std::weak_ptr<SyntaxNode> mParent;
    int mBorthOrder;
    std::string mName;
    std::string stableNodeId_;
    bool textSourceIsAtomic_ = false;
};

}
#endif /* SyntaxNode_H */
