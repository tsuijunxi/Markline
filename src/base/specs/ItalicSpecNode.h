#pragma once

#include "SpecNode.h"
#include <memory>


namespace md { class SpecNode; }



namespace md {

	class ItalicSpecNode : public SpecNode {

	private:
		std::shared_ptr<SpecNode> base;

	public:
		ItalicSpecNode(const std::shared_ptr<SpecNode>& base);

		std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
	};
}
