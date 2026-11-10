//
//  MarklineMagnifierView.m
//  Markline
//
//  Created by tsuijunxi on 2026/7/27.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineMagnifierView.h"

@implementation MarklineMagnifierView

- (instancetype)initWithFrame:(CGRect)frame {
    if (self = [super initWithFrame:frame]) {
        self.backgroundColor = UIColor.clearColor;
        self.opaque = NO;
        self.userInteractionEnabled = NO;
        self.contentMode = UIViewContentModeRedraw;
    }
    return self;
}

- (void)drawRect:(CGRect)rect {
    (void)rect;
    UIImage *image = self.sourceImage;
    if (!image) return;

    CGContextRef context = UIGraphicsGetCurrentContext();
    if (!context) return;

    const CGRect bounds = CGRectInset(self.bounds, 2.0, 2.0);
    const CGFloat scale = 1.6;
    CGContextSaveGState(context);
    CGContextAddEllipseInRect(context, bounds);
    CGContextClip(context);
    CGContextSetFillColorWithColor(context, UIColor.whiteColor.CGColor);
    CGContextFillRect(context, bounds);
    CGContextTranslateCTM(context, CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds));
    CGContextScaleCTM(context, scale, scale);
    CGContextTranslateCTM(context, -self.contentPoint.x, -self.contentPoint.y);
    [image drawAtPoint:self.sourceOrigin];
    CGContextRestoreGState(context);

    CGContextSetLineWidth(context, 3.0);
    CGContextSetStrokeColorWithColor(context, UIColor.whiteColor.CGColor);
    CGContextStrokeEllipseInRect(context, bounds);
    CGContextSetLineWidth(context, 1.0);
    CGContextSetStrokeColorWithColor(context, [UIColor colorWithWhite:0.35 alpha:0.55].CGColor);
    CGContextStrokeEllipseInRect(context, CGRectInset(bounds, 1.5, 1.5));
}

@end
