//
//  FactoryProvider.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <memory>
#include "FontFactory.h"
#include "GraphicsFactory.h"

namespace md {

class FactoryProvider {
    
private:
    std::shared_ptr<FontFactory> fontFactory;
    std::shared_ptr<GraphicsFactory> graphicsFactory;
    
protected:
    virtual std::shared_ptr<FontFactory> createFontFactory() = 0;
    
    virtual std::shared_ptr<GraphicsFactory> createGraphicsFactory() = 0;
    
    FactoryProvider();
    
public:
    virtual ~FactoryProvider() = default;

    virtual std::shared_ptr<FontFactory> getFontFactory();
    
    virtual std::shared_ptr<GraphicsFactory> getGraphicsFactory();
    
    static std::shared_ptr<FactoryProvider> getInstance();
};
}
