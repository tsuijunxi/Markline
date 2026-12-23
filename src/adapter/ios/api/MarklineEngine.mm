//
//  MarklineEngine.mm
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineEngine.h"
#import "MarklineEngineInternal.h"
#import "MarklineParam.h"
#import "MarklineConfig.h"

#include "RenderDocumentBuilder.h"
#include "ImageSyntaxNode_iOS.h"
#include "CustomSyntaxNode_iOS.h"
#include "ValueBridge.h"
#include "RenderDocument.h"
#include "ParagraphLayoutRuntime.h"
#include "PlatformFontProvider_iOS.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace {
static_assert(static_cast<int>(md::Align::Natural) == MarklineAlignNatural &&
    static_cast<int>(md::Align::Left) == MarklineAlignLeft && static_cast<int>(md::Align::Right) == MarklineAlignRight &&
    static_cast<int>(md::Align::Center) == MarklineAlignCenter && static_cast<int>(md::Align::Justified) == MarklineAlignJustified,
    "Public and core alignment values must stay identical");

class MarklineEngineState final {
public:
    static MarklineEngineState& instance() {
        static MarklineEngineState state;
        return state;
    }

    void start() {
        configuration_.start();
    }

    void setConfiguration(dispatch_block_t block) {
        dispatch_block_t copied = [block copy];
        configuration_.set(copied ? std::function<void()>([copied] { copied(); }) : std::function<void()>());
    }

    void setErrorCallback(void (^callback)(NSError *)) {
        void (^copied)(NSError *) = [callback copy];
        std::lock_guard<std::mutex> lock(mutex_);
        errorCallback_ = copied ? std::function<void(NSError *)>([copied](NSError *error) { copied(error); })
            : std::function<void(NSError *)>();
    }

    void reportError(NSError *error) const {
        std::function<void(NSError *)> callback;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callback = errorCallback_;
        }
        if (!callback) return;
        if ([NSThread isMainThread]) {
            callback(error);
            return;
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            callback(error);
        });
    }

private:
    MarklineEngineState() = default;

    mutable std::mutex mutex_;
    markline_detail::EngineConfiguration configuration_;
    std::function<void(NSError *)> errorCallback_;
};

class MarklineParamBridge final {
public:
    static std::string string(NSString *value) {
        const char* bytes = value.UTF8String;
        return bytes ? std::string(bytes, [value lengthOfBytesUsingEncoding:NSUTF8StringEncoding]) : std::string();
    }

    static NSString *string(const std::string& value) {
        return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding] ?: @"";
    }

};
}

@interface MarklineEngine ()
+ (std::shared_ptr<md::MLBuildParam>)transBuildParam:(MarklineParam *)param;
+ (void)start;
@end

@interface MarklineDocument ()
@property std::shared_ptr<md::RenderDocument> document;
@property (nonatomic, copy, readwrite, nullable) MarklineParam *param;
@end

@implementation MarklineEngine

+ (void)start {
    MarklineEngineState::instance().start();
}

+ (void)setupGlobalLayoutConfig:(dispatch_block_t)configBlock {
    MarklineEngineState::instance().setConfiguration(configBlock);
    [self start];
}

+ (void)setupParseErrorCallback:(void (^ _Nullable)(NSError *))parseErrorCallback {
    MarklineEngineState::instance().setErrorCallback(parseErrorCallback);
}

+ (void)handleErrorWithContent:(NSString *)content message:(NSString *)message {
    NSError *error = [NSError errorWithDomain:@"Markline"
                                         code:1
                                     userInfo:@{NSLocalizedDescriptionKey: message ?: @"Markdown parse failed", @"contentLength": @(content.length)}];
    MarklineEngineState::instance().reportError(error);
}

+ (std::shared_ptr<md::MLBuildParam>)transBuildParam:(MarklineParam *)param {
    std::shared_ptr<md::MLBuildParam> result = std::make_shared<md::MLBuildParam>();
    result->type = static_cast<int>(param.fontStyle);
    result->style = static_cast<int>(param.fontStyle);
    result->maxWidth = std::max(1.0, static_cast<double>(param.maxWidth));
    result->fontSize = std::max(1.0, static_cast<double>(param.fontSize));
    result->screenScale = UIScreen.mainScreen.scale;
    result->lineHeightMultiple = std::max(0.0, static_cast<double>(param.lineSpace));
    result->align = static_cast<md::Align>(param.align);
    result->fontName = MarklineParamBridge::string(param.fontName ?: @"");
    result->enableRTL = param.enableSemanticContentRightToLeft;
    result->enableMath = param.enableMath;
    return result;
}

+ (std::shared_ptr<md::RenderDocumentBuilder>)buildDocumentBuilderWithParam:(MarklineParam *)param {
    [self start];
    std::shared_ptr<md::MLBuildParam> buildParam = [self transBuildParam:param];
    std::shared_ptr<md::RenderDocumentBuilder> builder = std::make_shared<md::RenderDocumentBuilder>(buildParam);
    builder->setLayoutStyle([(param.layoutStyle ?: [MarklineConfig snapshot]) coreStyle]);
    NSString *content = [param.content copy] ?: @"";
    builder->callback = [content](const std::string& message) {
        [MarklineEngine handleErrorWithContent:content message:MarklineParamBridge::string(message)];
    };

    CustomViewParamGenerateFunc generate = [param.generatefunc copy];
    if (generate) {
        md::MarkdownExtensionOptions extensionOptions;
        extensionOptions.overrides.push_back({md::MarkdownExtensionId::LatexMathSpans, param.enableMath != NO});
        for (NSString *tag in param.allowedCustomHTMLTags ?: @[]) {
            NSString *normalized = [tag.lowercaseString stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
            if (normalized.length > 0) extensionOptions.allowedCustomHtmlTags.push_back(MarklineParamBridge::string(normalized));
        }
        builder->setExtensionOptions(extensionOptions);
        auto customGenerator = [generate, buildParam](const std::string& name, const std::map<std::string, std::string>& attributes) -> std::shared_ptr<md::SyntaxNode> {
            if (name == "img") {
                return std::make_shared<md::ImageSyntaxNode_iOS>(name, attributes, buildParam);
            }
            NSDictionary *nativeAttributes = md::ValueBridge::dictionary(attributes);
            CustomViewParam *custom = generate(MarklineParamBridge::string(name), nativeAttributes);
            if (!custom || !custom.renderFunc || (![custom isKindOfClass:CustomContainerParam.class] && !custom.layoutFunc && !custom.measureFunc)) return nullptr;
            md::CustomLayoutRender render{[custom.renderFunc copy], [custom.layoutFunc copy], [custom.measureFunc copy]};
            std::shared_ptr<md::CustomSyntaxNode_iOS> node = std::make_shared<md::CustomSyntaxNode_iOS>(name, attributes);
            if ([custom isKindOfClass:CustomContainerParam.class]) {
                CustomContainerParam *container = (CustomContainerParam *)custom;
                render.container = true;
                render.contentBlock = container.content;
                render.containerLayout = container.containerLayout;
                render.containerRender = container.containerRender;
            }
            node->mLayoutRender = render;
            return node;
        };
        builder->setCustomNodeFactory(customGenerator);
    } else {
        auto imageAndCustomGenerator = [buildParam](const std::string& name, const std::map<std::string, std::string>& attributes) -> std::shared_ptr<md::SyntaxNode> {
            if (name == "img") {
                return std::make_shared<md::ImageSyntaxNode_iOS>(name, attributes, buildParam);
            }
            return nullptr;
        };
        builder->setCustomNodeFactory(imageAndCustomGenerator);
    }
    return builder;
}

+ (BOOL)canParseMarkdown:(NSString *)md {
    if (!md) return NO;
    try {
        MarklineParam *param = [[MarklineParam alloc] init];
        param.content = md;
        param.maxWidth = 320.0;
        param.fontSize = 14.0;
        std::shared_ptr<md::RenderDocumentBuilder> builder = [self buildDocumentBuilderWithParam:param];
        builder->parse(MarklineParamBridge::string(md));
        return builder->parsedDocumentReady() ? YES : NO;
    } catch (const std::exception& exception) {
        [self handleErrorWithContent:md message:MarklineParamBridge::string(exception.what())];
        return NO;
    }
}

+ (void)prewarmFontsWithParam:(MarklineParam *)param completion:(void (^)(BOOL))completion {
    MarklineParam *snapshot = [self snapshotParam:param];
    const auto normalized = [self transBuildParam:snapshot];
    normalized->normalize();
    const std::string characters = MarklineParamBridge::string(snapshot.content ?: @"");
    md::FontFallbackOptions options;
    const int size = std::max(1, static_cast<int>(std::lround(normalized->fontSize)));
    // Match RenderDocumentBuilder's effective style, including the plain bit.
    const int style = normalized->style | md::Font::PLAIN;
    options.primaryFont = {normalized->fontName.empty() ? "System" : normalized->fontName, style, size, md::FontFallbackRole::Primary};
    options.fallbackFont = {"SystemFallback", style, size, md::FontFallbackRole::Fallback};
    options.emojiFont = {"SystemEmoji", style, size, md::FontFallbackRole::Emoji};
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        BOOL ready = NO;
        @autoreleasepool {
            try { ready = md::PlatformFontProvider::prewarmFonts(characters, options); }
            catch (const std::exception&) { ready = NO; }
        }
        if (completion) dispatch_async(dispatch_get_main_queue(), ^{ completion(ready); });
    });
}

+ (std::shared_ptr<md::ParagraphLayoutRuntime>)paragraphLayoutRuntimeWithParam:(MarklineParam *)param {
    const std::shared_ptr<md::MLBuildParam> normalized = [self transBuildParam:param];
    normalized->normalize();
    const uint64_t fontGeneration = std::max<uint64_t>(1, md::PlatformFontProvider::currentGeneration());
    const int fontSize = std::max(1, static_cast<int>(std::lround(normalized->fontSize)));
    const auto candidate = [&](const std::string& family, md::FontFallbackRole role) {
        md::FontFallbackCandidate value;
        value.familyName = family;
        value.role = role;
        value.fontStyle = normalized->style;
        value.fontSize = fontSize;
        return value;
    };
    auto executor = std::make_shared<md::ParagraphLayoutTransactionExecutor>(md::PlatformFontProvider::sharedFallbackRuntime());
    md::ParagraphLayoutTransactionExecutionOptions execution;
    execution.textRuntimeOptions.platform = md::PlatformFontBridgeKind::IOSCoreText;
    execution.textRuntimeOptions.allowFallbackShaper = true;
    execution.textRuntimeOptions.fallbackOptions.primaryFont = candidate(normalized->fontName.empty() ? "System" : normalized->fontName, md::FontFallbackRole::Primary);
    execution.textRuntimeOptions.fallbackOptions.fallbackFont = candidate("SystemFallback", md::FontFallbackRole::Fallback);
    // Use CoreText's system cascade rather than the oversized raw emoji face.
    execution.textRuntimeOptions.fallbackOptions.emojiFont = candidate("SystemEmoji", md::FontFallbackRole::Emoji);
    execution.currentFontGeneration = [] { return md::PlatformFontProvider::currentGeneration(); };
    execution.providerRolloverReceipt = md::PlatformFontProvider::lastGenerationNotification();
    return std::make_shared<md::ParagraphLayoutRuntime>(std::move(executor), std::move(execution), md::ParagraphLayoutRuntime::nextDocumentGeneration(),
        fontGeneration);
}

+ (MarklineDocument *)buildDocumentWithParam:(MarklineParam *)param {
    if (!param) return nil;
    try {
        param = [self snapshotParam:param];
        std::shared_ptr<md::RenderDocumentBuilder> builder = [self buildDocumentBuilderWithParam:param];
        std::string content = MarklineParamBridge::string(param.content);
        builder->setParagraphLayoutRuntime([self paragraphLayoutRuntimeWithParam:param]);
        const size_t presentationEnd = param.presentationSourceEnd < 0 ? std::string::npos : static_cast<size_t>(param.presentationSourceEnd);
        std::shared_ptr<md::RenderDocument> coreDocument = builder->build(content, presentationEnd);
        if (!coreDocument) return nil;

        MarklineDocument *result = [[MarklineDocument alloc] init];
        result.document = coreDocument;
        result.param = param;
        return result;
    } catch (const std::exception& exception) {
        [self handleErrorWithContent:param.content message:MarklineParamBridge::string(exception.what())];
        return nil;
    }
}

+ (MarklineParam *)snapshotParam:(MarklineParam *)param {
    [self start];
    MarklineParam *snapshot = [param copy];
    if (!snapshot.layoutStyle) snapshot.layoutStyle = [MarklineConfig snapshot];
    return snapshot;
}

+ (void)registerImageDownloader:(id<ImageDownloaderDelegate>)imageDownloader {
    MarklineParam.imageDownloaderDelegate = imageDownloader;
}

+ (void)registerFont:(NSString *)familyName regularName:(NSString *)regularName semiBoldName:(NSString *)semiBoldName boldName:(NSString *)boldName {
    const std::string family = MarklineParamBridge::string(familyName);
    const std::string regular = MarklineParamBridge::string(regularName);
    const std::string semiBold = MarklineParamBridge::string(semiBoldName);
    const std::string bold = MarklineParamBridge::string(boldName);
    md::PlatformFontProvider::registerFamily(family, regular, semiBold, bold);
}

@end
