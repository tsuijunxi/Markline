//
//  Font.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

namespace md {

class Font {
    
public:
    virtual ~Font() = default;

    static constexpr int PLAIN = 1;
    
    static constexpr int BOLD = 2;
    
    static constexpr int ITALIC = 4;
    
    virtual int getSize() = 0;
};
}
