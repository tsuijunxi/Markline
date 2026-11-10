//
//  FactoryProvider_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef FactoryProvider_iOS_h
#define FactoryProvider_iOS_h

#include "FactoryProvider.h"

namespace md {
class FactoryProvider_iOS : public FactoryProvider {
public:
    virtual std::shared_ptr<FontFactory> createFontFactory() override;

    virtual std::shared_ptr<GraphicsFactory> createGraphicsFactory() override;
};

}

#endif /* FactoryProvider_iOS_h */
