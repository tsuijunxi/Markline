//
//  MLImageView_iOS.h
//  Markline
//
//  Created by tsuijunxi on 28/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>
#include "ImageSyntaxNode.h"
#include "SyntaxNode.h"

NS_ASSUME_NONNULL_BEGIN

FOUNDATION_EXPORT NSNotificationName const MarklineImageIntrinsicSizeDidChangeNotification;

@interface MLImageView_iOS : UIView
@property (nonatomic, strong, readonly) UIButton *retryButton;
@property (nonatomic, copy, readonly) NSString *sourceURL;

- (instancetype)initWithImageData:(const std::shared_ptr<md::MLImageData>&)imageData buildParam:(const std::shared_ptr<md::MLBuildParam>&)param;
- (instancetype)initWithImageData:(const std::shared_ptr<md::MLImageData>&)imageData buildParam:(const std::shared_ptr<md::MLBuildParam>&)param deferLoading:(BOOL)deferLoading;
- (BOOL)canReuseForImageView:(MLImageView_iOS *)other;
- (void)cancelImageLoad;
- (void)prepareForDisplay;

@end

NS_ASSUME_NONNULL_END
