//
//  EmptySpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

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
