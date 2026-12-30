//
//  View_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 27/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "View_iOS.h"
#import "MarklineCustomElementInternal.h"
#import <CoreFoundation/CoreFoundation.h>
#include <stdexcept>
#include "Color_iOS.h"

namespace md {

struct View_iOS::ReuseIdentity {
    uint64_t revision = 0;
    bool viewportFormula = false;
    __strong NSObject* provider;
    CustomElementRequest request;
    CustomElementLayoutContext context;
    ResourceSize size;
    FrameRect body;
};

void View_iOS::setReuseIdentity(NSObject* provider, const CustomElementRequest& request,
                                const CustomElementLayoutContext& context, ResourceSize size, FrameRect body,
                                uint64_t revision) {
    auto identity = std::make_shared<ReuseIdentity>();
    identity->revision = revision;
    identity->viewportFormula = request.key.kind == CustomElementKind::LaTeX &&
                                [provider isKindOfClass:MLViewportFormulaProvider.class];
    identity->provider = provider;
    identity->request = request;
    identity->context = context;
    identity->context.measureMarkdown = {};
    identity->size = size;
    identity->body = body;
    reuseIdentity_ = std::move(identity);
}

bool View_iOS::deferFormulaMount(CGRect viewport) const {
    if (!reuseIdentity_ || !reuseIdentity_->viewportFormula || CGRectIsEmpty(viewport)) return false;
    return !CGRectIntersectsRect(CGRectInset(viewport, 0, -64), CGRectMake(mX, mY, mWidth, mHeight + mDepth));
}

bool View_iOS::hasReuseIdentity() const { return bool(reuseIdentity_); }
UIView* View_iOS::mountedView() const { return mView; }

bool View_iOS::canReuse(const View_iOS& other) const {
    if (!reuseIdentity_ || !other.reuseIdentity_) return false;
    const auto& a = *reuseIdentity_;
    const auto& b = *other.reuseIdentity_;
    return a.revision == b.revision && a.provider == b.provider && a.request.key == b.request.key &&
           a.request.stableNodeId == b.request.stableNodeId && a.request.attributes == b.request.attributes &&
           a.request.body == b.request.body && a.request.structure == b.request.structure &&
           a.context.sameLayoutInputs(b.context) && a.size.width == b.size.width && a.size.height == b.size.height &&
           a.size.depth == b.size.depth && a.body.x == b.body.x && a.body.y == b.body.y &&
           a.body.width == b.body.width && a.body.height == b.body.height;
}

void View_iOS::adoptMountedView(const View_iOS& other) {
    if (mView || !other.mView) return;
    mView = (UIView*)CFRetain((__bridge CFTypeRef)other.mView);
}

std::shared_ptr<View_iOS> View_iOS::copyForMount() const {
    auto copy = std::make_shared<View_iOS>(mWidth, mHeight, mDepth, mRenderBlock, mAttr);
    copy->mX = mX;
    copy->mY = mY;
    copy->reuseIdentity_ = reuseIdentity_;
    return copy;
}

View_iOS::View_iOS(double w, double h, double d, ViewRenderBlock block, NSDictionary* attr) {
    mWidth = w;
    mHeight = h;
    mDepth = d;
    mRenderBlock = block;
    mAttr = attr;
}

View_iOS::~View_iOS() {
    if (!mView) return;
    UIView* view = mView;
    mView = nil;
    void (^releaseView)(void) = ^{
      CFRelease((__bridge CFTypeRef)view);
    };
    if (NSThread.isMainThread)
        releaseView();
    else
        dispatch_async(dispatch_get_main_queue(), releaseView);
}

void* View_iOS::getNativeView() {
    invokeRenderBlockIfNeeded();
    CGRect frame = CGRectMake(mX, mY, mWidth, mHeight + mDepth);
    mView.frame = frame;
    return (__bridge void*)mView;
}

void View_iOS::setX(double x) { mX = x; }

void View_iOS::setY(double y) { mY = y; }

void View_iOS::setSize(double width, double height, double depth) {
    mWidth = width;
    mHeight = height;
    mDepth = depth;
}

double View_iOS::getHeight() { return mHeight; }

double View_iOS::getWidth() { return mWidth; }

double View_iOS::getDepth() { return mDepth; }

void View_iOS::setForegroundColor(const std::shared_ptr<Color>& color) {
    // not support now
}

void View_iOS::setBackgroundColor(const std::shared_ptr<Color>& color) {
    invokeRenderBlockIfNeeded();
    std::shared_ptr<Color_iOS> colorI = std::static_pointer_cast<Color_iOS>(color);
    UIColor* nativeColor = [UIColor colorWithCGColor:colorI->_color];
    [mView setBackgroundColor:nativeColor];
}

void View_iOS::invokeRenderBlockIfNeeded() {
    NSCAssert(NSThread.isMainThread, @"Custom attachment views must be accessed on main");
    if (!mView) {
        UIView* view = nil;
        @try {
            view = mRenderBlock(mAttr, mWidth, mHeight, mDepth);
        } @catch (NSException* exception) {
            throw std::runtime_error(exception.reason.UTF8String ?: "CustomElement view factory failed");
        }
        if (!view) throw std::runtime_error("CustomElement view factory returned nil");
        mView = (UIView*)CFRetain((void*)view);
    }
}

}  // namespace md
