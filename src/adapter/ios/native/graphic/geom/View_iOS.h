//
//  View_iOS.h
//  Markline
//
//  Created by tsuijunxi on 27/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef View_iOS_H
#define View_iOS_H

#include "CustomElement.h"
#include "View.h"

typedef UIView* _Nonnull (^ViewRenderBlock)(NSDictionary* _Nonnull attr, double width, double height, double depth);

namespace md {
class View_iOS : public View {
   public:
    View_iOS(double width, double height, double depth, ViewRenderBlock _Nonnull block, NSDictionary* _Nonnull attr);

    ~View_iOS();

    virtual void* _Nonnull getNativeView() override;

    void setReuseIdentity(NSObject* _Nonnull provider, const CustomElementRequest& request,
                          const CustomElementLayoutContext& context, ResourceSize size, FrameRect markdownRect,
                          uint64_t revision);
    bool canReuse(const View_iOS& other) const;
    bool hasReuseIdentity() const;
    bool deferFormulaMount(CGRect viewport) const;
    UIView* _Nullable mountedView() const;
    void adoptMountedView(const View_iOS& other);
    std::shared_ptr<View_iOS> copyForMount() const;

    virtual void setX(double x) override;

    virtual void setY(double y) override;
    void setSize(double width, double height, double depth) override;

    virtual double getWidth() override;

    virtual double getHeight() override;

    virtual double getDepth() override;

    virtual void setForegroundColor(const std::shared_ptr<Color>& color) override;

    virtual void setBackgroundColor(const std::shared_ptr<Color>& color) override;

   private:
    struct ReuseIdentity;
    std::shared_ptr<const ReuseIdentity> reuseIdentity_;
    double mX = 0, mY = 0;
    void invokeRenderBlockIfNeeded();
    UIView* _Nullable mView = nil;
    ViewRenderBlock _Nonnull mRenderBlock;
    double mWidth;
    double mHeight;
    double mDepth;
    NSDictionary* _Nonnull mAttr;
};

}  // namespace md

#endif /* View_iOS_H */
