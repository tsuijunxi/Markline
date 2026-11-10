//
//  CustomNodeFactory.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace md {

class SyntaxNode;

using CustomNodeFactory = std::function<std::shared_ptr<SyntaxNode>(const std::string& name, const std::map<std::string, std::string>& attributes)>;

}
