//
//  BlockContainerView.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@class BlockContainerView;
@protocol BlockContainerViewDelegate <NSObject>
- (void)blockContainerView:(BlockContainerView *)host didTapContentPoint:(CGPoint)point;
- (void)blockContainerViewDidScroll:(BlockContainerView *)host;
@optional
- (void)blockContainerViewWillBeginDragging:(BlockContainerView *)host;
- (void)blockContainerViewDidEndScrolling:(BlockContainerView *)host;
- (void)blockContainerViewDidRequestCodeCopy:(BlockContainerView *)host;
@end

/// Native container for a single Markdown block, including its scrolling content and fixed controls.
@interface BlockContainerView : UIView

@property (nonatomic, strong, readonly) UIScrollView *scrollView;
@property (nonatomic, strong, readonly) UIView *contentView;
@property (nonatomic, weak, nullable) id<BlockContainerViewDelegate> delegate;
@property (nonatomic) CGFloat pinnedLeadingWidth;
@property (nonatomic) CGFloat codeHeaderHeight;
@property (nonatomic, strong, readonly, nullable) UIView *pinnedContentView;
@property (nonatomic, strong, readonly) UIButton *codeCopyButton;

/// Refreshes only native renderers whose visible content region changed.
- (void)updateVisiblePaintRect;

- (void)configureWithContentSize:(CGSize)contentSize
                    viewportSize:(CGSize)viewportSize
       allowsHorizontalScrolling:(BOOL)allowsHorizontalScrolling
         allowsVerticalScrolling:(BOOL)allowsVerticalScrolling
                   contentOffset:(CGPoint)contentOffset;

- (void)setHostedContentView:(UIView *)contentView;
- (void)setPinnedContentView:(UIView *)contentView;
- (void)configureCodeHeaderWithLanguage:(NSString *)language showsLanguage:(BOOL)showsLanguage showsCopy:(BOOL)showsCopy background:(UIColor *)background foreground:(UIColor *)foreground;
- (CGPoint)documentPointForContentPoint:(CGPoint)point inView:(UIView *)view;
- (CGPoint)documentPointForVisiblePoint:(CGPoint)point inView:(UIView *)view;

@end

NS_ASSUME_NONNULL_END
