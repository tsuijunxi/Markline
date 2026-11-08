#include "EmptySpecNode.h"

namespace md {

	EmptySpecNode::EmptySpecNode() {
	}

		std::shared_ptr<EmptySpecNode> EmptySpecNode::get() {
			return std::make_shared<EmptySpecNode>();
		}
}
