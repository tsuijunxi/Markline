//
//  EmptySpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "EmptySpecNode.h"

namespace md {

	EmptySpecNode::EmptySpecNode() {
	}

		std::shared_ptr<EmptySpecNode> EmptySpecNode::get() {
			return std::make_shared<EmptySpecNode>();
		}
}
