//
//  View_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 27/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "View_iOS.h"
#include "Color_iOS.h"
#import <CoreFoundation/CoreFoundation.h>

namespace md {

View_iOS::View_iOS(double w, double h, double d, ViewRenderBlock block, NSDictionary *attr) {
    mWidth = w;
    mHeight = h;
    mDepth = d;
    mRenderBlock = block;
    mAttr = attr;
}

View_iOS::~View_iOS() {
    if (!mView) return;
    CFRelease((void *)mView);
    mView = NULL;
}

void* View_iOS::getNativeView() {
    invokeRenderBlockIfNeeded();
    CGRect frame = mView.frame;
    frame.size = CGSizeMake(mWidth, mHeight + mDepth);
    mView.frame = frame;
    return (__bridge void *)mView;
}

void View_iOS::setX(double x) {
    invokeRenderBlockIfNeeded();
    CGRect frame = mView.frame;
    frame.origin.x = x;
    mView.frame = frame;
}

void View_iOS::setY(double y) {
    invokeRenderBlockIfNeeded();
    CGRect frame = mView.frame;
    frame.origin.y = y;
    mView.frame = frame;
}


void View_iOS::setSize(double width, double height, double depth) {
    mWidth = width;
    mHeight = height;
    mDepth = depth;
}

double View_iOS::getHeight() {
    return mHeight;
}

double View_iOS::getWidth() {
    return mWidth;
}

double View_iOS::getDepth() {
    return mDepth;
}

void View_iOS::setForegroundColor(const std::shared_ptr<Color>& color) {
    // not support now
}


void View_iOS::setBackgroundColor(const std::shared_ptr<Color>& color) {
    invokeRenderBlockIfNeeded();
    std::shared_ptr<Color_iOS> colorI = std::static_pointer_cast<Color_iOS>(color);
    UIColor *nativeColor = [UIColor colorWithCGColor:colorI->_color];
    [mView setBackgroundColor:nativeColor];
}


void View_iOS::invokeRenderBlockIfNeeded() {
    NSCAssert(NSThread.isMainThread, @"Custom attachment views must be accessed on main");
    if (!mView){
        UIView *view = mRenderBlock(mAttr, mWidth, mHeight, mDepth);
        mView = (UIView *)CFRetain((void *)view);
    }
}

} // namespace md
