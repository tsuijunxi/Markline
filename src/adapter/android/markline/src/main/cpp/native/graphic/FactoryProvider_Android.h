//
//  FactoryProvider_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef FactoryProvider_Android_h
#define FactoryProvider_Android_h

#include "FactoryProvider.h"

namespace md {
class FactoryProvider_Android : public FactoryProvider {
public:
    virtual std::shared_ptr<FontFactory> createFontFactory() override;

    virtual std::shared_ptr<GraphicsFactory> createGraphicsFactory() override;
};

}

#endif /* FactoryProvider_Android_h */
