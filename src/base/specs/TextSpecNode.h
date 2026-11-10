//
//  TextSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"
#include <string>
#include <cstdint>
#include <vector>



namespace md {

	class TextSpecNode : public SpecNode {

	private:
		const std::string str;
		int style;

	public:
        TextSpecNode(std::string str, int style = -1);

        std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
	};
}
