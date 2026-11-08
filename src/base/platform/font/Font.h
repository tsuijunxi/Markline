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
