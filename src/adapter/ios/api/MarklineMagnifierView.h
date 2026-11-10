//
//  MarklineMagnifierView.h
//  Markline
//
//  Created by tsuijunxi on 2026/7/27.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@protocol MarklineMagnifierViewDelegate <NSObject>
- (nullable UIImage *)currentViewImageForMagnifier;
@optional
- (nullable UIImage *)imageForMagnifierInRect:(CGRect)rect;
@end

@interface MarklineMagnifierView : UIView

@property (nonatomic, strong, nullable) UIImage *sourceImage;
@property (nonatomic, assign) CGPoint contentPoint;
@property (nonatomic, assign) CGPoint sourceOrigin;

@end

NS_ASSUME_NONNULL_END
