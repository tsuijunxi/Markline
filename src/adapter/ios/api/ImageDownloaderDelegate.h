//
//  ImageDownloaderDelegate.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

@protocol ImageDownloaderDelegate <NSObject>

/// The image view is a request-local receiver, not the mounted document view.
/// Complete once; callbacks may arrive on any thread. Markline adopts current results on main.
- (void)imageView:(UIImageView *_Nullable)imageView
  setImageWithUrl:(NSString * _Nonnull )urlString
 placeholderImage:(UIImage *_Nullable)placeholderImage
         callback:(void (^_Nullable)(UIImage * _Nullable image, NSError * _Nullable error))callback;

@optional
/// Cancel/clear work for this exact receiver. Late callbacks are still ignored by Markline.
- (void)cancelImageLoadForImageView:(UIImageView *_Nonnull)imageView;

@end
