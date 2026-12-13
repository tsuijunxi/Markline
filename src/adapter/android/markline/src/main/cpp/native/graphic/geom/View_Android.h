//
//  View_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "View.h"
#include <jni.h>

namespace md {
class View_Android : public View {
public:
    View_Android(double width, double height, double depth, jobject view);

    ~View_Android() override;

    void* getNativeView() override;

    void setX(double x) override;

    void setY(double y) override;
    void setSize(double width, double height, double depth) override;

    void setContentRect(double x, double y, double width, double height);

    double getWidth() override;

    double getHeight() override;

    double getDepth() override;

    void setForegroundColor(const std::shared_ptr<Color>& color) override;

    void setBackgroundColor(const std::shared_ptr<Color>& color) override;

private:
    jobject view_ = nullptr;
    jmethodID setLayoutSize_ = nullptr;
    jmethodID setContentRect_ = nullptr;
    double width_ = 0.0;
    double height_ = 0.0;
    double depth_ = 0.0;
};
} // namespace md
