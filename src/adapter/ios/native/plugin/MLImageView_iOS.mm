//
//  MLImageView_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 28/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MLImageView_iOS.h"
#include "ImageSyntaxNode_iOS.h"
#include "MarklineParam.h"
#include "SyntaxNode.h"
#include "ResourceSizeRegistry.h"

NSNotificationName const MarklineImageIntrinsicSizeDidChangeNotification = @"MarklineImageIntrinsicSizeDidChangeNotification";

typedef NS_ENUM(NSUInteger, ImageLoadState) { ImageLoadStateLoading, ImageLoadStateLoaded, ImageLoadStateFailed, ImageLoadStateCancelled };

@interface MLImageView_iOS ()
@property (nonatomic, strong) UIImageView *imageView;
@property (nonatomic, strong) UILabel *stateLabel;
@property (nonatomic, strong) UIActivityIndicatorView *activityIndicator;
@property (nonatomic, strong) UIButton *retryButton;
@property (nonatomic, assign) ImageLoadState loadState;
@property (nonatomic, assign) NSUInteger requestGeneration;
@property (nonatomic, strong) UIImageView *requestView;
@property (nonatomic, strong) id<ImageDownloaderDelegate> activeDownloader;
@property std::shared_ptr<md::MLImageData> imageData;
@property std::shared_ptr<md::MLBuildParam> buildParam;
@end

@implementation MLImageView_iOS {
    
}

- (NSString *)sourceURL { return [NSString stringWithUTF8String:_imageData->src.c_str()] ?: @""; }

- (void)notifyReadingStateChanged {
    if (self.window) UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
}

- (instancetype)initWithImageData:(const std::shared_ptr<md::MLImageData>&)imageData buildParam:(const std::shared_ptr<md::MLBuildParam>&)buildParam {
    return [self initWithImageData:imageData buildParam:buildParam deferLoading:NO];
}

- (instancetype)initWithImageData:(const std::shared_ptr<md::MLImageData>&)imageData buildParam:(const std::shared_ptr<md::MLBuildParam>&)buildParam deferLoading:(BOOL)deferLoading {
    if (!imageData) return nil;
    if (self = [super init]) {
        _imageData = imageData;
        _buildParam = buildParam;
        [self setupImageView];
        [self setupStateView];
        self.loadState = ImageLoadStateCancelled;
        if (!deferLoading) [self downloadImageData];
    }
    return self;
}

- (BOOL)canReuseForImageView:(MLImageView_iOS *)other {
    return other && _imageData->src == other.imageData->src && _imageData->alt == other.imageData->alt && _imageData->title == other.imageData->title;
}

- (void)layoutSubviews {
    [super layoutSubviews];
    self.imageView.frame = self.bounds;
    self.stateLabel.frame = CGRectMake(16, 12, MAX(0.0, self.bounds.size.width - 32), MAX(0.0, self.bounds.size.height - 24));
    self.activityIndicator.center = CGPointMake(CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds) - 18.0);
    self.retryButton.frame = CGRectMake(8, 4, MAX(0.0, self.bounds.size.width - 16), MAX(0.0, self.bounds.size.height - 8));
}

- (void)setupImageView {
    self.frame = CGRectMake(0, 0, MAX(_imageData->width, 0.f), MAX(_imageData->height, 0.f) );
    self.clipsToBounds = YES;
    self.layer.cornerRadius = 4.0;
    self.backgroundColor = [UIColor colorWithWhite:0.96 alpha:1.0];
    self.imageView = [[UIImageView alloc] initWithFrame:self.bounds];
    self.imageView.contentMode = UIViewContentModeScaleAspectFit;
    self.imageView.clipsToBounds = YES;
    [self addSubview:self.imageView];
}

- (void)setupStateView {
    const CGFloat fontSize = _buildParam ? MAX(12.0, _buildParam->fontSize * 0.9) : 13.0;
    self.stateLabel = [[UILabel alloc] initWithFrame:CGRectInset(self.bounds, 16.0, 12.0)];
    self.stateLabel.textAlignment = NSTextAlignmentCenter;
    self.stateLabel.numberOfLines = 2;
    self.stateLabel.font = [UIFont systemFontOfSize:fontSize];
    self.stateLabel.textColor = [UIColor colorWithWhite:0.45 alpha:1.0];
    self.stateLabel.text = [NSString stringWithUTF8String:_imageData->alt.c_str()];
    [self addSubview:self.stateLabel];

    self.activityIndicator = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleGray];
    [self.activityIndicator startAnimating];
    [self addSubview:self.activityIndicator];
    self.retryButton = [UIButton buttonWithType:UIButtonTypeSystem];
    self.retryButton.titleLabel.numberOfLines = 0;
    self.retryButton.titleLabel.textAlignment = NSTextAlignmentCenter;
    self.retryButton.titleLabel.font = self.stateLabel.font;
    NSString *alt = self.stateLabel.text;
    [self.retryButton setTitle:alt.length ? [alt stringByAppendingString:@"\nTap to retry"] : @"Image unavailable\nTap to retry" forState:UIControlStateNormal];
    self.retryButton.accessibilityLabel = alt.length ? [@"Retry image: " stringByAppendingString:alt] : @"Retry image";
    [self.retryButton addTarget:self action:@selector(tapAction) forControlEvents:UIControlEventTouchUpInside];
    self.retryButton.hidden = YES;
    [self addSubview:self.retryButton];
    self.userInteractionEnabled = YES;
}

- (void)loadImageFailed {
    [self.activityIndicator stopAnimating];
    self.loadState = ImageLoadStateFailed;
    self.stateLabel.hidden = YES;
    self.retryButton.hidden = NO;
    [self notifyReadingStateChanged];
}

- (void)loadImageSuccess:(UIImage *)image {
    [self.activityIndicator stopAnimating];
    self.loadState = ImageLoadStateLoaded;
    self.stateLabel.hidden = YES;
    self.retryButton.hidden = YES;
    self.imageView.image = image;
    self.backgroundColor = [UIColor clearColor];
    [self notifyReadingStateChanged];
    const BOOL changed = md::ResourceSizeRegistry::shared().publish(_imageData->src, {image.size.width, image.size.height, 0.0});
    if (changed) {
        NSString *resource = [NSString stringWithUTF8String:_imageData->src.c_str()] ?: @"";
        [NSNotificationCenter.defaultCenter postNotificationName:MarklineImageIntrinsicSizeDidChangeNotification object:resource];
    }
}

- (void)downloadImageData {
    const NSUInteger generation = ++self.requestGeneration;
    self.loadState = ImageLoadStateLoading;
    self.retryButton.hidden = YES;
    self.stateLabel.hidden = NO;
    [self.activityIndicator startAnimating];
    [self notifyReadingStateChanged];
    id<ImageDownloaderDelegate> downloader = MarklineParam.imageDownloaderDelegate;
    const std::string& urlString = _imageData->src;
    NSString *ocUrlString = [NSString stringWithCString:urlString.c_str() encoding:NSUTF8StringEncoding];
    if (!downloader || !ocUrlString.length) {
        [self loadImageFailed];
        return;
    }
    UIImageView *receiver = [[UIImageView alloc] initWithFrame:self.bounds];
    receiver.contentMode = self.imageView.contentMode;
    self.requestView = receiver;
    self.activeDownloader = downloader;
    __weak __typeof(self) wself = self;
    [downloader imageView:receiver setImageWithUrl:ocUrlString placeholderImage:nil callback:^(UIImage * _Nullable image, NSError * _Nullable error) {
        dispatch_async(dispatch_get_main_queue(), ^{
            __strong __typeof(wself) self = wself;
            if (!self || self.requestGeneration != generation || self.loadState != ImageLoadStateLoading) return;
            if (error || !image || image.size.width <= 0 || image.size.height <= 0) [self loadImageFailed];
            else [self loadImageSuccess:image];
        });
    }];
}

- (void)tapAction {
    if (self.loadState != ImageLoadStateFailed) return;
    [self cancelImageLoad];
    [self downloadImageData];
}

- (void)cancelImageLoad {
    ++self.requestGeneration;
    self.loadState = ImageLoadStateCancelled;
    self.imageView.image = nil;
    self.backgroundColor = [UIColor colorWithWhite:0.96 alpha:1.0];
    [self.activityIndicator stopAnimating];
    self.retryButton.hidden = YES;
    id<ImageDownloaderDelegate> downloader = self.activeDownloader;
    UIImageView *receiver = self.requestView;
    self.activeDownloader = nil;
    self.requestView = nil;
    if (receiver && [downloader respondsToSelector:@selector(cancelImageLoadForImageView:)]) [downloader cancelImageLoadForImageView:receiver];
}

- (void)prepareForDisplay {
    if (self.loadState == ImageLoadStateCancelled) [self downloadImageData];
}

- (void)didMoveToSuperview {
    [super didMoveToSuperview];
    if (!self.superview) [self cancelImageLoad];
    else [self prepareForDisplay];
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    if (!self.window) [self cancelImageLoad];
    else [self prepareForDisplay];
}

- (void)dealloc {
    if (_requestView && [_activeDownloader respondsToSelector:@selector(cancelImageLoadForImageView:)]) [_activeDownloader cancelImageLoadForImageView:_requestView];
}

@end
