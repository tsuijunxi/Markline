//
//  ImageDownloaderDefault.mm
//  Markline
//
//  Created by tsuijunxi on 28/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "ImageDownloaderDefault.h"
#import "MarklineEngine.h"
#import <SDWebImage/UIImageView+WebCache.h>

@interface ImageDownloaderDefault ()

@end

@implementation ImageDownloaderDefault

- (void)cancelImageLoadForImageView:(UIImageView *)imageView {
    [imageView sd_cancelCurrentImageLoad];
}

+ (void)load {
    [MarklineEngine registerImageDownloader:[self new]];
}

- (void)imageView:(UIImageView *_Nullable)imageView
  setImageWithUrl:(NSString * _Nonnull )urlString
 placeholderImage:(UIImage *_Nullable)placeholderImage
         callback:(void (^_Nullable)(UIImage * _Nullable image, NSError * _Nullable error))callback {
    [imageView sd_setImageWithURL:[NSURL URLWithString:urlString] placeholderImage:nil completed:^(UIImage * _Nullable image, NSError * _Nullable error, SDImageCacheType cacheType, NSURL * _Nullable imageURL) {
        if (callback) {
            callback(image,error);
        }
    }];
}

@end
