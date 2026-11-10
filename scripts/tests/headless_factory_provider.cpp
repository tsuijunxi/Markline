//
//  headless_factory_provider.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FactoryProvider.h"

#include <stdexcept>

// Parser/AST tests link semantic nodes but must never invoke platform rendering.
namespace md {
std::shared_ptr<FactoryProvider> FactoryProvider::getInstance() {
    throw std::logic_error("source mapping tests must not invoke platform rendering");
}
}
