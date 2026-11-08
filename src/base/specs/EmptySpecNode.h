#pragma once

#include "SpecNode.h"
#include <memory>


namespace md { class SpecNode; }

namespace md {
	class EmptySpecNode : public SpecNode {

	public:
		EmptySpecNode();

		static std::shared_ptr<EmptySpecNode> get();
	};
}
