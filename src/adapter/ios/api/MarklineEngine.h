//
//  MarklineEngine.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//

#import <Foundation/Foundation.h>
#import "ImageDownloaderDelegate.h"

NS_ASSUME_NONNULL_BEGIN

@class MarklineDocument;
@class MarklineParam;

@interface MarklineEngine : NSObject

/// setup global layout config by calling the MarklineConfig's methods.
/// Builds wait for the configuration block to finish. Do not build recursively inside it.
/// @param configBlock configBlock
+ (void)setupGlobalLayoutConfig:(dispatch_block_t)configBlock;

/// provide an implementation class that follows the protocol <ImageDownloaderDelegate> for downloading images
/// @param imageDownloader downloader
+ (void)registerImageDownloader:(id<ImageDownloaderDelegate>)imageDownloader;

/// register custom fonts
/// For example: familyName:PingFangSC regularName:PingFangSC semiBoldName:PingFangSC-Semibold boldName:PingFangSC-Bold
+ (void)registerFont:(NSString *)familyName regularName:(NSString *)regularName semiBoldName:(NSString *)semiBoldName boldName:(NSString *)boldName;

/// setup global error callback
/// parseErrorCallback error callback
+ (void)setupParseErrorCallback:(void (^ _Nullable)(NSError *error))parseErrorCallback;

/// check if the engine can parse the markdown string correctly
/// @param md raw md
+ (BOOL)canParseMarkdown:(NSString * _Nonnull)md;

/// the parse result
/// Runs synchronously on the calling thread; independent requests may run concurrently.
/// @param param markdown param
+ (nullable MarklineDocument *)buildDocumentWithParam:(MarklineParam *)param;

@end

NS_ASSUME_NONNULL_END
