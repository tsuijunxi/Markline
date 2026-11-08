//
//  Color_Android.h
//  Markline
//
//  Created by tsuijunxi on 2023/04/04.
//
#ifndef Color_iOS_h
#define Color_iOS_h


#include "Color.h"

namespace md {

class Color_Android : public Color {
public:
    int argb;
    ~Color_Android();
    Color_Android(unsigned int argb);
    Color_Android(int r, int g, int b);
    bool equals(const Color& other) const noexcept override;
};

}

#endif /* Color_iOS_h */
