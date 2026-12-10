//
//  View_iOS.h
//  Markline
//
//  Created by tsuijunxi on 27/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef View_iOS_H
#define View_iOS_H

#include "View.h"

typedef UIView *_Nonnull(^ViewRenderBlock)(NSDictionary * _Nonnull attr, double width, double height, double depth);
typedef void (^ViewLayoutBlock)(NSDictionary * _Nonnull attr, double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth);

namespace md {
class View_iOS : public View {
public:

    View_iOS(double width, double height, double depth, ViewRenderBlock _Nonnull block, NSDictionary * _Nonnull attr);
    
    ~View_iOS();
    
    virtual void* _Nonnull getNativeView() override;
    
    virtual void setX(double x) override;
    
    virtual void setY(double y) override;
    void setSize(double width, double height, double depth) override;
    
    virtual double getWidth() override;
    
    virtual double getHeight() override;
    
    virtual double getDepth() override;
    
    virtual void setForegroundColor(const std::shared_ptr<Color>& color) override;
    
    virtual void setBackgroundColor(const std::shared_ptr<Color>& color) override;
    
private:
    void invokeRenderBlockIfNeeded();
    UIView * _Nullable mView = nil;
    ViewRenderBlock _Nonnull mRenderBlock;
    double mWidth;
    double mHeight;
    double mDepth;
    NSDictionary * _Nonnull mAttr;
};

}

#endif /* View_iOS_H */
