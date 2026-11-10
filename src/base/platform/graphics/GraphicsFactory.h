//
//  GraphicsFactory.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <memory>


namespace md { class Color; }


namespace md {


class GraphicsFactory  {
public:
    virtual ~GraphicsFactory() = default;

    static constexpr int CURSOR_RED = 76;
    static constexpr int CURSOR_GREEN = 66;
    static constexpr int CURSOR_BLUE = 161;
    
    virtual std::shared_ptr<Color> createColor(int red, int green, int blue) = 0;
    
    virtual std::shared_ptr<Color> createColor(int rgb);
    
    virtual std::shared_ptr<Color> createColor(double r, double g, double b);
    
    virtual std::shared_ptr<Color> createColor(int r, int g, int b, int alpha) = 0;
    
    virtual std::shared_ptr<Color> createColor(double r, double g, double b, double a);
    
    virtual std::shared_ptr<Color> createColor(int rgba, bool hasAlpha);
    
};
}
