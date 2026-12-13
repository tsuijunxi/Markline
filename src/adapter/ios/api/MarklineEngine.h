//
//  MarklineEngine.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <Foundation/Foundation.h>
#import "ImageDownloaderDelegate.h"

NS_ASSUME_NONNULL_BEGIN

@class MarklineDocument;
@class MarklineParam;

/// Process-wide services and synchronous document construction.
@interface MarklineEngine : NSObject

/// Updates application defaults through MarklineConfig; built documents retain their snapshots.
/// Builds wait for the configuration block to finish. Do not build recursively inside it.
/// @param configBlock Synchronous configuration changes; must not recursively build a document.
+ (void)setupGlobalLayoutConfig:(dispatch_block_t)configBlock;

/// Registers the application image pipeline used by subsequent image requests.
/// @param imageDownloader Loader responsible for fetching, decoding and completing each request.
+ (void)registerImageDownloader:(id<ImageDownloaderDelegate>)imageDownloader;

/// register custom fonts
/// For example: familyName:PingFangSC regularName:PingFangSC semiBoldName:PingFangSC-Semibold boldName:PingFangSC-Bold
+ (void)registerFont:(NSString *)familyName regularName:(NSString *)regularName semiBoldName:(NSString *)semiBoldName boldName:(NSString *)boldName;

/// Optionally prepares fonts on a utility queue; completion is delivered on main.
/// param.content is a small representative plain-text sample (for example "Aa中文あ한😀").
/// Only content, fontName, fontSize and fontStyle are used; no document is built.
/// ready is NO for empty/unavailable fonts or a concurrent font generation change.
/// Cached fonts may be evicted under memory pressure; prewarming is not required for correctness.
+ (void)prewarmFontsWithParam:(MarklineParam *)param completion:(void (^ _Nullable)(BOOL ready))completion;

/// Installs a process-wide build/parse diagnostic callback; nil removes it.
/// Diagnostics are delivered on the main thread, asynchronously when reported by a worker.
+ (void)setupParseErrorCallback:(void (^ _Nullable)(NSError *error))parseErrorCallback;

/// Checks parser acceptance synchronously; success does not guarantee layout or resource readiness.
/// @param md Complete Markdown input to check.
+ (BOOL)canParseMarkdown:(NSString * _Nonnull)md;

/// Parses and lays out a document, or returns nil if construction fails.
/// Runs synchronously on the calling thread; independent requests may run concurrently.
/// @param param Content and layout configuration; do not mutate it during the call.
+ (nullable MarklineDocument *)buildDocumentWithParam:(MarklineParam *)param;

@end

NS_ASSUME_NONNULL_END
