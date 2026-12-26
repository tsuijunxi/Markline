//
//  MarklineRenderingXCTest.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineStreamProfileInternal.h"
#import <XCTest/XCTest.h>
#import "MarklineEngine.h"
#import "MarklineEngineInternal.h"
#import "MarklineCustomElementInternal.h"
#import "MarklineParam.h"
#import "MarklineStream.h"
#import "MarklineView.h"
#import "MarklinePlaybackView.h"
#import "MarklineSelectView.h"
#import "BlockContainerView.h"
#import "MarklineEventAdapter.h"
#import "MLPerformanceViewController.h"
#import "MLViewController.h"
#import "MLSceneDelegate.h"
#import "MLSearchViewController.h"
#import "MLDetailViewController.h"
#import "MLTableViewCell.h"
#include "MarkdownParser.h"
#include "MarkdownSyntaxCandidates.h"
#include "InlineContent.h"
#include "RenderDocumentBuilder.h"
#include "SpecNode.h"
#include "LiSyntaxNode.h"
#include "ParagraphSyntaxNode.h"
#include "TextSyntaxNode.h"
#include "ExtensionSyntaxNode.h"
#include "UlSyntaxNode.h"
#include "MLLayoutConfig.h"
#include "Insets.h"
#include "FactoryProvider.h"
#include "GraphicsFactory.h"
#include "RenderDocument.h"
#include "RenderPlan.h"
#include "RenderPlanPainter.h"
#include "ParagraphRenderNode.h"
#include "ListRenderNode.h"
#include "ListItemRenderNode.h"
#include "LeafRenderNode.h"
#include "QuoteRenderNode.h"
#include "RuleRenderNode.h"
#include "CodeBlockRenderNode.h"
#include "TableRenderNode.h"
#include "TableRowRenderNode.h"
#include "TableCellRenderNode.h"
#include "InlineItem.h"
#include "InlineTextMeasurer.h"
#include "line_break_policy_fixture.h"
#include "BlockViewport.h"
#include "ParagraphLayoutRuntime.h"
#include "HarfBuzz.h"
#include "ParagraphLayoutTransaction.h"
#include "ResourceSizeRegistry.h"
#include "BlockContainerMountSpec.h"
#include "RenderTree.h"
#include "ParagraphFragmentBuilder.h"
#include "ActivateEvent.h"
#include "DefaultAction.h"
#include "EventDisposition.h"
#include "StreamDocumentBuildContext.h"
#include "StreamPresentation.h"
#include "TextGeometry.h"
#include "DiagnosticTrace.h"
#include <cstring>
#include <time.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include "StreamDocumentSnapshot.h"
#include "StreamMarkdownDocument.h"
#include "StreamRenderSession.h"
#include "ImageSyntaxNode.h"
#include "CustomElementView.h"
#include "View_iOS.h"
#include "PlatformFontProvider_iOS.h"
#include "HarfBuzzTextShaper.h"
#include "HarfBuzzShapingRequest.h"
#include "TreeSitterScriptCodeBlockProvider.h"
#include "public_api_long_markdown_corpus.h"
#include "FriBidiResolver.h"
#include "UnicodeUtil.h"
#include "UnicodePositionMap.h"
#include "TextBoundary.h"
#include "Font_iOS.h"
#include "Graphics2D_iOS.h"
#include "View_iOS.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <future>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <condition_variable>
#include <chrono>
#include <exception>
#include <mutex>
#include <unordered_map>
#import "ImageView_iOS.h"
#import "ValueBridge.h"
#import "ImageDownloaderDefault.h"
#import <SDWebImage/SDImageCache.h>

typedef void (^MarklineImageTestCompletion)(UIImage *, NSError *);
@interface MarklineSceneLifecycleXCTest : XCTestCase
@end

static void installIOSImageProvider(md::RenderDocumentBuilder& builder) {
    md::CustomElementRegistry registry;
    registry.registerBuiltin(md::CustomElementKey::image(), md::builtinImageProvider_iOS(builder.buildParam()));
    builder.setCustomElementRegistry(registry.snapshot());
}

static NSArray<MarklineCustomElementRegistration *> *customTag(NSString *tag, MarklineCustomElementPrepare prepare) {
    MarklineCustomElementProvider *provider = [[MarklineCustomElementProvider alloc] initWithPrepare:prepare];
    return @[[MarklineCustomElementRegistration tag:tag structure:MarklineCustomElementStructureInline provider:provider]];
}

@implementation MarklineSceneLifecycleXCTest

- (void)testManifestUsesTheObjectiveCSceneDelegateWithoutAStoryboard {
    NSDictionary *info = NSBundle.mainBundle.infoDictionary;
    NSDictionary *manifest = info[@"UIApplicationSceneManifest"];
    XCTAssertNotNil(manifest);
    XCTAssertEqualObjects(manifest[@"UIApplicationSupportsMultipleScenes"], @NO);
    NSArray *configurations = manifest[@"UISceneConfigurations"][@"UIWindowSceneSessionRoleApplication"];
    XCTAssertEqual(configurations.count, 1u);
    XCTAssertEqualObjects(configurations.firstObject[@"UISceneDelegateClassName"], NSStringFromClass(MLSceneDelegate.class));
    XCTAssertNil(info[@"UIMainStoryboardFile"]);
    XCTAssertNil(configurations.firstObject[@"UISceneStoryboardFile"]);
}

- (void)testConnectedSceneOwnsTheVisibleDemoWindow {
    MLSceneDelegate *delegate = nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if ([scene.delegate isKindOfClass:MLSceneDelegate.class]) {
            delegate = (MLSceneDelegate *)scene.delegate;
            break;
        }
    }
    XCTAssertNotNil(delegate);
    XCTAssertNotNil(delegate.window.windowScene);
    XCTAssertFalse(delegate.window.hidden);
    XCTAssertTrue([delegate.window.rootViewController isKindOfClass:UINavigationController.class]);
    UINavigationController *navigation = (UINavigationController *)delegate.window.rootViewController;
    XCTAssertTrue([navigation.viewControllers.firstObject isKindOfClass:MLViewController.class]);
}

@end

@interface MarklineDeferredImageDownloader : NSObject <ImageDownloaderDelegate>
@property NSMutableArray<UIImageView *> *receivers;
@property NSMutableArray<MarklineImageTestCompletion> *completions;
@property NSMutableArray<UIImageView *> *cancelled;
@end
@implementation MarklineDeferredImageDownloader
- (instancetype)init {
    if ((self = [super init])) { _receivers = [NSMutableArray array]; _completions = [NSMutableArray array]; _cancelled = [NSMutableArray array]; }
    return self;
}
- (void)imageView:(UIImageView *)view setImageWithUrl:(NSString *)url placeholderImage:(UIImage *)placeholder callback:(void (^)(UIImage *, NSError *))callback {
    [self.receivers addObject:view];
    [self.completions addObject:[callback copy]];
}
- (void)cancelImageLoadForImageView:(UIImageView *)view { [self.cancelled addObject:view]; }
@end

@interface MarklineLegacyImageDownloader : NSObject <ImageDownloaderDelegate>
@property MarklineDeferredImageDownloader *recorder;
@end
@implementation MarklineLegacyImageDownloader
- (void)imageView:(UIImageView *)view setImageWithUrl:(NSString *)url placeholderImage:(UIImage *)placeholder callback:(void (^)(UIImage *, NSError *))callback {
    [self.recorder imageView:view setImageWithUrl:url placeholderImage:placeholder callback:callback];
}
@end

@interface MarklineDocument ()
@property std::shared_ptr<md::RenderDocument> document;
@property (nonatomic, strong, readwrite) MarklineParam *param;
@end

@interface MarklineSelectView (MemoryRegressionTesting)
- (void)drawSelectedRects:(NSArray<NSValue *> *)rects;
- (void)cancelSelection;
@end

@interface MarklineView (MarklineRenderingXCTest)
- (void)paintDocumentInRect:(CGRect)rect;
@property (nonatomic, readonly) UIView *paintSurface;
@property (nonatomic, readonly) std::shared_ptr<md::RenderDocument> document;
@property (nonatomic, strong, readonly) MarklineSelectView *selectView;
@property (nonatomic, strong, readonly) NSMutableDictionary<NSString *, BlockContainerView *> *blockContainers;
@property (nonatomic, weak, readonly) BlockContainerView *selectionBlockContainer;
@property (nonatomic, assign, readonly) CGFloat selectionAutoScrollVelocityX;
- (BOOL)handleSingleTouchEvent:(CGPoint)location;
- (CGPoint)selectionDocumentPointForViewPoint:(CGPoint)point;
- (void)beginSelectionGestureAtViewPoint:(CGPoint)point preferCurrentSelectionHost:(BOOL)preferCurrentSelectionHost;
- (void)endSelectionGesture;
- (void)selectView:(MarklineSelectView *)selectView didInvokeAction:(NSString *)identifier;
- (void)updateSelectionAutoScrollAtViewPoint:(CGPoint)point event:(MarklineSelectEvent)event;
- (void)handleSelectionAutoScroll:(CADisplayLink *)displayLink;
@end

@interface MLPerformanceViewController (MarklineRenderingXCTest)
- (NSString *)streamingSource;
@end

@interface MarklineRejectingSelectionDelegate : NSObject <MarklineViewDelegate>
@property (nonatomic, assign) MarklineEventDisposition disposition;
@property (nonatomic, assign) NSUInteger selectionEventCount;
@property (nonatomic, assign) NSUInteger activateEventCount;
@property (nonatomic, assign) MarklineEventOrigin lastActivateOrigin;
@property (nonatomic, copy) void (^eventObserver)(MarklineView *, MarklineEvent *);
@end

@implementation MarklineRejectingSelectionDelegate
- (MarklineEventDisposition)marklineView:(MarklineView *)mkView handleEvent:(MarklineEvent *)event {
    (void)mkView;
    if (event.type == MarklineEventTypeSelection) ++self.selectionEventCount;
    if (event.type == MarklineEventTypeActivate) {
        ++self.activateEventCount;
        self.lastActivateOrigin = ((MarklineActivateEvent *)event).origin;
    }
    if (self.eventObserver) self.eventObserver(mkView, event);
    return self.disposition;
}
@end

namespace {
int headingLevelForCommand(const md::RenderTree* tree, const md::FrameRenderCommand& command) {
    if (!tree || command.type != md::FrameRenderCommandType::DrawText) return 0;
    const auto* fragment = tree->fragment(command.fragmentId);
    if (!fragment || !fragment->sourceRange.isValid()) return 0;
    for (const auto& heading : tree->renderSnapshot()->headings()) {
        if (fragment->sourceRange.start < heading.sourceRange.end && fragment->sourceRange.end > heading.sourceRange.start) return heading.level;
    }
    return 0;
}

void collectNodesNamed(const std::shared_ptr<md::SyntaxNode>& node, const std::string& name, std::vector<std::shared_ptr<md::SyntaxNode>>& output) {
    if (!node) return;
    if (node->getName() == name) output.push_back(node);
    for (const auto& child : node->mChildren) collectNodesNamed(child, name, output);
}

std::vector<std::shared_ptr<md::SyntaxNode>> nodesNamed(const std::shared_ptr<md::SyntaxNode>& root, const std::string& name) {
    std::vector<std::shared_ptr<md::SyntaxNode>> output;
    collectNodesNamed(root, name, output);
    return output;
}

std::shared_ptr<md::SyntaxNode> firstNodeNamed(const std::shared_ptr<md::SyntaxNode>& root, const std::string& name) {
    const std::vector<std::shared_ptr<md::SyntaxNode>> matches = nodesNamed(root, name);
    return matches.empty() ? std::shared_ptr<md::SyntaxNode>() : matches.front();
}

std::shared_ptr<md::ParagraphLayoutRuntime> createIOSParagraphRuntime(const std::string& family = "System", int fontSize = 14) {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.fontName = [NSString stringWithUTF8String:family.c_str()];
    param.fontSize = fontSize;
    return [MarklineEngine paragraphLayoutRuntimeWithParam:param];
}

void configureIOSBuilder(md::RenderDocumentBuilder& builder, const std::shared_ptr<md::MLBuildParam>& param) {
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime(param && !param->fontName.empty() ? param->fontName : "System",
        param ? std::max(1, static_cast<int>(std::lround(param->fontSize))) : 14));
}

bool textBoundsForSourceRange(const md::RenderPlan& plan, const std::shared_ptr<const md::RenderTree>& tree, md::SourceRange sourceRange, md::FrameRect& bounds) {
    bool found = false;
    double right = 0.0;
    double bottom = 0.0;
    for (const auto& command : plan.commands) {
        if (command.type != md::FrameRenderCommandType::DrawText || command.payload.semantic == md::RenderSemantic::ListMarker) continue;
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (!fragment || !fragment->sourceRange.isValid() || fragment->sourceRange.end <= sourceRange.start || fragment->sourceRange.start >= sourceRange.end) continue;
        if (!found) {
            bounds = command.payload.rect;
            right = bounds.x + bounds.width;
            bottom = bounds.y + bounds.height;
            found = true;
            continue;
        }
        bounds.x = std::min(bounds.x, command.payload.rect.x);
        bounds.y = std::min(bounds.y, command.payload.rect.y);
        right = std::max(right, command.payload.rect.x + command.payload.rect.width);
        bottom = std::max(bottom, command.payload.rect.y + command.payload.rect.height);
        bounds.width = right - bounds.x;
        bounds.height = bottom - bounds.y;
    }
    return found;
}

const md::FrameRenderCommand* textCommandAtSourceOffset(const md::RenderPlan& plan, const std::shared_ptr<const md::RenderTree>& tree, int sourceOffset) {
    for (const auto& command : plan.commands) {
        if (command.type != md::FrameRenderCommandType::DrawText || command.payload.semantic == md::RenderSemantic::ListMarker) continue;
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (fragment && fragment->sourceRange.isValid() && fragment->sourceRange.start <= sourceOffset && sourceOffset < fragment->sourceRange.end) return &command;
    }
    return nullptr;
}

class CapturingBlockContainerTarget final : public md::BlockContainerMountTarget {
public:
    struct MountedHost {
        size_t index = 0;
        md::BlockContainerMountSpec spec;
        std::shared_ptr<const md::RenderPlan> plan;
    };

    void beginMount(size_t hostCount) override { announcedCount = hostCount; }

    void mountContainer(size_t index, const md::BlockContainerMountSpec& spec, const std::shared_ptr<const md::RenderPlan>& plan, const std::shared_ptr<const md::RenderPlan>&) override {
        containers.push_back({index, spec, plan});
    }

    void endMount() override { ended = true; }

    size_t announcedCount = 0;
    std::vector<MountedHost> containers;
    bool ended = false;
};

class CountingGraphics final : public md::Graphics2D {
public:
    md::RenderPlanPaintResult paint(const std::shared_ptr<const md::RenderPlan>& requestedPlan, double originX = 0.0, double originY = 0.0, const md::FrameRect* clip = nullptr, md::PaintMode mode = md::PaintMode::Draw) override {
        const auto plan = requestedPlan;
        if (!plan) {
            md::RenderPlanPaintResult rejected;
            rejected.mode = mode;
            rejected.publishable = false;
            rejected.publicationOutcome = md::TextPublicationOutcome::Discarded;
            rejected.stableLineFailureReason = "render-plan-unavailable";
            return rejected;
        }
        return md::RenderPlanPainter(*plan, *this, originX, originY, clip, mode).paint();
    }

    bool clipBounds(md::FrameRect& bounds) const override {
        if (!hasCanvasClip) return false;
        bounds = canvasClip;
        return true;
    }

    void setColor(const std::shared_ptr<md::Color>& color) override { color_ = color; ++stateChangeCount; }
    std::shared_ptr<md::Color> getColor() override { ++colorQueryCount; return color_; }
    std::shared_ptr<md::Font> getFont() override { return font_; }
    void setFont(const std::shared_ptr<md::Font>& font) override { font_ = font; ++stateChangeCount; }
    void fillRect(double x, double y, double width, double height) override { ++shapePaintCount; paintedRects.push_back({x, y, width, height}); }
    void fillRoundedRect(double, double, double, double, double, double) override { ++shapePaintCount; }
    bool draw(const md::GraphicsTextPaint& paint) override { ++textPaintCount; lastTextPaint = paint; return true; }
    bool draw(const std::shared_ptr<md::View>&) override { ++viewPaintCount; return true; }

    md::GlyphPaintResult drawGlyphRun(const md::GlyphRunPaintRequest&, md::PaintMode mode) override {
        if (mode == md::PaintMode::Draw) ++glyphPaintCount;
        else ++glyphValidationCount;
        md::GlyphPaintResult result;
        result.status = rejectGlyphs ? md::GlyphPaintStatus::Fallback : md::GlyphPaintStatus::Painted;
        result.retainedGlyphFailure = rejectGlyphs;
        return result;
    }

    md::GraphicsTextPaint lastTextPaint;
    size_t colorQueryCount = 0;
    size_t textPaintCount = 0;
    size_t glyphPaintCount = 0;
    size_t glyphValidationCount = 0;
    bool rejectGlyphs = false;
    std::vector<md::FrameRect> paintedRects;
    size_t shapePaintCount = 0;
    size_t viewPaintCount = 0;
    size_t stateChangeCount = 0;
    bool hasCanvasClip = false;
    md::FrameRect canvasClip = {};

private:
    std::shared_ptr<md::Color> color_;
    std::shared_ptr<md::Font> font_;
};

std::shared_ptr<md::RenderDocument> buildIOSSelectionDocument(const std::string& content, double width, double fontSize, MarklineAlign align = MarklineAlignNatural) {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = [NSString stringWithUTF8String:content.c_str()];
    param.maxWidth = width;
    param.fontSize = fontSize;
    param.lineSpace = 0.2;
    param.fontName = @"PingFangSC";
    param.align = align;
    MarklineDocument *platformDocument = [MarklineEngine buildDocumentWithParam:param];
    return platformDocument ? platformDocument.document : std::shared_ptr<md::RenderDocument>();
}

std::string concurrentMarkdown(size_t worker, size_t iteration) {
    const std::vector<std::string> samples = {
        "# 标题\n\n中文 **bold**、*italic*、&amp; 和 [link](https://example.com/path)。\n",
        "Mixed שלום 123 العربية **مرحبا**，emoji 👩‍💻 与 e\xcc\x81。\n",
        "- [x] done\n- [ ] pending\n  - nested\n\n1. first\n2. second\n",
        "| 阶段 | Value |\n| :--- | ---: |\n| Parse | 123 |\n| Layout | שלום |\n",
        "```cpp\nint main() {\n    const char* text = \"thread\";\n    return 42;\n}\n```\n",
        "> quote **strong**\n>\n> second line\n\nH<sub>2</sub>O and <u>underline</u>.\n"
    };
    return "job-" + std::to_string(worker) + "-" + std::to_string(iteration) + "\n\n" + samples[(worker + iteration) % samples.size()];
}

std::string parserFingerprint(md::MarkdownParser& parser) {
    std::ostringstream result;
    const auto appendString = [&](const std::string& value) { result << value.size() << ':' << value; };
    const std::function<void(const std::shared_ptr<md::SyntaxNode>&)> appendNode = [&](const std::shared_ptr<md::SyntaxNode>& node) {
        if (!node) throw std::runtime_error("null syntax node");
        const md::SourceRange range = node->getSourceRange();
        if (range.isValid() && static_cast<size_t>(range.end) > parser.sourceContent().size()) throw std::runtime_error("source range exceeds this document");
        result << '(' << static_cast<int>(node->getNodeCode()) << ',' << range.start << ',' << range.end << ',' << node->textSourceIsAtomic();
        appendString(node->getName());
        appendString(node->stableNodeId());
        appendString(node->getRawContent());
        for (const auto& attribute : node->mAttributes) {
            appendString(attribute.first);
            appendString(attribute.second);
        }
        result << '[';
        for (const auto& child : node->mChildren) {
            if (!child || child->getParent().lock() != node) throw std::runtime_error("syntax node has wrong parent");
            appendNode(child);
        }
        result << "])";
    };
    appendString(parser.sourceContent());
    appendNode(parser.rootNode());
    for (const auto& diagnostic : parser.diagnostics()) {
        result << static_cast<int>(diagnostic.kind) << ',' << static_cast<int>(diagnostic.severity) << ',' << diagnostic.sourceRange.start << ',' << diagnostic.sourceRange.end;
        appendString(diagnostic.message);
    }
    return result.str();
}

std::vector<std::string> runConcurrentWorkers(size_t count, const std::function<void(size_t)>& work) {
    std::mutex mutex;
    std::condition_variable condition;
    size_t ready = 0;
    bool start = false;
    std::vector<std::string> errors(count + 1);
    std::vector<std::thread> threads;
    for (size_t worker = 0; worker < count; ++worker) {
        threads.emplace_back([&, worker] {
            @autoreleasepool {
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    ++ready;
                    condition.notify_all();
                    condition.wait(lock, [&] { return start; });
                }
                @try {
                    try { work(worker); }
                    catch (const std::exception& error) { errors[worker] = error.what(); }
                    catch (...) { errors[worker] = "unknown C++ exception"; }
                } @catch (NSException *error) {
                    errors[worker] = error.description.UTF8String ?: "Objective-C exception";
                }
            }
        });
    }
    {
        std::unique_lock<std::mutex> lock(mutex);
        if (!condition.wait_for(lock, std::chrono::seconds(15), [&] { return ready == count; })) errors.back() = "workers did not reach start barrier";
        start = true;
    }
    condition.notify_all();
    for (auto& thread : threads) thread.join();
    return errors;
}

MarklineParam *concurrentBuildParam(const std::string& content, size_t worker) {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = [NSString stringWithUTF8String:content.c_str()];
    param.fontName = @"System";
    param.maxWidth = 180.0 + worker * 37.0;
    param.fontSize = 13.0 + worker;
    param.lineSpace = 0.2;
    return param;
}

bool sameDocumentPaint(const md::RenderPlan& actual, const md::RenderPlan& expected) {
    if (actual.commands.size() != expected.commands.size()) return false;
    for (size_t index = 0; index < actual.commands.size(); ++index) {
        const auto& a = actual.commands[index].payload;
        const auto& b = expected.commands[index].payload;
        if (static_cast<bool>(a.platformView) != static_cast<bool>(b.platformView) || static_cast<bool>(a.resourceSizing) != static_cast<bool>(b.resourceSizing)) return false;
        if (a.resourceSizing) {
            const auto& x = *a.resourceSizing;
            const auto& y = *b.resourceSizing;
            if (x.resourceId != y.resourceId || x.url != y.url || x.kind != y.kind || x.sourceRange.start != y.sourceRange.start ||
                x.sourceRange.end != y.sourceRange.end || x.placeholderSize.width != y.placeholderSize.width ||
                x.placeholderSize.height != y.placeholderSize.height || x.placeholderSize.depth != y.placeholderSize.depth) return false;
        }
    }
    // Ignore independent wrapper identities and subpixel floating-point roundoff only.
    md::RenderPlan a = actual, b = expected;
    const auto snap = [](double& value, double reference) { if (std::abs(value - reference) <= 1e-7) value = reference; };
    const auto snapRect = [&](md::FrameRect& value, const md::FrameRect& reference) {
        snap(value.x, reference.x); snap(value.y, reference.y);
        snap(value.width, reference.width); snap(value.height, reference.height);
    };
    for (size_t index = 0; index < a.commands.size(); ++index) {
        auto& x = a.commands[index].payload;
        auto& y = b.commands[index].payload;
        x.platformView.reset(); y.platformView.reset();
        snapRect(x.rect, y.rect); snapRect(x.visibleRect, y.visibleRect);
        snap(x.baseline, y.baseline);
        if (!x.retainedGlyphRun || !y.retainedGlyphRun) continue;
        auto glyphs = std::make_shared<md::GlyphRunPaintContract>(*x.retainedGlyphRun);
        const auto& reference = *y.retainedGlyphRun;
        snap(glyphs->originX, reference.originX); snap(glyphs->baselineY, reference.baselineY);
        for (size_t glyph = 0; glyph < std::min(glyphs->glyphs.size(), reference.glyphs.size()); ++glyph) {
            auto& value = glyphs->glyphs[glyph];
            const auto& expectedGlyph = reference.glyphs[glyph];
            snap(value.x, expectedGlyph.x); snap(value.y, expectedGlyph.y);
            snap(value.xAdvance, expectedGlyph.xAdvance);
        }
        x.retainedGlyphRun = std::move(glyphs);
    }
    return a.damageFrom(b).height == 0.0;
}

void requireSameDocument(const std::shared_ptr<md::RenderDocument>& actual, const std::shared_ptr<md::RenderDocument>& expected) {
    if (!actual || !expected) throw std::runtime_error("document build failed");
    const auto plan = actual->renderPlan();
    const auto baseline = expected->renderPlan();
    if (actual->getSourceContent() != expected->getSourceContent() || actual->getRawContent() != expected->getRawContent() ||
        actual->getDocumentWidth() != expected->getDocumentWidth() || actual->getDocumentHeight() != expected->getDocumentHeight() || !plan || !baseline ||
        !plan->validate().ready() || !sameDocumentPaint(*plan, *baseline)) {
        std::ostringstream detail;
        detail.precision(17);
        detail << "concurrent document differs from serial baseline: source=" << (actual->getSourceContent() == expected->getSourceContent())
            << " text=" << (actual->getRawContent() == expected->getRawContent()) << " size=" << actual->getDocumentWidth() << 'x' << actual->getDocumentHeight()
            << " expected=" << expected->getDocumentWidth() << 'x' << expected->getDocumentHeight();
        if (plan && baseline) {
            detail << " commands=" << plan->commands.size() << '/' << baseline->commands.size();
            const size_t count = std::min(plan->commands.size(), baseline->commands.size());
            for (size_t index = 0; index < count; ++index) {
                md::RenderPlan a, b;
                a.commands.push_back(plan->commands[index]);
                b.commands.push_back(baseline->commands[index]);
                if (a.damageFrom(b).height == 0.0) continue;
                const auto& x = a.commands.front().payload;
                const auto& y = b.commands.front().payload;
                detail << " first changed command=" << index << " token=" << static_cast<int>(x.semantic) << " text=" << x.textData().text
                    << " rect=" << x.rect.x << ',' << x.rect.y << ',' << x.rect.width << ',' << x.rect.height
                    << " expectedRect=" << y.rect.x << ',' << y.rect.y << ',' << y.rect.width << ',' << y.rect.height
                    << " font=" << x.textData().fontName << '/' << y.textData().fontName << " fontId=" << x.textData().stableFontId << '/' << y.textData().stableFontId
                    << " fontGeneration=" << x.textData().fontGeneration << '/' << y.textData().fontGeneration
                    << " foreground=" << x.foregroundColor.get() << '/' << y.foregroundColor.get();
                detail << " runs=" << x.textData().textRuns.size() << '/' << y.textData().textRuns.size();
                detail << " baseline=" << x.baseline << '/' << y.baseline << " style=" << x.textData().fontStyle << '/' << y.textData().fontStyle
                    << " rollover=" << x.textData().providerRolloverGeneration << ',' << x.textData().providerRolloverSequence << '/' << y.textData().providerRolloverGeneration << ',' << y.textData().providerRolloverSequence;
                for (const auto& run : x.textData().textRuns) detail << " actualRun=" << run.startByte << ',' << run.endByte << ',' << static_cast<int>(run.codeTokenKind) << ',' << run.foregroundRGBA;
                for (const auto& run : y.textData().textRuns) detail << " expectedRun=" << run.startByte << ',' << run.endByte << ',' << static_cast<int>(run.codeTokenKind) << ',' << run.foregroundRGBA;
                if (x.retainedGlyphRun && y.retainedGlyphRun) {
                    detail << " glyphOrigin=" << x.retainedGlyphRun->originX << ',' << x.retainedGlyphRun->baselineY << '/' << y.retainedGlyphRun->originX << ',' << y.retainedGlyphRun->baselineY;
                    detail << " glyphStyle=" << x.retainedGlyphRun->textPaint.fontStyle << '/' << y.retainedGlyphRun->textPaint.fontStyle
                        << " glyphFont=" << x.retainedGlyphRun->textPaint.fontName << '/' << y.retainedGlyphRun->textPaint.fontName
                        << " direction=" << static_cast<int>(x.retainedGlyphRun->direction) << '/' << static_cast<int>(y.retainedGlyphRun->direction);
                    for (const auto& glyph : x.retainedGlyphRun->glyphs) detail << " actualGlyph=" << glyph.glyphId << ',' << glyph.x << ',' << glyph.y << ',' << glyph.xAdvance;
                    for (const auto& glyph : y.retainedGlyphRun->glyphs) detail << " expectedGlyph=" << glyph.glyphId << ',' << glyph.x << ',' << glyph.y << ',' << glyph.xAdvance;
                }
                break;
            }
        }
        throw std::runtime_error(detail.str());
    }
    const auto publication = actual->publicationSnapshot();
    if (!publication || !publication->tree || plan->sourceRenderSnapshot != publication->tree->renderSnapshot()) throw std::runtime_error("mixed publication snapshots");
}

std::vector<std::string> runPublicBuildScenario(size_t workers, size_t iterations, const std::function<MarklineParam *(size_t, size_t)>& makeParam) {
    struct Baseline {
        std::shared_ptr<md::RenderDocument> document;
        CGFloat width;
        CGFloat height;
        std::string text;
    };
    std::vector<std::vector<Baseline>> baselines(workers);
    for (size_t worker = 0; worker < workers; ++worker) {
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            @autoreleasepool {
                MarklineDocument *document = [MarklineEngine buildDocumentWithParam:makeParam(worker, iteration)];
                if (!document || !document.document) return {"serial public API baseline failed: worker=" + std::to_string(worker) + " iteration=" + std::to_string(iteration)};
                baselines[worker].push_back({document.document, document.width, document.height, document.rawContent.UTF8String ?: ""});
            }
        }
    }
    std::mutex mutex;
    std::set<uint64_t> generations;
    return runConcurrentWorkers(workers, [&](size_t worker) {
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            @autoreleasepool {
                MarklineDocument *document = [MarklineEngine buildDocumentWithParam:makeParam(worker, iteration)];
                if (!document || !document.document) throw std::runtime_error("public background build failed");
                const Baseline& expected = baselines[worker][iteration];
                try { requireSameDocument(document.document, expected.document); }
                catch (const std::exception& error) { throw std::runtime_error("worker=" + std::to_string(worker) + " iteration=" + std::to_string(iteration) + ": " + error.what()); }
                if (document.width != expected.width || document.height != expected.height || std::string(document.rawContent.UTF8String ?: "") != expected.text) {
                    throw std::runtime_error("public width/height/rawContent differ from serial baseline");
                }
                if (document.document == expected.document) throw std::runtime_error("public API shared a mutable document between builds");
                const uint64_t generation = document.document->renderPlan()->documentGeneration;
                std::lock_guard<std::mutex> lock(mutex);
                if (generation == 0 || !generations.insert(generation).second) throw std::runtime_error("duplicate publication generation");
            }
        }
    });
}

} // namespace

@interface MarklineRenderingXCTest : XCTestCase
@end

@implementation MarklineRenderingXCTest

- (void)testViewSizeChangesStayDataOnlyUntilMainThreadMount {
    __block NSUInteger creations = 0;
    auto view = std::make_shared<md::View_iOS>(320, 200, 0, ^UIView *(NSDictionary *, double, double, double) {
        ++creations;
        return [[UIView alloc] init];
    }, @{});
    dispatch_sync(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ view->setSize(296, 197, 3); });
    XCTAssertEqual(creations, 0u);
    XCTAssertEqual(view->getWidth(), 296);
    XCTAssertEqual(view->getHeight(), 197);
    XCTAssertEqual(view->getDepth(), 3);
    UIView *native = (__bridge UIView *)view->getNativeView();
    XCTAssertEqual(creations, 1u);
    XCTAssertTrue(CGSizeEqualToSize(native.bounds.size, CGSizeMake(296, 200)));
    dispatch_sync(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ view->setSize(160, 100, 4); });
    XCTAssertTrue(CGSizeEqualToSize(native.bounds.size, CGSizeMake(296, 200)));
    XCTAssertEqual((__bridge UIView *)view->getNativeView(), native);
    XCTAssertEqual(creations, 1u);
    XCTAssertTrue(CGSizeEqualToSize(native.bounds.size, CGSizeMake(160, 104)));
}

- (void)testGraphicsFactoryPreservesPackedAndNormalizedColorComponents {
    const auto factory = md::FactoryProvider::getInstance()->getGraphicsFactory();
    for (const uint32_t argb : {0x00123456u, 0x80123456u, 0xff123456u, 0x7f123457u}) {
        const auto color = std::dynamic_pointer_cast<md::Color_iOS>(factory->createColor(static_cast<int>(argb), true));
        XCTAssertTrue(color != nullptr);
        if (!color) continue;
        const CGFloat* components = CGColorGetComponents(color->_color);
        XCTAssertEqualWithAccuracy(components[0], ((argb >> 16) & 0xff) / 255.0, 0.00001);
        XCTAssertEqualWithAccuracy(components[1], ((argb >> 8) & 0xff) / 255.0, 0.00001);
        XCTAssertEqualWithAccuracy(components[2], (argb & 0xff) / 255.0, 0.00001);
        XCTAssertEqualWithAccuracy(CGColorGetAlpha(color->_color), (argb >> 24) / 255.0, 0.00001);
    }
    const auto color = std::dynamic_pointer_cast<md::Color_iOS>(factory->createColor(0.5, 0.25, 1.0, 0.5));
    const CGFloat* components = CGColorGetComponents(color->_color);
    XCTAssertEqualWithAccuracy(components[0], 127 / 255.0, 0.00001);
    XCTAssertEqualWithAccuracy(components[1], 63 / 255.0, 0.00001);
    XCTAssertEqualWithAccuracy(components[2], 1.0, 0.00001);
    XCTAssertEqualWithAccuracy(CGColorGetAlpha(color->_color), 127 / 255.0, 0.00001);
}

- (void)testGraphicsFactoryAlphaReachesCompositedPixels {
    const auto factory = md::FactoryProvider::getInstance()->getGraphicsFactory();
    for (const int alpha : {0, 128, 255}) {
        uint8_t pixels[8 * 8 * 4] = {};
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef context = CGBitmapContextCreate(pixels, 8, 8, 8, 8 * 4, space, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(space);
        XCTAssertTrue(context != nullptr);
        if (!context) continue;
        {
            md::Graphics2D_iOS graphics(context);
            graphics.setColor(factory->createColor(255, 255, 255));
            graphics.fillRect(0, 0, 8, 8);
            graphics.setColor(factory->createColor(255, 0, 0, alpha));
            graphics.fillRect(0, 0, 8, 8);
        }
        CGContextFlush(context);
        const size_t offset = (4 * 8 + 4) * 4;
        XCTAssertEqual(pixels[offset], 255);
        XCTAssertEqualWithAccuracy(pixels[offset + 1], 255 - alpha, 1);
        XCTAssertEqualWithAccuracy(pixels[offset + 2], 255 - alpha, 1);
        XCTAssertEqual(pixels[offset + 3], 255);
        CGContextRelease(context);
    }
}

- (void)testIndependentParsersConcurrentlyMatchSerialTreesAndRecoverFromErrors {
    constexpr size_t workerCount = 8, iterations = 48;
    std::vector<std::vector<std::string>> baselines(workerCount);
    for (size_t worker = 0; worker < workerCount; ++worker) {
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            md::MarkdownParser parser;
            parser.parse(concurrentMarkdown(worker, iteration));
            baselines[worker].push_back(parserFingerprint(parser));
        }
    }
    const auto errors = runConcurrentWorkers(workerCount, [&](size_t worker) {
        md::MarkdownParser parser;
        size_t errorCallbacks = 0;
        parser.setParseErrorCallback([&](const std::string&) { ++errorCallbacks; });
        const auto limits = parser.limits();
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            if (iteration % 7 == 0) {
                const size_t before = errorCallbacks;
                parser.parse(std::string(1, static_cast<char>(0xff)));
                if (errorCallbacks != before + 1 || parser.diagnostics().empty()) throw std::runtime_error("invalid UTF-8 callback or diagnostic leaked");
            }
            if (iteration % 11 == 0) {
                auto smallLimits = limits;
                smallLimits.maxInputBytes = 8;
                parser.setLimits(smallLimits);
                parser.parse(concurrentMarkdown(worker, iteration));
                if (!parser.budgetExceeded()) throw std::runtime_error("parser input limit was not enforced");
                parser.setLimits(limits);
            }
            parser.parse(concurrentMarkdown(worker, iteration));
            if (parser.budgetExceeded() || parserFingerprint(parser) != baselines[worker][iteration]) {
                throw std::runtime_error("parser mismatch in worker " + std::to_string(worker) + ", iteration " + std::to_string(iteration));
            }
        }
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
}

- (void)testIndependentBuildersConcurrentlyReuseTheirOwnParserAndLayoutRuntime {
    constexpr size_t workerCount = 6, iterations = 12;
    std::vector<std::vector<std::shared_ptr<md::RenderDocument>>> documents(workerCount);
    const auto errors = runConcurrentWorkers(workerCount, [&](size_t worker) {
        MarklineParam *param = concurrentBuildParam("", worker);
        const auto builder = [MarklineEngine buildDocumentBuilderWithParam:param];
        builder->setParagraphLayoutRuntime([MarklineEngine paragraphLayoutRuntimeWithParam:param]);
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            const std::string content = concurrentMarkdown(worker, iteration);
            const auto document = builder->build(content);
            if (!document || document->getSourceContent() != content) throw std::runtime_error("builder leaked another document's source");
            documents[worker].push_back(document);
        }
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
    for (size_t worker = 0; worker < workerCount; ++worker) {
        XCTAssertEqual(documents[worker].size(), iterations);
        for (size_t iteration = 0; iteration < documents[worker].size(); ++iteration) {
            MarklineDocument *serial = [MarklineEngine buildDocumentWithParam:concurrentBuildParam(concurrentMarkdown(worker, iteration), worker)];
            try { requireSameDocument(documents[worker][iteration], serial ? serial.document : std::shared_ptr<md::RenderDocument>()); }
            catch (const std::exception& error) { XCTFail(@"worker=%zu iteration=%zu: %s", worker, iteration, error.what()); }
        }
    }
}

- (void)testPublicBuildAPIConcurrentDifferentDocumentsAndParametersMatchSerial {
    const auto errors = runPublicBuildScenario(8, 12, [](size_t worker, size_t iteration) {
        const size_t variation = worker + iteration;
        MarklineParam *param = concurrentBuildParam(concurrentMarkdown(worker, iteration), worker);
        param.fontName = @[@"System", @"PingFangSC", @"Menlo"][variation % 3];
        param.fontStyle = static_cast<MarklineFontStyle>((variation % 4) * 2);
        param.align = static_cast<MarklineAlign>(variation % 4);
        param.lineSpace = 0.1 * (1 + variation % 4);
        param.enableSemanticContentRightToLeft = variation % 2 != 0;
        return param;
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
}

- (void)testPublicBuildAPIConcurrentIdenticalInputsHaveIndependentPublications {
    const std::string content = concurrentMarkdown(0, 0) + concurrentMarkdown(0, 1) + concurrentMarkdown(0, 3) + concurrentMarkdown(0, 4);
    const auto errors = runPublicBuildScenario(8, 12, [&](size_t, size_t) { return concurrentBuildParam(content, 0); });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
}

- (void)testPublicBuildAPIConcurrentEmptyShortAndLongDocumentsMatchSerial {
    const auto errors = runPublicBuildScenario(6, 6, [](size_t worker, size_t iteration) {
        const size_t variation = (worker + iteration) % 4;
        std::string content;
        if (variation == 1) content = "short **text**";
        if (variation == 2) {
            for (size_t paragraph = 0; paragraph < 120; ++paragraph) content += "段落 " + std::to_string(paragraph) + ": **中文** שלום 123 [link](https://example.com).\n\n";
        }
        if (variation == 3) {
            for (size_t block = 0; block < 12; ++block) content += concurrentMarkdown(worker, block);
        }
        return concurrentBuildParam(content, worker);
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
}

- (void)testPublicBuildAPIConcurrentRejectedInputsDoNotPoisonValidBuilds {
    constexpr size_t workers = 6, iterations = 8;
    const std::string tooLarge(4 * 1024 * 1024 + 1, 'x');
    NSString *oversized = [NSString stringWithUTF8String:tooLarge.c_str()];
    std::vector<std::shared_ptr<md::RenderDocument>> baselines;
    for (size_t worker = 0; worker < workers; ++worker) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:concurrentBuildParam(concurrentMarkdown(worker, 0), worker)];
        XCTAssertNotNil(document);
        baselines.push_back(document ? document.document : nullptr);
    }
    std::atomic<size_t> rejections{0}, successes{0};
    const auto errors = runConcurrentWorkers(workers, [&](size_t worker) {
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            @autoreleasepool {
                MarklineParam *invalid = concurrentBuildParam("", worker);
                invalid.content = oversized;
                if ([MarklineEngine buildDocumentWithParam:invalid]) throw std::runtime_error("over-budget input was unexpectedly accepted");
                ++rejections;
                MarklineDocument *valid = [MarklineEngine buildDocumentWithParam:concurrentBuildParam(concurrentMarkdown(worker, 0), worker)];
                if (!valid || !valid.document) throw std::runtime_error("valid build failed after rejected input");
                requireSameDocument(valid.document, baselines[worker]);
                ++successes;
            }
        }
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
    XCTAssertEqual(rejections.load(), workers * iterations);
    XCTAssertEqual(successes.load(), workers * iterations);
}

- (void)testPublicBuildAPIRepeatedConcurrentBatchesReleasePublishedObjects {
    constexpr size_t batches = 3, workers = 6, iterations = 8;
    std::atomic<size_t> released{0};
    std::mutex mutex;
    std::set<uint64_t> generations;
    for (size_t batch = 0; batch < batches; ++batch) {
        const auto errors = runConcurrentWorkers(workers, [&](size_t worker) {
            for (size_t iteration = 0; iteration < iterations; ++iteration) {
                __weak MarklineDocument *weakPlatformDocument = nil;
                std::weak_ptr<md::RenderDocument> weakDocument;
                std::weak_ptr<const md::RenderTree> weakTree;
                std::weak_ptr<const md::RenderPlan> weakPlan;
                @autoreleasepool {
                    const std::string content = concurrentMarkdown(worker, batch * iterations + iteration);
                    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:concurrentBuildParam(content, worker)];
                    if (!document || !document.document || document.document->getSourceContent() != content || !document.document->renderPlan()->validate().ready()) throw std::runtime_error("repeated public build failed");
                    weakPlatformDocument = document;
                    weakDocument = document.document;
                    weakTree = document.document->getRenderTree();
                    weakPlan = document.document->renderPlan();
                    {
                        std::lock_guard<std::mutex> lock(mutex);
                        if (!generations.insert(document.document->renderPlan()->documentGeneration).second) throw std::runtime_error("publication generation reused across batches");
                    }
                    document = nil;
                }
                if (weakPlatformDocument || !weakDocument.expired() || !weakTree.expired() || !weakPlan.expired()) throw std::runtime_error("public build retained a released wrapper or document publication");
                ++released;
            }
        });
        for (const auto& error : errors) XCTAssertTrue(error.empty(), @"batch=%zu: %s", batch, error.c_str());
    }
    XCTAssertEqual(released.load(), batches * workers * iterations);
}

- (void)testPublicBuildAPIConcurrentCustomLayoutsRemainIsolatedAndDoNotCreateUIViews {
    constexpr size_t workers = 4, iterations = 8;
    std::atomic<size_t> layouts{0}, renders{0};
    auto *layoutCount = &layouts;
    auto *renderCount = &renders;
    const auto errors = runConcurrentWorkers(workers, [&](size_t worker) {
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            @autoreleasepool {
                const std::string marker = "job-" + std::to_string(worker) + "-" + std::to_string(iteration);
                MarklineParam *param = concurrentBuildParam("<badge>" + marker + "</badge>", worker);
                NSString *expectedContent = [NSString stringWithUTF8String:marker.c_str()];
                const double expectedWidth = 30.0 + worker * 10.0;
                param.allowedCustomHTMLTags = @[@"badge"];
                param.customElements = customTag(@"badge", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
                    if (NSThread.isMainThread || ![request.body isEqualToString:expectedContent]) throw std::runtime_error("custom preparation ran on wrong thread or received another request's content");
                    ++(*layoutCount);
                    return [[MarklinePreparedCustomElement alloc] initWithWidth:expectedWidth height:24 depth:4 markdownRect:CGRectZero accessibilityText:request.body factory:^UIView *(CGSize, CGRect) {
                        ++(*renderCount);
                        throw std::runtime_error("public background build created a UI view");
                    }];
                });
                MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
                if (!document || !document.document) throw std::runtime_error("public custom layout build failed");
                bool found = false;
                for (const auto& command : document.document->renderPlan()->commands) {
                    if (command.type != md::FrameRenderCommandType::DrawCustomView) continue;
                    if (command.payload.rect.width != expectedWidth) throw std::runtime_error("custom attachment width leaked between requests");
                    found = true;
                }
                if (!found) throw std::runtime_error("public custom build lost attachment");
            }
        }
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
    XCTAssertGreaterThanOrEqual(layouts.load(), workers * iterations);
    XCTAssertEqual(renders.load(), static_cast<size_t>(0));
}

- (void)testSyntaxNodeCodesPreserveNumericIdentities {
    struct NodeCase {
        std::string source;
        std::string name;
        md::NodeCode code;
        int value;
    };
    const std::vector<NodeCase> cases = {
        {"text", "text", md::NodeCode::Text, 1},
        {"**text**", "bold", md::NodeCode::Bold, 2},
        {"*text*", "italic", md::NodeCode::Italic, 3},
        {"`text`", "code", md::NodeCode::Code, 4},
        {"[text](https://example.com)", "a", md::NodeCode::Link, 5},
        {"~~text~~", "del", md::NodeCode::Strikethrough, 6},
        {"<u>text</u>", "u", md::NodeCode::Underline, 7},
        {"- text", "ul", md::NodeCode::UnorderedList, 8},
        {"1. text", "ol", md::NodeCode::OrderedList, 9}
    };
    for (const auto& testCase : cases) {
        md::MarkdownParser parser;
        parser.parse(testCase.source);
        const auto node = firstNodeNamed(parser.rootNode(), testCase.name);
        XCTAssertTrue(node != nullptr);
        if (!node) continue;
        XCTAssertEqual(node->getNodeCode(), testCase.code);
        XCTAssertEqual(static_cast<int>(node->getNodeCode()), testCase.value);
        XCTAssertNotEqual(node->stableNodeId().find("/" + std::to_string(testCase.value) + "/"), std::string::npos);
    }
    auto base = std::make_shared<md::SyntaxNode>("base");
    auto extension = std::make_shared<md::ExtensionSyntaxNode>("extension");
    XCTAssertEqual(base->getNodeCode(), md::NodeCode::Base);
    XCTAssertEqual(static_cast<int>(base->getNodeCode()), 0);
    XCTAssertEqual(extension->getNodeCode(), md::NodeCode::Extension);
    XCTAssertEqual(static_cast<int>(extension->getNodeCode()), 90);
    extension->finalizeSubtreeIdentity();
    XCTAssertNotEqual(extension->stableNodeId().find("/90/"), std::string::npos);
}

- (void)testLiteralTagNamesRemainTextAndPreserveInheritedStyles {
    struct TextCase {
        std::string source;
        std::string text;
        md::InlineScriptPosition script;
        bool bold;
    };
    const std::vector<TextCase> cases = {
        {"br", "br", md::InlineScriptPosition::Normal, false},
        {"sub", "sub", md::InlineScriptPosition::Normal, false},
        {"sup", "sup", md::InlineScriptPosition::Normal, false},
        {"**br**", "br", md::InlineScriptPosition::Normal, true},
        {"<sub>sub</sub>", "sub", md::InlineScriptPosition::Subscript, false},
        {"<sup>sup</sup>", "sup", md::InlineScriptPosition::Superscript, false}
    };
    for (const auto& testCase : cases) {
        md::MarkdownParser parser;
        parser.parse(testCase.source);
        XCTAssertTrue(parser.rootNode() != nullptr);
        if (!parser.rootNode()) continue;
        std::string text;
        for (const auto& item : md::buildInlineItems(*parser.rootNode())) {
            XCTAssertNotEqual(item.type, md::InlineItemType::HardBreak);
            XCTAssertNotEqual(item.type, md::InlineItemType::SoftBreak);
            XCTAssertEqual(item.style.scriptPosition, testCase.script);
            XCTAssertEqual(item.style.bold, testCase.bold);
            if (item.type == md::InlineItemType::TextRun || item.type == md::InlineItemType::Glue) text += item.text;
        }
        XCTAssertEqual(text, testCase.text);
    }

    md::MarkdownParser parser;
    parser.parse("a  \nb");
    const auto items = md::buildInlineItems(*parser.rootNode());
    XCTAssertTrue(std::any_of(items.begin(), items.end(), [](const md::InlineItem& item) { return item.type == md::InlineItemType::HardBreak; }));
}

- (void)testUnicodeLineSeparatorsPreserveByteRanges {
    const auto items = md::InlineItemBuilder::fromText("a\xe2\x80\xa8" "b\xe2\x80\xa9" "c", 10);
    XCTAssertEqual(items.size(), static_cast<size_t>(5));
    if (items.size() != 5) return;
    for (size_t index : {static_cast<size_t>(1), static_cast<size_t>(3)}) {
        XCTAssertEqual(items[index].type, md::InlineItemType::HardBreak);
        XCTAssertEqual(items[index].sourceRange.end - items[index].sourceRange.start, 3);
    }
    XCTAssertEqual(items[1].sourceRange.start, 11);
    XCTAssertEqual(items[3].sourceRange.start, 15);
    XCTAssertEqual(items[4].sourceRange.end, 19);
}

- (void)testInlineCodeNormalizedLineEndingsPreserveSourceRanges {
    for (const std::string& newline : std::vector<std::string>{"\n", "\r\n", "\r"}) {
        const std::string source = "A `code" + newline + "span` continues.";
        md::MarkdownParser parser;
        parser.parse(source);
        const auto items = md::buildInlineItems(*parser.rootNode());
        bool foundSpace = false;
        for (const auto& item : items) {
            if (!item.style.code || item.text != " ") continue;
            foundSpace = true;
            XCTAssertEqual(source.substr(item.sourceRange.start, item.sourceRange.end - item.sourceRange.start), newline);
        }
        XCTAssertTrue(foundSpace);
        XCTAssertNotNil([MarklineEngine buildDocumentWithParam:concurrentBuildParam(source, 0)]);
    }
}

- (void)testInlineContentBuilderPreservesSyntaxAndInheritedContext {
    md::MarkdownParser parser;
    parser.parse("**before [one *two*](https://example.com) after**");
    const auto root = parser.rootNode();
    const auto link = firstNodeNamed(root, "a");
    XCTAssertTrue(link != nullptr);
    if (!link) return;
    const auto attributes = link->mAttributes;
    const auto children = link->mChildren;
    const auto parent = link->getParent().lock();
    const auto identity = link->stableNodeId();
    const auto range = link->getSourceRange();
    const auto raw = root->getRawContent();
    const auto count = root->subtreeNodeCount();
    for (int pass = 0; pass < 2; ++pass) {
        const auto items = md::buildInlineItems(*link);
        std::string text;
        std::string italic;
        for (const auto& item : items) {
            text += item.text;
            if (item.style.italic) italic += item.text;
            XCTAssertTrue(item.style.bold);
            XCTAssertEqual(item.role, md::HitRegionRoleLink);
            XCTAssertEqual(item.url, std::string("https://example.com"));
            XCTAssertEqual(item.interactionOwnerId, identity);
        }
        XCTAssertEqual(text, std::string("one two"));
        XCTAssertEqual(italic, std::string("two"));
    }
    XCTAssertTrue(link->mAttributes == attributes);
    XCTAssertTrue(link->mChildren == children);
    XCTAssertTrue(link->getParent().lock() == parent);
    XCTAssertEqual(link->stableNodeId(), identity);
    XCTAssertEqual(link->getSourceRange().start, range.start);
    XCTAssertEqual(link->getSourceRange().end, range.end);
    XCTAssertEqual(root->getRawContent(), raw);
    XCTAssertEqual(root->subtreeNodeCount(), count);
}

- (void)testParagraphTransactionsRequireExplicitItemsAndSupportOneOrMany {
    const auto runtime = createIOSParagraphRuntime("System", 14);
    md::ParagraphLayoutTransactionRequest request;
    XCTAssertTrue(request.items.empty());
    XCTAssertFalse(request.sourceRange().isValid());
    XCTAssertFalse(runtime->execute(request)->ready());

    request.transactionId = "explicit-paragraph-items";
    request.items = {md::InlineItem::textRun("one", {0, 3})};
    request.maxWidth = 160.0;
    request.lineHeight = 18.0;
    const auto single = runtime->execute(request);
    XCTAssertTrue(single->ready());
    XCTAssertEqual(single->textRuntimes().size(), static_cast<size_t>(1));
    XCTAssertFalse(single->cacheHit);
    const auto repeated = runtime->execute(request);
    XCTAssertTrue(repeated->ready());
    XCTAssertTrue(repeated->cacheHit);

    request.items.push_back(md::InlineItem::textRun(" two", {3, 7}));
    const auto multiple = runtime->execute(request);
    XCTAssertTrue(multiple->ready());
    XCTAssertFalse(multiple->cacheHit);
    XCTAssertEqual(multiple->textRuntimes().size(), static_cast<size_t>(2));
    XCTAssertEqual(multiple->request.sourceRange().start, 0);
    XCTAssertEqual(multiple->request.sourceRange().end, 7);
}

- (void)testParagraphCacheFingerprintSeparatesSourceMapsMetadataAndEmbeddedBytes {
    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "fingerprint-fields"; request.fontFamily = "System";
    request.fontGeneration = 3; request.maxWidth = 200; request.lineHeight = 18;
    auto item = md::InlineItem::textRun(std::string("a\0b", 3), {10,13});
    item.textSourceRanges = {{10,11}, {11,12}, {12,13}};
    item.metadata = {{"a", "bc"}};
    request.items = {item}; const auto key = request.cacheIdentity();
    auto changed = request; changed.items[0].text = std::string("a\0c", 3);
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].textSourceRanges[1].end = 20;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].metadata = {{"ab", "c"}};
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].url = "https://example.com/changed";
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].style.underline = true;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].width = std::nextafter(0.0, 1.0);
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].width = -0.0;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items[0].interactionOwnerId = "next-owner";
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.generation += 1;
    XCTAssertEqual(changed.cacheIdentity(), key);
}

- (void)testParagraphCacheIdentityUsesExactMetricsAndCanonicalInput {
    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "canonical-cache-input";
    request.items = {md::InlineItem::textRun("text", {0, 4})};
    request.maxWidth = 160.1;
    request.lineHeight = 18.1;
    request.fontFamily = "System";
    request.fontSize = 14;
    request.fontGeneration = 3;
    const std::string key = request.cacheIdentity();
    auto changed = request;
    changed.generation += 1;
    XCTAssertEqual(changed.cacheIdentity(), key);
    changed = request; changed.maxWidth = 160.2;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.lineHeight = 18.2;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.fontGeneration += 1;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.align = md::Align::Right;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items.front().style.bold = true;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items.front().taskMark = "x";
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.items.front().width = 20.25;
    XCTAssertNotEqual(changed.cacheIdentity(), key);
    changed = request; changed.providerReceiptDigest = "next-provider";
    XCTAssertNotEqual(changed.cacheIdentity(), key);
}

- (void)testHarfBuzzFontHandleValidityTracksTheBlobInsteadOfOwnershipFlags {
    md::HarfBuzzFontHandle handle;
    XCTAssertFalse(handle.valid());
    handle.cacheKey = "font-handle-test";
    XCTAssertFalse(handle.valid());
    handle.blob = md::HarfBuzzFontBlob::fromBytes("Test", 0, 1000, {0, 1, 2, 3});
    XCTAssertTrue(handle.valid());
    handle.blob.data.clear();
    XCTAssertFalse(handle.valid());
}

- (void)testSharedAlignmentReachesParagraphRequestsUnchanged {
    for (const md::Align alignment : {md::Align::Natural, md::Align::Left, md::Align::Right, md::Align::Center, md::Align::Justified}) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 240.0;
        param->fontName = "System";
        param->align = alignment;
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        const auto document = builder.build("alignment");
        XCTAssertTrue(document != nullptr);
        if (!document || !document->getRenderTree()) continue;
        const auto& root = document->getRenderTree()->layoutRoot();
        XCTAssertFalse(root->children().empty());
        if (root->children().empty()) continue;
        const auto* paragraph = dynamic_cast<const md::ParagraphRenderNode*>(root->children().front());
        XCTAssertTrue(paragraph && paragraph->transactionResult());
        if (paragraph && paragraph->transactionResult()) XCTAssertEqual(paragraph->transactionResult()->request.align, alignment);
    }
    for (const int invalid : {-1, 5, 7, 99}) {
        md::MLBuildParam param;
        param.align = static_cast<md::Align>(invalid);
        param.normalize();
        XCTAssertEqual(param.align, md::Align::Natural);
    }
}

- (void)testSharedOpenTypeFeaturesKeepFilteringAndStableOrder {
    md::TextShaperOptions options;
    options.features = {{"liga", false, 2, 8}, {"", true, 0, 9}, {"kern", true, 1, 7}};
    const auto request = md::HarfBuzzShapingRequest::build("office", options, md::HarfBuzzFontHandle());
    XCTAssertEqual(options.features.size(), static_cast<size_t>(3));
    XCTAssertEqual(request.features.size(), static_cast<size_t>(2));
    if (request.features.size() != 2) return;
    XCTAssertEqual(request.features[0].tag, std::string("kern"));
    XCTAssertEqual(request.features[1].tag, std::string("liga"));
    XCTAssertFalse(request.features[1].enabled);
    XCTAssertEqual(request.features[1].start, 2u);
    XCTAssertEqual(request.features[1].end, 8u);
}

- (void)testStringBridgePreservesEmbeddedNulAndLiteralDictionaryKeys {
    const std::string key("key\0tail", 8);
    const std::string value("A\0\xf0\x9f\x98\x80", 6);
    NSDictionary *attributes = md::ValueBridge::dictionary({{key, value}, {"@count", "literal"}, {"bad", std::string("\xff", 1)}, {std::string("\xff", 1), "invalid-key"}});
    NSString *convertedKey = md::ValueBridge::string(key);
    XCTAssertEqual(convertedKey.length, static_cast<NSUInteger>(8));
    XCTAssertEqual([convertedKey characterAtIndex:3], static_cast<unichar>(0));
    NSString *converted = attributes[convertedKey];
    XCTAssertEqual(converted.length, static_cast<NSUInteger>(4));
    XCTAssertEqual([converted characterAtIndex:1], static_cast<unichar>(0));
    XCTAssertEqual([converted characterAtIndex:2], static_cast<unichar>(0xd83d));
    XCTAssertEqual([converted characterAtIndex:3], static_cast<unichar>(0xde00));
    XCTAssertEqualObjects(attributes[@"@count"], @"literal");
    XCTAssertEqualObjects(attributes[@"bad"], @"");
    XCTAssertEqual(attributes.count, static_cast<NSUInteger>(3));
}

- (void)testSharedTextSpansAndFontAxesNeedNoFieldMapping {
    md::RenderPlanTextPaint text;
    text.spans = {{1, 3, 0xff123456, true}};
    md::GraphicsTextPaint paint;
    paint.spans = text.spans;
    XCTAssertEqual(paint.spans[0].startUtf16, static_cast<size_t>(1));
    XCTAssertEqual(paint.spans[0].endUtf16, static_cast<size_t>(3));
    XCTAssertEqual(paint.spans[0].foregroundRGBA, 0xff123456u);
    XCTAssertTrue(paint.spans[0].hasForegroundColor);

    const std::vector<md::FontVariationAxis> axes = {{"wght", 623.125}};
    md::HarfBuzzFontLifecycleOptions lifecycle;
    lifecycle.variations = axes;
    XCTAssertEqual(lifecycle.variations[0].tag, std::string("wght"));
    XCTAssertEqualWithAccuracy(lifecycle.variations[0].value, 623.125, 0.000001);
}

- (void)testSharedSyntaxCapturesPreserveIncrementalUpdates {
    md::TreeSitterScriptSession session("javascript");
    const std::string source = "const answer = 42;";
    const auto first = session.update(source);
    XCTAssertFalse(first.empty());
    for (const auto& capture : first) {
        XCTAssertFalse(capture.captureName.empty());
        XCTAssertLessThan(capture.startByte, capture.endByte);
        XCTAssertLessThanOrEqual(capture.endByte, source.size());
    }
    const auto second = session.update(source + "\nanswer;");
    XCTAssertFalse(second.empty());
    XCTAssertTrue(session.reusedPreviousTree());
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(session.parseCount(), static_cast<size_t>(2));
#else
    XCTAssertEqual(session.parseCount(), static_cast<size_t>(0));
#endif
}

- (void)testSyntaxHighlightingRecoversAfterEmptyDocument {
    const std::string query = "(string) @string\n[(true) (false)] @constant.builtin";
    md::adapters::SyntaxTree incremental(md::adapters::SyntaxLanguage::Json);
    md::adapters::SyntaxTree fresh(md::adapters::SyntaxLanguage::Json);
    for (const std::string& source : std::vector<std::string>{"", "{\"ok\": true}", "", "{\"ok\": false}"}) {
        const auto actual = incremental.update(source, query);
        const auto expected = fresh.parse(source, query);
        XCTAssertEqual(actual.size(), expected.size());
        for (size_t index = 0; index < std::min(actual.size(), expected.size()); ++index) {
            XCTAssertEqual(actual[index].captureName, expected[index].captureName);
            XCTAssertEqual(actual[index].startByte, expected[index].startByte);
            XCTAssertEqual(actual[index].endByte, expected[index].endByte);
        }
    }
}

- (void)testIOSPublicParameterDefaultsUseNaturalAlignmentAndSharedLineHeight {
    MarklineParam *param = [[MarklineParam alloc] init];
    XCTAssertEqualObjects(param.content, @"");
    XCTAssertEqualObjects(param.fontName, @"System");
    XCTAssertEqual(param.align, MarklineAlignNatural);
    XCTAssertEqualWithAccuracy(param.lineSpace, 0.35, 0.001);
}

- (void)testIOSPublicParametersNormalizeInvalidLayoutMetrics {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"finite platform layout";
    param.maxWidth = INFINITY;
    param.fontSize = NAN;
    param.lineSpace = -4.0;

    XCTAssertEqualWithAccuracy(param.maxWidth, 1.0, 0.001);
    XCTAssertEqualWithAccuracy(param.fontSize, 16.0, 0.001);
    XCTAssertEqualWithAccuracy(param.lineSpace, 0.0, 0.001);

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    XCTAssertTrue(isfinite(view.intrinsicContentSize.width));
    XCTAssertTrue(isfinite(view.intrinsicContentSize.height));
    XCTAssertEqualWithAccuracy(view.intrinsicContentSize.width, 1.0, 0.001);
}

- (void)testIOSDocumentExposesPublishedGeometryAndRawContent {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"public document metrics";
    param.maxWidth = 240.0;

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];

    XCTAssertNotNil(document);
    XCTAssertGreaterThan(document.width, 0.0);
    XCTAssertLessThanOrEqual(document.width, param.maxWidth);
    XCTAssertGreaterThan(document.height, 0.0);
    XCTAssertEqualObjects(document.rawContent, param.content);
}

- (void)testCoreBuildParametersAreValidImmediatelyAfterConstruction {
    md::MLBuildParam param;
    XCTAssertEqual(param.type, 0);
    XCTAssertEqual(param.style, 0);
    XCTAssertEqualWithAccuracy(param.maxWidth, 1.0, 0.001);
    XCTAssertEqualWithAccuracy(param.fontSize, 14.0, 0.001);
    XCTAssertEqualWithAccuracy(param.screenScale, 1.0, 0.001);
    XCTAssertEqualWithAccuracy(param.lineHeightMultiple, 0.35, 0.001);
    XCTAssertEqual(param.align, md::Align::Natural);
    XCTAssertFalse(param.enableRTL);
}

- (void)testCoreBuildParametersNormalizeInvalidPlatformValues {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = std::numeric_limits<double>::infinity();
    param->fontSize = std::numeric_limits<double>::quiet_NaN();
    param->screenScale = -2.0;
    param->lineHeightMultiple = 100.0;
    param->align = static_cast<md::Align>(-1);

    md::RenderDocumentBuilder builder(param);
    XCTAssertEqualWithAccuracy(param->maxWidth, 1.0, 0.001);
    XCTAssertEqualWithAccuracy(param->fontSize, 14.0, 0.001);
    XCTAssertEqualWithAccuracy(param->screenScale, 0.1, 0.001);
    XCTAssertEqualWithAccuracy(param->lineHeightMultiple, 10.0, 0.001);
    XCTAssertEqual(param->align, md::Align::Natural);

    configureIOSBuilder(builder, param);
    const std::shared_ptr<md::RenderDocument> document = builder.build("finite layout");
    XCTAssertTrue(document != nullptr);
    XCTAssertTrue(document && std::isfinite(document->getDocumentWidth()));
    XCTAssertTrue(document && std::isfinite(document->getDocumentHeight()));
}

- (void)testIncompleteNodeStructuresDegradeWithoutDereferencingMissingParentsOrChildren {
    auto paragraph = std::make_shared<md::ParagraphSyntaxNode>("p", std::map<std::string, std::string>{});
    paragraph->mChildren.push_back(nullptr);
    paragraph->addChild(std::make_shared<md::TextSyntaxNode>("standalone", std::map<std::string, std::string>{}));
    XCTAssertTrue(paragraph->buildSpecNode() != nullptr);

    auto item = std::make_shared<md::LiSyntaxNode>("li", std::map<std::string, std::string>{});
    item->mChildren.push_back(nullptr);
    item->addChild(paragraph);
    XCTAssertTrue(item->buildSpecNode() != nullptr);

    auto list = std::make_shared<md::UlSyntaxNode>("ul", std::map<std::string, std::string>{});
    list->mChildren.push_back(nullptr);
    list->addChild(item);
    XCTAssertTrue(list->buildSpecNode() != nullptr);
    XCTAssertFalse(list->getRawContent().empty());
}

- (void)testIOSParseErrorCallbackIsDeliveredOnMainThread {
    XCTestExpectation *callbackExpectation = [self expectationWithDescription:@"parse error callback"];
    [MarklineEngine setupParseErrorCallback:^(NSError *error) {
        XCTAssertTrue([NSThread isMainThread]);
        XCTAssertEqualObjects(error.domain, @"Markline");
        XCTAssertEqualObjects(error.localizedDescription, @"background failure");
        [callbackExpectation fulfill];
    }];

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        [MarklineEngine handleErrorWithContent:@"invalid" message:@"background failure"];
    });

    [self waitForExpectations:@[callbackExpectation] timeout:2.0];
    [MarklineEngine setupParseErrorCallback:nil];
}

- (void)testIOSViewRejectsADocumentWithoutAPublication {
    MarklineDocument *emptyDocument = [[MarklineDocument alloc] init];

    XCTAssertNil([[MarklineView alloc] initWithDocument:emptyDocument]);
}

- (void)testNestedImageGalleryFitsQuoteContentWithoutChangingTablePolicy {
    NSString *path = [[NSBundle mainBundle] pathForResource:@"markline_production_gallery" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:path];
    NSMutableArray *report = [NSMutableArray array];
    NSUInteger cases = 0;
    for (NSString *source in fixtures) {
        if (![source hasPrefix:@"## 图片嵌套："]) continue;
        ++cases;
        MarklineParam *param = [MarklineParam new];
        param.content = source;
        param.maxWidth = 320;
        param.fontSize = 16;
        param.fontName = @"PingFangSC";
        param.align = MarklineAlignLeft;
        MarklineStyle *style = [MarklineStyle new];
        style.quoteLeftRuleWidth = 4;
        style.quoteContentInsets = UIEdgeInsetsMake(0, 8, 0, 0);
        param.layoutStyle = style;
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document);
        if (!document) continue;
        const auto plan = document.document->renderPlan();
        XCTAssertTrue(plan->validate().ready());
        std::vector<md::FrameRect> images;
        NSMutableArray *rects = [NSMutableArray array];
        for (const auto& command : plan->commands) {
            if (!command.payload.resourceSizing || command.payload.resourceSizing->url.find("markdown-guide-og.jpg") == std::string::npos) continue;
            const auto& rect = command.payload.rect;
            images.push_back(rect);
            [rects addObject:@{@"x": @(rect.x), @"y": @(rect.y), @"width": @(rect.width), @"height": @(rect.height)}];
        }
        const BOOL quote = [source hasPrefix:@"## 图片嵌套：正文与引用"];
        const BOOL thumbnail = [source hasPrefix:@"## 图片嵌套：表格缩略图"];
        XCTAssertEqual(images.size(), quote ? 3u : 1u);
        for (size_t index = 0; index < images.size(); ++index) {
            const double expectedWidth = thumbnail ? 90 : quote ? 320 - index * 12.0 : 320;
            XCTAssertEqualWithAccuracy(images[index].width, expectedWidth, 0.01);
            XCTAssertEqualWithAccuracy(images[index].height, expectedWidth * 2.0 / 3.0, 0.01);
        }
        if (quote && images.size() == 3) {
            for (size_t index = 0; index < images.size(); ++index) XCTAssertEqualWithAccuracy(images[index].x, index * 12.0, 0.01);
            for (const auto& image : images) XCTAssertLessThanOrEqual(image.x + image.width, 320.01);
        }
        NSMutableArray *tables = [NSMutableArray array];
        for (const auto& placement : plan->blockContainerPlacements) {
            if (placement.kind != md::BlockContainerKind::Table) continue;
            [tables addObject:@{@"viewportWidth": @(placement.viewport.width), @"contentWidth": @(placement.content.width)}];
            if (!thumbnail) XCTAssertGreaterThan(placement.content.width, placement.viewport.width);
        }
        if (!quote) XCTAssertEqual(tables.count, 1u);
        [report addObject:@{@"title": [source componentsSeparatedByString:@"\n"].firstObject, @"documentWidth": @320, @"images": rects, @"tables": tables}];
    }
    XCTAssertEqual(cases, 3u);
    NSData *json = [NSJSONSerialization dataWithJSONObject:report options:NSJSONWritingPrettyPrinted error:nil];
    XCTAssertTrue([json writeToFile:@"/private/tmp/markline-nested-image-sizing.json" atomically:YES]);
}

- (void)testIOSViewRejectsADocumentWithoutCapturedParameters {
    MarklineParam *param = [MarklineParam new];
    param.content = @"Captured parameters";
    param.maxWidth = 320;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    MarklineDocument *incomplete = [MarklineDocument new];
    incomplete.document = document.document;
    XCTAssertNil([[MarklineView alloc] initWithDocument:incomplete]);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    XCTAssertNotNil(view);
    XCTAssertFalse([view bindDocument:incomplete]);
    XCTAssertTrue(view.document == document.document);
}

- (void)testNumericEntitiesNeverProduceInvalidUTF8 {
    md::MarkdownParser parser;
    parser.parse("&#xD800; &#1114112; &#x1F600;");

    XCTAssertTrue(parser.rootNode() != nullptr);
    XCTAssertEqual(parser.rootNode()->getRawContent(), std::string(u8"� � 😀"));
}

- (void)testIOSGlyphPaintingPreservesValidationAndCanvasState {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("Retained glyphs");
    const auto plan = document ? document->renderPlan() : nullptr;
    XCTAssertTrue(plan != nullptr);
    if (!plan) return;

    md::RetainedGlyphPaintOptions options;
    md::Graphics2D_iOS validationGraphics(nullptr);
    validationGraphics.setGlyphPainting({}, options);
    const auto dryRun = validationGraphics.paint(plan, 0.0, 0.0, nullptr, md::PaintMode::Validate);
    XCTAssertTrue(dryRun.publishable);
    XCTAssertEqual(dryRun.mode, md::PaintMode::Validate);
    XCTAssertGreaterThan(dryRun.directGlyphCommands, static_cast<size_t>(0));
    XCTAssertEqual(dryRun.retainedGlyphFailures, static_cast<size_t>(0));

    options.currentFontGeneration = plan->retainedGlyphSummary().fontGeneration + 1;
    validationGraphics.setGlyphPainting({}, options);
    const auto staleFont = validationGraphics.paint(plan, 0.0, 0.0, nullptr, md::PaintMode::Validate);
    XCTAssertEqual(staleFont.directGlyphCommands, static_cast<size_t>(0));
    XCTAssertFalse(staleFont.publishable);
    XCTAssertEqual(staleFont.plainTextFallbackCommands, static_cast<size_t>(0));
    XCTAssertGreaterThan(staleFont.retainedGlyphFailures, static_cast<size_t>(0));
    options.currentFontGeneration = 0;
    options.currentProviderRolloverSequence = plan->retainedGlyphSummary().providerRolloverSequence + 1;
    validationGraphics.setGlyphPainting({}, options);
    const auto staleProvider = validationGraphics.paint(plan, 0.0, 0.0, nullptr, md::PaintMode::Validate);
    XCTAssertFalse(staleProvider.publishable);
    XCTAssertEqual(staleProvider.publicationOutcome, md::TextPublicationOutcome::Retry);
    XCTAssertGreaterThan(staleProvider.providerReceiptMismatches, static_cast<size_t>(0));
    options.currentProviderRolloverSequence = 0;

    const auto resolver = md::PlatformFontProvider::glyphFontResolver();
    const auto wrongIdentity = [resolver](const std::string& id, int size, uint64_t generation) {
        auto font = resolver(id, size, generation);
        font.stableFontId = "different-font";
        return font;
    };
    validationGraphics.setGlyphPainting(wrongIdentity, options);
    const auto mismatch = validationGraphics.paint(plan, 0.0, 0.0, nullptr, md::PaintMode::Validate);
    XCTAssertEqual(mismatch.directGlyphCommands, static_cast<size_t>(0));
    XCTAssertFalse(mismatch.publishable);
    XCTAssertEqual(mismatch.plainTextFallbackCommands, static_cast<size_t>(0));
    XCTAssertGreaterThan(mismatch.retainedGlyphFailures, static_cast<size_t>(0));
    validationGraphics.setGlyphPainting({}, options);
    const auto missingContext = validationGraphics.paint(plan);
    XCTAssertEqual(missingContext.directGlyphCommands, static_cast<size_t>(0));
    XCTAssertFalse(missingContext.publishable);
    XCTAssertGreaterThan(missingContext.retainedGlyphFailures, static_cast<size_t>(0));

    CountingGraphics recording;
    const auto validation = recording.paint(plan, 0.0, 0.0, nullptr, md::PaintMode::Validate);
    XCTAssertTrue(validation.publishable);
    XCTAssertGreaterThan(recording.glyphValidationCount, static_cast<size_t>(0));
    XCTAssertEqual(recording.glyphPaintCount, static_cast<size_t>(0));
    XCTAssertEqual(recording.textPaintCount, static_cast<size_t>(0));
    XCTAssertEqual(recording.shapePaintCount, static_cast<size_t>(0));
    XCTAssertEqual(recording.stateChangeCount, static_cast<size_t>(0));

    std::vector<uint8_t> pixels(300 * 80 * 4, 0);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(pixels.data(), 300, 80, 8, 300 * 4, colorSpace, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(colorSpace);
    XCTAssertTrue(context != nullptr);
    if (!context) return;
    CGContextTranslateCTM(context, 0.0, 80.0);
    CGContextScaleCTM(context, 1.0, -1.0);
    CGContextSetRGBFillColor(context, 0.0, 0.0, 0.0, 1.0);
    const CGAffineTransform textMatrix = CGAffineTransformMakeTranslation(3.0, 5.0);
    CGContextSetTextMatrix(context, textMatrix);
    const CGAffineTransform transform = CGContextGetCTM(context);
    auto graphics = std::make_shared<md::Graphics2D_iOS>();
    graphics->setContext(context);
    const auto painted = graphics->paint(plan);
    XCTAssertEqual(painted.mode, md::PaintMode::Draw);
    XCTAssertTrue(painted.publishable);
    XCTAssertGreaterThan(painted.directGlyphCommands, static_cast<size_t>(0));
    XCTAssertEqual(painted.retainedGlyphFailures, static_cast<size_t>(0));
    XCTAssertTrue(CGAffineTransformEqualToTransform(CGContextGetTextMatrix(context), textMatrix));
    XCTAssertTrue(CGAffineTransformEqualToTransform(CGContextGetCTM(context), transform));
    XCTAssertTrue(std::any_of(pixels.begin(), pixels.end(), [](uint8_t value) { return value != 0; }));
    const auto previousColor = graphics->getColor();
    const auto previousFont = graphics->getFont();
    graphics->setContext(nullptr);
    md::Graphics2D& canvas = *graphics;
    XCTAssertFalse(canvas.paint(plan).publishable);
    XCTAssertTrue(graphics->nativeContext() == nullptr);
    graphics->setContext(context);
    XCTAssertTrue(canvas.paint(plan).publishable);
    XCTAssertTrue(graphics->nativeContext() == context);
    XCTAssertTrue(graphics->getColor() == previousColor);
    XCTAssertTrue(graphics->getFont() == previousFont);
    XCTAssertTrue(CGAffineTransformEqualToTransform(CGContextGetTextMatrix(context), textMatrix));
    XCTAssertTrue(CGAffineTransformEqualToTransform(CGContextGetCTM(context), transform));
    md::RenderPlan rejected = *plan;
    rejected.requiresFallback = true;
    const auto beforeRejection = pixels;
    XCTAssertFalse(canvas.paint(std::make_shared<const md::RenderPlan>(rejected)).publishable);
    XCTAssertTrue(pixels == beforeRejection);
    graphics->setContext(nullptr);
    CGContextRelease(context);
}

- (void)testGraphicsPaintRejectsMissingPlanWithoutDrawing {
    CountingGraphics graphics;
    const std::shared_ptr<const md::RenderPlan> missing;
    for (const auto mode : {md::PaintMode::Draw, md::PaintMode::Validate}) {
        const auto result = graphics.paint(missing, 0.0, 0.0, nullptr, mode);
        XCTAssertFalse(result.publishable);
        XCTAssertEqual(result.mode, mode);
        XCTAssertEqual(result.publicationOutcome, md::TextPublicationOutcome::Discarded);
        XCTAssertEqual(result.stableLineFailureReason, std::string("render-plan-unavailable"));
    }
    XCTAssertEqual(graphics.stateChangeCount, static_cast<size_t>(0));
    XCTAssertEqual(graphics.glyphPaintCount, static_cast<size_t>(0));
    XCTAssertEqual(graphics.shapePaintCount, static_cast<size_t>(0));
    XCTAssertEqual(graphics.viewPaintCount, static_cast<size_t>(0));
}

- (void)testPainterPreservesFractionalRectangleCoordinates {
    auto plan = std::make_shared<md::RenderPlan>();
    plan->usesRenderTree = true;
    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawRule;
    command.payload.rect = {0.25, 1.75, 12.5, 0.4};
    command.payload.visibleRect = command.payload.rect;
    plan->commands.push_back(command);
    CountingGraphics graphics;
    XCTAssertTrue(graphics.paint(plan, 0.125, 0.25).publishable);
    XCTAssertEqual(graphics.paintedRects.size(), size_t(1));
    if (graphics.paintedRects.empty()) return;
    const auto& rect = graphics.paintedRects.front();
    XCTAssertEqualWithAccuracy(rect.x, 0.375, 1e-9);
    XCTAssertEqualWithAccuracy(rect.y, 2.0, 1e-9);
    XCTAssertEqualWithAccuracy(rect.width, 12.5, 1e-9);
    XCTAssertEqualWithAccuracy(rect.height, 0.4, 1e-9);
}

- (void)testTableBorderPreservesFractionalWidthAndAllowsZero {
    for (double border : {0.0, 0.35}) {
        auto plan = std::make_shared<md::RenderPlan>();
        plan->usesRenderTree = true;
        md::FrameRenderCommand command;
        command.type = md::FrameRenderCommandType::DrawTableCell;
        command.frameType = md::FrameTypeTableCell;
        command.payload.rect = {0.25, 1.75, 12.5, 8.5};
        command.payload.visibleRect = command.payload.rect;
        command.payload.hasTablePaintPayload = true;
        command.payload.borderWidth = border;
        plan->commands.push_back(command);
        CountingGraphics graphics;
        XCTAssertTrue(graphics.paint(plan).publishable);
        XCTAssertEqual(graphics.paintedRects.size(), border > 0 ? size_t(5) : size_t(1));
        if (border > 0 && graphics.paintedRects.size() == 5) {
            XCTAssertEqualWithAccuracy(graphics.paintedRects[1].height, border, 1e-9);
            XCTAssertEqualWithAccuracy(graphics.paintedRects[3].width, border, 1e-9);
        }
    }
}

- (void)testSharedPainterResolvesCanvasClipAtPaintOrigin {
    auto plan = std::make_shared<md::RenderPlan>();
    plan->usesRenderTree = true;
    for (double y : {10.0, 60.0}) {
        md::FrameRenderCommand command;
        command.type = md::FrameRenderCommandType::DrawRule;
        command.payload.rect = {0.0, y, 80.0, 5.0};
        command.payload.visibleRect = command.payload.rect;
        plan->commands.push_back(command);
    }
    CountingGraphics graphics;
    graphics.hasCanvasClip = true;
    graphics.canvasClip = {5.0, 67.0, 100.0, 10.0};
    const auto result = graphics.paint(plan, 5.0, 7.0);
    XCTAssertTrue(result.publishable);
    XCTAssertEqual(result.directRuleCommands, static_cast<size_t>(1));
    XCTAssertEqual(result.culledCommands, static_cast<size_t>(1));
    const md::FrameRect explicitClip = {};
    const auto empty = graphics.paint(plan, 5.0, 7.0, &explicitClip);
    XCTAssertTrue(empty.publishable);
    XCTAssertEqual(empty.paintedCommands(), static_cast<size_t>(0));
}

- (void)testLongRenderPlanOnlyPaintsCommandsIntersectingClip {
    md::RenderPlan plan;
    plan.usesRenderTree = true;
    for (size_t index = 0; index < 10000; ++index) {
        md::FrameRenderCommand command;
        command.type = md::FrameRenderCommandType::DrawText;
        command.payload.editTextData().text = "line";
        command.payload.rect = {0.0, index * 100.0, 100.0, 20.0};
        command.payload.visibleRect = command.payload.rect;
        plan.commands.push_back(std::move(command));
    }
    CountingGraphics backend;
    const md::FrameRect clip = {0.0, 500005.0, 100.0, 10.0};
    const auto result = backend.paint(std::make_shared<const md::RenderPlan>(plan), 0.0, 0.0, &clip);
    XCTAssertTrue(result.publishable);
    XCTAssertEqual(backend.textPaintCount, static_cast<size_t>(1));
    XCTAssertEqual(result.culledCommands, static_cast<size_t>(9999));

    const md::FrameRect emptyClip = {};
    const auto empty = backend.paint(std::make_shared<const md::RenderPlan>(plan), 0.0, 0.0, &emptyClip);
    XCTAssertTrue(empty.publishable);
    XCTAssertEqual(empty.paintedCommands(), static_cast<size_t>(0));
}

- (void)testPaintDamageIncludesOldAndNewPositionsAndRemovedCommands {
    md::RenderPlan previous;
    previous.layoutWidth = 320.0;
    for (size_t index = 0; index < 3; ++index) {
        md::FrameRenderCommand command;
        command.type = md::FrameRenderCommandType::DrawText;
        command.payload.editTextData().text = "stable";
        command.payload.rect = {0.0, index * 100.0, 100.0, 20.0};
        command.payload.visibleRect = command.payload.rect;
        previous.commands.push_back(command);
    }
    md::RenderPlan next = previous;
    XCTAssertEqual(next.damageFrom(previous).height, 0.0);
    next.commands.back().payload.editTextData().text = "changed";
    const md::FrameRect tail = next.damageFrom(previous);
    XCTAssertGreaterThan(tail.y, 100.0);
    next.commands.back().payload.rect.y = 300.0;
    next.commands.back().payload.visibleRect.y = 300.0;
    const md::FrameRect moved = next.damageFrom(previous);
    XCTAssertLessThanOrEqual(moved.y, 200.0);
    XCTAssertGreaterThanOrEqual(moved.y + moved.height, 320.0);
    next.commands.pop_back();
    const md::FrameRect removed = next.damageFrom(previous);
    XCTAssertLessThanOrEqual(removed.y, 200.0);
    XCTAssertGreaterThanOrEqual(removed.y + removed.height, 220.0);
    next = previous;
    next.layoutWidth = 300.0;
    XCTAssertLessThanOrEqual(next.damageFrom(previous).y, 0.0);
}

- (void)testGlyphTranslationOffsetsValidateAndInvalidateDamage {
    MarklineParam *param = [MarklineParam new];
    param.content = @"Offset validation"; param.fontName = @"PingFangSC"; param.fontSize = 14; param.maxWidth = 200;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;
    const auto source = document.document->publicationSnapshot()->plan;
    XCTAssertTrue(source->validate().ready());
    auto moved = *source;
    auto text = std::find_if(moved.commands.begin(), moved.commands.end(), [](const md::FrameRenderCommand& command) { return bool(command.payload.retainedGlyphRun); });
    XCTAssertTrue(text != moved.commands.end());
    if (text == moved.commands.end()) return;
    text->payload.glyphOffsetX = 1.0;
    XCTAssertGreaterThan(moved.damageFrom(*source).height, 0.0);
    text->payload.glyphOffsetX = std::numeric_limits<double>::quiet_NaN();
    XCTAssertFalse(moved.validate().ready());
}

- (void)testPaintDamageDetectsChangedRetainedGlyphPositions {
    md::RenderPlan previous;
    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawText;
    command.payload.editTextData().text = "glyph";
    command.payload.rect = {0.0, 100.0, 100.0, 20.0};
    command.payload.visibleRect = command.payload.rect;
    auto glyphs = std::make_shared<md::GlyphRunPaintContract>();
    glyphs->glyphs.push_back({});
    command.payload.retainedGlyphRun = glyphs;
    previous.commands.push_back(command);
    md::RenderPlan next = previous;
    auto changed = std::make_shared<md::GlyphRunPaintContract>(*glyphs);
    changed->glyphs.front().x = 10.0;
    next.commands.front().payload.retainedGlyphRun = changed;
    XCTAssertGreaterThan(next.damageFrom(previous).height, 0.0);
}

- (void)testDirtyPaintMatchesFullPaintAfterMovementAndDeletion {
    md::RenderPlan previous;
    previous.usesRenderTree = true;
    for (double y : {10.0, 80.0, 110.0}) {
        md::FrameRenderCommand command;
        command.type = md::FrameRenderCommandType::DrawRule;
        command.payload.rect = {10.0, y, 80.0, 5.0};
        command.payload.visibleRect = command.payload.rect;
        previous.commands.push_back(command);
    }
    md::RenderPlan next = previous;
    next.commands.pop_back();
    next.commands.back().payload.rect.y = 50.0;
    next.commands.back().payload.visibleRect.y = 50.0;
    std::vector<uint8_t> incremental(128 * 128 * 4, 0), full(incremental.size(), 0);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef incrementalContext = CGBitmapContextCreate(incremental.data(), 128, 128, 8, 128 * 4, space, kCGImageAlphaPremultipliedLast);
    CGContextRef fullContext = CGBitmapContextCreate(full.data(), 128, 128, 8, 128 * 4, space, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    XCTAssertTrue(incrementalContext && fullContext);
    if (!incrementalContext || !fullContext) {
        if (incrementalContext) CGContextRelease(incrementalContext);
        if (fullContext) CGContextRelease(fullContext);
        return;
    }
    const auto paint = [](CGContextRef context, const md::RenderPlan& plan) {
        md::Graphics2D_iOS graphics;
        graphics.setColor(std::make_shared<md::Color_iOS>(UIColor.blackColor.CGColor));
        graphics.setContext(context);
        const auto painted = graphics.paint(std::make_shared<const md::RenderPlan>(plan));
        graphics.setContext(nullptr);
        return painted.publishable;
    };
    XCTAssertTrue(paint(incrementalContext, previous));
    const md::FrameRect damage = next.damageFrom(previous);
    const CGRect dirty = CGRectMake(damage.x, damage.y, damage.width, damage.height);
    CGContextSaveGState(incrementalContext);
    CGContextClipToRect(incrementalContext, dirty);
    CGContextClearRect(incrementalContext, dirty);
    XCTAssertTrue(paint(incrementalContext, next));
    CGContextRestoreGState(incrementalContext);
    XCTAssertTrue(paint(fullContext, next));
    XCTAssertTrue(incremental == full);
    CGContextSaveGState(incrementalContext);
    CGContextClipToRect(incrementalContext, CGRectMake(0, 200, 128, 20));
    XCTAssertTrue(paint(incrementalContext, next));
    CGContextRestoreGState(incrementalContext);
    CGContextRelease(incrementalContext);
    CGContextRelease(fullContext);
}

- (void)testStreamTailDamageLeavesStableParagraphsOutsideDirtyRegion {
    const std::string prefix = "First stable paragraph.\n\nSecond stable paragraph.\n\nThird stable paragraph.\n\n";
    const auto previous = buildIOSSelectionDocument(prefix + "Tail", 300.0, 14.0);
    const auto next = buildIOSSelectionDocument(prefix + "Tail grows with more text.", 300.0, 14.0);
    XCTAssertTrue(previous && next);
    if (!previous || !next) return;
    const auto before = previous->getMainRenderPlan();
    const auto after = next->getMainRenderPlan();
    const md::FrameRect damage = after->damageFrom(*before);
    XCTAssertGreaterThan(damage.y, 0.0);
    CountingGraphics backend;
    const auto result = backend.paint(after, 0.0, 0.0, &damage);
    XCTAssertTrue(result.publishable);
    XCTAssertGreaterThan(result.culledCommands, static_cast<size_t>(0));
}

- (void)testPaintViewportDoesNotRetainNavigationTransitionClipping {
    MarklineParam *param = [MarklineParam new];
    param.content = [@"Viewport return: **text** and `inline code`.\n\n" stringByPaddingToLength:6000 withString:@"More text after navigation.\n\n" startingAtIndex:0];
    param.fontName = @"PingFangSC";
    param.fontSize = 14;
    param.maxWidth = 300;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 300, 220)];
    UIViewController *controller = [UIViewController new];
    window.rootViewController = controller;
    UIView *transition = [[UIView alloc] initWithFrame:CGRectMake(-90, 0, 300, 220)];
    transition.clipsToBounds = YES;
    [controller.view addSubview:transition];
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:transition.bounds];
    scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    [transition addSubview:scroll];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 300, document.height);
    [scroll addSubview:view];
    scroll.contentSize = view.bounds.size;
    window.hidden = NO;
    @try {
        for (CGFloat translation : {CGFloat(-90), CGFloat(90)}) {
            transition.frame = CGRectMake(translation, 0, 300, 220);
            scroll.contentOffset = CGPointMake(0, 1234);
            [view setNeedsLayout];
            [view layoutIfNeeded];
            UIView *surface = view.paintSurface;
            // The compositor clips the moving page; do not bake that temporary clip into its backing surface.
            XCTAssertEqualWithAccuracy(CGRectGetMinX(surface.frame), 0, 0.01);
            XCTAssertEqualWithAccuracy(CGRectGetWidth(surface.frame), 300, 0.01);
            XCTAssertEqualWithAccuracy(CGRectGetMinY(surface.bounds), 1234, 0.5);
            XCTAssertLessThanOrEqual(CGRectGetHeight(surface.bounds), 221);
            transition.frame = CGRectMake(0, 0, 300, 220);
            // Returning does not scroll or relayout the document itself.
            XCTAssertEqualWithAccuracy(CGRectGetMinX(surface.frame), 0, 0.01);
            XCTAssertEqualWithAccuracy(CGRectGetWidth(surface.frame), 300, 0.01);
        }
    } @finally { window.hidden = YES; }
}

- (void)testPaintSurfaceTracksViewportWithoutChangingDocumentCoordinates {
    MarklineParam *param = [MarklineParam new];
    NSMutableString *content = [NSMutableString string];
    for (int i = 0; i < 100; ++i) [content appendString:@"正文 viewport 😀 العربية **bold** &amp; mapping.\n\n"];
    param.content = content;
    param.fontSize = 14; param.fontName = @"PingFangSC"; param.maxWidth = 300;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0,0,300,220)];
    UIViewController *controller = [UIViewController new];
    window.rootViewController = controller;
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:window.bounds];
    scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    [controller.view addSubview:scroll];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0,0,300,document.height);
    [scroll addSubview:view]; scroll.contentSize = view.bounds.size;
    window.hidden = NO;
    @try {
        for (CGFloat offset : {CGFloat(0), CGFloat(1234), CGFloat(document.height - 220)}) {
            scroll.contentOffset = CGPointMake(0, offset);
            [view setNeedsLayout]; [view layoutIfNeeded];
            UIView *surface = view.paintSurface;
            XCTAssertNotNil(surface);
            XCTAssertLessThanOrEqual(CGRectGetHeight(surface.bounds), 221);
            XCTAssertEqualWithAccuracy(CGRectGetMinY(surface.bounds), scroll.contentOffset.y, 0.5);
            XCTAssertEqualWithAccuracy([surface convertPoint:surface.bounds.origin toView:view].y, surface.bounds.origin.y, 0.01);
            // Compare at native screen scale; 1x snapshots resample differently sized layers.
            const auto render = ^NSData *{
                [surface.layer displayIfNeeded];
                UIGraphicsBeginImageContextWithOptions(scroll.bounds.size, YES, window.screen.scale);
                [controller.view.layer renderInContext:UIGraphicsGetCurrentContext()];
                UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
                UIGraphicsEndImageContext();
                return UIImagePNGRepresentation(image);
            };
            NSData *bounded = render();
            XCTAssertGreaterThan(bounded.length, NSUInteger(1000), @"viewport contains no text at offset %g", offset);
            CGRect fullBounds = view.bounds;
            const CGFloat scale = window.screen.scale;
            fullBounds.size.height = ceil(fullBounds.size.height * scale) / scale;
            surface.frame = fullBounds; surface.bounds = fullBounds;
            [surface setNeedsDisplay];
            NSData *full = render();
            XCTAssertEqualObjects(bounded, full, @"viewport pixels differ at offset %g", offset);
            // Restore from the next genuine viewport observation.
            scroll.contentOffset = CGPointMake(0, MAX(0, offset - 1));
        }
    } @finally { window.hidden = YES; }
}

- (void)testVectorSelectionRetainsHighlightCaretAndDotColorsWithoutBitmapContents {
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0,0,160,100)];
    host.backgroundColor = UIColor.whiteColor;
    MarklineSelectView *selection = [[MarklineSelectView alloc] initWithFrame:host.bounds];
    selection.backgroundColor = UIColor.clearColor;
    [host addSubview:selection];
    [selection setValue:@YES forKey:@"hasStartCaret"];
    [selection setValue:@YES forKey:@"hasEndCaret"];
    [selection setValue:@(CGRectMake(20,30,1,18)) forKey:@"startCaretRect"];
    [selection setValue:@(CGRectMake(100,30,1,18)) forKey:@"endCaretRect"];
    [selection drawSelectedRects:@[@(CGRectMake(20,30,80,18))]];
    [host layoutIfNeeded]; [selection.layer displayIfNeeded];
    XCTAssertTrue([selection.layer isKindOfClass:CAShapeLayer.class]);
    XCTAssertNil(selection.layer.contents);
    const size_t width = 160, height = 100;
    std::vector<uint8_t> pixels(width * height * 4);
    CGColorSpaceRef color = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(pixels.data(), width, height, 8, width * 4, color, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGContextTranslateCTM(context, 0, height); CGContextScaleCTM(context, 1, -1);
    [host.layer renderInContext:context];
    const auto check = [&](int x, int y, int red, int green, int blue) {
        const auto at = (y * width + x) * 4;
        XCTAssertEqualWithAccuracy(pixels[at], red, 2);
        XCTAssertEqualWithAccuracy(pixels[at + 1], green, 2);
        XCTAssertEqualWithAccuracy(pixels[at + 2], blue, 2);
    };
    check(40,35,194,213,231); // 30% selection over white.
    check(20,27,53,114,174); // Opaque start handle.
    check(140,80,255,255,255); // Outside geometry stays clear.
    CGContextRelease(context); CGColorSpaceRelease(color);
    [selection cancelSelection];
    XCTAssertTrue(CGPathIsEmpty(((CAShapeLayer *)selection.layer).path));
}

- (void)testViewportTracksNestedScrollOffsets {
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0.0, 0.0, 320.0, 200.0)];
    UIView *content = [[UIView alloc] initWithFrame:CGRectMake(0.0, 0.0, 320.0, 10000.0)];
    [scroll addSubview:content];
    scroll.contentSize = content.bounds.size;
    scroll.contentOffset = CGPointMake(0.0, 5000.0);
    const CGRect visible = md::Graphics2D_iOS::visibleRect(content);
    XCTAssertEqualWithAccuracy(visible.origin.y, 5000.0, 0.01);
    XCTAssertEqualWithAccuracy(visible.size.height, 200.0, 0.01);
    scroll.contentOffset = CGPointMake(0.0, 7000.0);
    XCTAssertEqualWithAccuracy(md::Graphics2D_iOS::visibleRect(content).origin.y, 7000.0, 0.01);
}

- (void)testRenderPlanPainterRejectsUnstablePlanBeforePlatformPaint {
    md::RenderPlan plan;
    plan.usesRenderTree = true;
    plan.requiresFallback = true;
    plan.publicationOutcome = md::TextPublicationOutcome::Committed;

    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawText;
    command.payload.editTextData().text = "must-not-paint";
    command.payload.rect = {0.0, 0.0, 100.0, 20.0};
    command.payload.visibleRect = command.payload.rect;
    command.payload.baseline = 16.0;
    plan.commands.push_back(command);

    CountingGraphics backend;
    const md::RenderPlanPaintResult result = backend.paint(std::make_shared<const md::RenderPlan>(plan));

    XCTAssertFalse(result.stableLineReady);
    XCTAssertFalse(result.publishable);
    XCTAssertEqual(result.publicationOutcome, md::TextPublicationOutcome::Fallback);
    XCTAssertEqual(result.stableLineFailureReason, std::string("fallback-required"));
    XCTAssertEqual(backend.textPaintCount, static_cast<size_t>(0));
    XCTAssertEqual(backend.glyphPaintCount, static_cast<size_t>(0));
}

- (void)testRenderPlanRejectsNonFiniteGeometryBeforePlatformPaint {
    md::RenderPlan plan;
    plan.usesRenderTree = true;
    plan.publicationOutcome = md::TextPublicationOutcome::Committed;
    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawText;
    command.payload.editTextData().text = "invalid";
    command.payload.rect = {0.0, 0.0, std::numeric_limits<double>::quiet_NaN(), 20.0};
    command.payload.visibleRect = command.payload.rect;
    command.payload.baseline = 16.0;
    plan.commands.push_back(command);

    CountingGraphics backend;
    const md::RenderPlanPaintResult result = backend.paint(std::make_shared<const md::RenderPlan>(plan));
    XCTAssertFalse(result.publishable);
    XCTAssertEqual(result.stableLineFailureReason, std::string("render-geometry-invalid"));
    XCTAssertEqual(backend.textPaintCount, static_cast<size_t>(0));
}

- (void)testEmptyRenderPlanStillValidatesPublicationAndGeometry {
    auto plan = std::make_shared<md::RenderPlan>();
    plan->usesRenderTree = true;
    CountingGraphics graphics;
    XCTAssertTrue(plan->validate().ready());
    const auto empty = graphics.paint(plan);
    XCTAssertTrue(empty.publishable);
    XCTAssertEqual(empty.paintedCommands(), size_t(0));

    plan->requiresFallback = true;
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::FallbackRequired);
    XCTAssertFalse(graphics.paint(plan).publishable);
    plan->requiresFallback = false;
    plan->publicationOutcome = md::TextPublicationOutcome::Retry;
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::PublicationNotCommitted);
    XCTAssertFalse(graphics.paint(plan).publishable);
    plan->publicationOutcome = md::TextPublicationOutcome::Committed;
    plan->publicationReceipt.documentGeneration = 1;
    XCTAssertFalse(graphics.paint(plan).publishable);
    plan->publicationReceipt.documentGeneration = 0;
    plan->fontSize = 0;
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::InvalidGeometry);
    XCTAssertFalse(graphics.paint(plan).publishable);
    plan->fontSize = 14;
    plan->usesRenderTree = false;
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::MissingRenderTree);
    XCTAssertFalse(graphics.paint(plan).publishable);
}

- (void)testGlyphValidationDoesNotPrepareCanvasColors {
    const auto document = buildIOSSelectionDocument("Colored glyphs", 240, 16);
    XCTAssertTrue(document && document->renderPlan());
    if (!document || !document->renderPlan()) return;
    auto plan = std::make_shared<md::RenderPlan>(*document->renderPlan());
    for (auto& command : plan->commands) {
        if (!command.payload.retainedGlyphRun) continue;
        command.payload.foregroundColor.reset();
        command.payload.foregroundRGBA = 0xff123456;
        command.payload.hasForegroundColor = true;
    }
    CountingGraphics graphics;
    const auto initialColor = std::make_shared<md::Color>();
    graphics.setColor(initialColor);
    graphics.stateChangeCount = 0;
    const auto validation = graphics.paint(plan, 0, 0, nullptr, md::PaintMode::Validate);
    XCTAssertTrue(validation.publishable);
    XCTAssertGreaterThan(graphics.glyphValidationCount, size_t(0));
    XCTAssertEqual(graphics.colorQueryCount, size_t(0));
    XCTAssertEqual(graphics.stateChangeCount, size_t(0));
    XCTAssertEqual(graphics.glyphPaintCount, size_t(0));
    XCTAssertTrue(graphics.getColor() == initialColor);

    const auto drawn = graphics.paint(plan);
    XCTAssertTrue(drawn.publishable);
    XCTAssertGreaterThan(graphics.glyphPaintCount, size_t(0));
    XCTAssertGreaterThan(graphics.stateChangeCount, size_t(0));
    XCTAssertTrue(graphics.getColor() == initialColor);
}

- (void)testNativeTextPaintPreservesUnicodeTabsAndSpanBoundaries {
    for (const bool code : {false, true}) for (const bool styled : {false, true}) {
        auto plan = std::make_shared<md::RenderPlan>();
        plan->usesRenderTree = true;
        md::FrameRenderCommand command;
        command.type = md::FrameRenderCommandType::DrawText;
        command.frameType = md::FrameTypeText;
        command.payload.editTextData().text = code ? u8"甲\t😀\tZ" : u8"甲😀é";
        command.payload.semantic = code ? md::RenderSemantic::CodeBlock : md::RenderSemantic::None;
        command.payload.rect = {1.5, 2.5, 120.0, 20.0};
        command.payload.visibleRect = command.payload.rect;
        command.payload.baseline = 18.5;
        if (styled) {
            md::FrameRenderTextRun run;
            run.startByte = code ? 4 : 3;
            run.endByte = run.startByte + 4; // One emoji is two UTF-16 units.
            run.foregroundRGBA = 0xff123456;
            run.hasForegroundColor = true;
            command.payload.editTextData().textRuns.push_back(run);
            ++run.startByte; --run.endByte; // Inside UTF-8: must still be rejected.
            command.payload.editTextData().textRuns.push_back(run);
        }
        plan->commands.push_back(command);
        CountingGraphics graphics;
        const auto result = graphics.paint(plan, 3.0, 5.0);
        XCTAssertTrue(result.publishable);
        XCTAssertEqual(graphics.textPaintCount, size_t(1));
        const auto& paint = graphics.lastTextPaint;
        XCTAssertEqual(paint.text, code ? std::string(u8"甲  😀  Z") : command.payload.textData().text);
        XCTAssertEqualWithAccuracy(paint.x, 4.5, 0.001);
        XCTAssertEqualWithAccuracy(paint.baseline, 23.5, 0.001);
        XCTAssertEqual(paint.spans.size(), styled ? size_t(1) : size_t(0));
        if (styled && !paint.spans.empty()) {
            XCTAssertEqual(paint.spans[0].startUtf16, code ? size_t(3) : size_t(1));
            XCTAssertEqual(paint.spans[0].endUtf16, code ? size_t(5) : size_t(3));
            XCTAssertTrue(paint.spans[0].hasForegroundColor);
            XCTAssertEqual(paint.spans[0].foregroundRGBA, uint32_t(0xff123456));
        }
        XCTAssertEqual(plan->commands.front().payload.textData().text, command.payload.textData().text);
        XCTAssertEqual(plan->commands.front().payload.textData().textRuns.size(), styled ? size_t(2) : size_t(0));
    }
}

- (void)testRetainedGlyphFailureNeverReentersNativeTextPainting {
    const auto document = buildIOSSelectionDocument("Retained glyph contract", 240, 16);
    const auto plan = document ? document->renderPlan() : nullptr;
    XCTAssertTrue(plan != nullptr);
    if (!plan) return;
    for (const auto mode : {md::PaintMode::Validate, md::PaintMode::Draw}) {
        CountingGraphics graphics;
        graphics.rejectGlyphs = true;
        const auto result = graphics.paint(plan, 0, 0, nullptr, mode);
        XCTAssertFalse(result.publishable);
        XCTAssertGreaterThan(result.retainedGlyphFailures, size_t(0));
        XCTAssertEqual(result.plainTextFallbackCommands, size_t(0));
        XCTAssertEqual(graphics.textPaintCount, size_t(0));
    }
    auto invalid = std::make_shared<md::RenderPlan>(*plan);
    for (auto& command : invalid->commands) if (command.payload.retainedGlyphRun) command.payload.editTextData().glyphSchemaVersion = md::kGlyphPaintSchemaVersion + 1;
    CountingGraphics graphics;
    const auto rejected = graphics.paint(invalid);
    XCTAssertFalse(rejected.publishable);
    XCTAssertEqual(graphics.textPaintCount, size_t(0));
}

- (void)testIOSPaintOwnsViewMountTransaction {
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0.0, 0.0, 120.0, 80.0)];
    ViewRenderBlock render = ^UIView *(NSDictionary *, double width, double height, double) {
        return [[UIView alloc] initWithFrame:CGRectMake(0.0, 0.0, width, height)];
    };
    const auto view = std::make_shared<md::View_iOS>(40.0, 20.0, 0.0, render, @{});
    md::Graphics2D_iOS graphics;
    graphics.parentView = host;
    md::RenderPlan plan;
    plan.usesRenderTree = true;
    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawCustomView;
    command.frameType = md::FrameTypeCustomView;
    command.payload.rect = {12.0, 10.0, 40.0, 20.0};
    command.payload.visibleRect = command.payload.rect;
    command.payload.platformView = view;
    plan.commands.push_back(command);

    UIGraphicsBeginImageContextWithOptions(host.bounds.size, NO, 1.0);
    CGContextRef context = UIGraphicsGetCurrentContext();
    XCTAssertTrue(context != nullptr);
    if (!context) {
        UIGraphicsEndImageContext();
        return;
    }
    graphics.setColor(std::make_shared<md::Color_iOS>(UIColor.blackColor.CGColor));
    graphics.setContext(context);
    md::Graphics2D& canvas = graphics;
    XCTAssertTrue(canvas.paint(std::make_shared<const md::RenderPlan>(plan)).publishable);
    UIView *nativeView = (__bridge UIView *)view->getNativeView();
    XCTAssertEqual(nativeView.superview, host);
    XCTAssertEqual(host.subviews.count, static_cast<NSUInteger>(1));
    const CGRect committedFrame = nativeView.frame;
    plan.requiresFallback = true;
    XCTAssertFalse(canvas.paint(std::make_shared<const md::RenderPlan>(plan)).publishable);
    XCTAssertEqual(nativeView.superview, host);
    XCTAssertTrue(CGRectEqualToRect(nativeView.frame, committedFrame));
    XCTAssertEqual(host.subviews.count, NSUInteger(1));
    plan.requiresFallback = false;
    const auto missing = canvas.paint({});
    XCTAssertFalse(missing.publishable);
    XCTAssertEqual(missing.stableLineFailureReason, std::string("render-plan-unavailable"));
    XCTAssertEqual(nativeView.superview, host);
    XCTAssertTrue(graphics.nativeContext() == context);
    graphics.setContext(nullptr);
    XCTAssertFalse(canvas.paint(std::make_shared<const md::RenderPlan>(plan)).publishable);
    XCTAssertEqual(nativeView.superview, host);
    XCTAssertTrue(graphics.nativeContext() == nullptr);
    plan.commands.clear();
    graphics.setContext(context);
    XCTAssertTrue(canvas.paint(std::make_shared<const md::RenderPlan>(plan)).publishable);
    XCTAssertNil(nativeView.superview);
    XCTAssertEqual(host.subviews.count, static_cast<NSUInteger>(0));
    graphics.setContext(nullptr);
    UIGraphicsEndImageContext();
}

- (void)testIOSPaintingRetainsPlanWhenCustomViewReplacesHostSnapshot {
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 120, 80)];
    __block std::shared_ptr<const md::RenderPlan> current;
    __block std::weak_ptr<const md::RenderPlan> previous;
    __block bool retainedDuringCallback = false;
    ViewRenderBlock render = ^UIView *(NSDictionary *, double width, double height, double) {
        current.reset();
        retainedDuringCallback = !previous.expired();
        return [[UIView alloc] initWithFrame:CGRectMake(0, 0, width, height)];
    };
    auto plan = std::make_shared<md::RenderPlan>();
    plan->usesRenderTree = true;
    md::FrameRenderCommand custom;
    custom.type = md::FrameRenderCommandType::DrawCustomView;
    custom.frameType = md::FrameTypeCustomView;
    custom.payload.rect = {0, 0, 40, 20};
    custom.payload.visibleRect = custom.payload.rect;
    custom.payload.platformView = std::make_shared<md::View_iOS>(40, 20, 0, render, @{});
    plan->commands.push_back(custom);
    custom.payload.platformView.reset();
    md::FrameRenderCommand rule;
    rule.type = md::FrameRenderCommandType::DrawRule;
    rule.payload.rect = {0, 25, 80, 0.5};
    rule.payload.visibleRect = rule.payload.rect;
    plan->commands.push_back(rule);
    current = plan;
    previous = current;
    plan.reset();
    md::Graphics2D_iOS graphics;
    graphics.parentView = host;
    UIGraphicsBeginImageContextWithOptions(host.bounds.size, NO, 1.0);
    CGContextRef context = UIGraphicsGetCurrentContext();
    XCTAssertTrue(context != nullptr);
    if (context) {
        graphics.setContext(context);
        const auto painted = graphics.paint(current);
        XCTAssertTrue(painted.publishable);
        XCTAssertTrue(retainedDuringCallback);
        XCTAssertFalse(current);
        XCTAssertTrue(previous.expired());
        XCTAssertEqual(painted.directRuleCommands, size_t(1));
        graphics.setContext(nullptr);
    }
    UIGraphicsEndImageContext();
}

- (void)testCustomViewCommandOwnsPlacementAndPlatformMounting {
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0.0, 0.0, 320.0, 240.0)];
    ViewRenderBlock render = ^UIView *(NSDictionary *, double width, double height, double) {
        return [[UIView alloc] initWithFrame:CGRectMake(0.0, 0.0, width, height)];
    };
    const std::shared_ptr<md::View_iOS> view = std::make_shared<md::View_iOS>(80.0, 40.0, 0.0, render, @{});
    const std::shared_ptr<md::Graphics2D_iOS> graphics = std::make_shared<md::Graphics2D_iOS>();
    graphics->parentView = host;

    md::RenderPlan plan;
    plan.usesRenderTree = true;
    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawCustomView;
    command.frameType = md::FrameTypeCustomView;
    command.payload.rect = {12.0, 34.0, 80.0, 40.0};
    command.payload.visibleRect = command.payload.rect;
    command.payload.platformView = view;
    plan.commands.push_back(command);

    UIGraphicsBeginImageContextWithOptions(host.bounds.size, NO, 1.0);
    CGContextRef context = UIGraphicsGetCurrentContext();
    XCTAssertTrue(context != nullptr);
    if (!context) {
        UIGraphicsEndImageContext();
        return;
    }
    graphics->setContext(context);
    const auto validation = graphics->paint(std::make_shared<const md::RenderPlan>(plan), 3.0, 5.0, nullptr, md::PaintMode::Validate);
    XCTAssertTrue(validation.publishable);
    XCTAssertEqual(host.subviews.count, static_cast<NSUInteger>(0));
    const md::RenderPlanPaintResult result = graphics->paint(std::make_shared<const md::RenderPlan>(plan), 3.0, 5.0);

    UIView *nativeView = (__bridge UIView *)view->getNativeView();
    XCTAssertTrue(result.publishable);
    XCTAssertEqual(result.directCustomViewCommands, static_cast<size_t>(1));
    XCTAssertEqual(nativeView.superview, host);
    XCTAssertEqualWithAccuracy(nativeView.frame.origin.x, 15.0, 0.01);
    XCTAssertEqualWithAccuracy(nativeView.frame.origin.y, 39.0, 0.01);
    XCTAssertEqualWithAccuracy(nativeView.frame.size.width, 80.0, 0.01);
    XCTAssertEqualWithAccuracy(nativeView.frame.size.height, 40.0, 0.01);

    const md::FrameRect emptyClip = {};
    const auto clipped = graphics->paint(std::make_shared<const md::RenderPlan>(plan), 3.0, 5.0, &emptyClip);
    XCTAssertTrue(clipped.publishable);
    XCTAssertEqual(nativeView.superview, host);

    plan.requiresFallback = true;
    XCTAssertFalse(graphics->paint(std::make_shared<const md::RenderPlan>(plan)).publishable);
    XCTAssertEqual(nativeView.superview, host);
    XCTAssertTrue(CGRectEqualToRect(nativeView.frame, CGRectMake(15, 39, 80, 40)));
    graphics->setContext(nullptr);
    UIGraphicsEndImageContext();
}

- (void)testFontInterfaceAndShapingProviderShareOneCatalogGeneration {
    const uint64_t before = md::PlatformFontProvider::currentGeneration();
    md::PlatformFontProvider::registerFamily("MarklineUnifiedFontTest", "Helvetica", "Helvetica-Bold", "Helvetica-Bold");
    const uint64_t registered = md::PlatformFontProvider::currentGeneration();
    XCTAssertGreaterThan(registered, before);

    const std::shared_ptr<md::Font_iOS> font = std::make_shared<md::Font_iOS>("MarklineUnifiedFontTest", md::Font::BOLD, 14);
    XCTAssertTrue(font->nativeFont() != nullptr);
    if (font->nativeFont()) {
        NSString *postScriptName = (NSString *)CFBridgingRelease(CTFontCopyPostScriptName(font->nativeFont()));
        XCTAssertEqualObjects(postScriptName, @"Helvetica-Bold");
    }

    md::PlatformFontProvider::registerFamily("MarklineUnifiedFontTest", "Helvetica", "Helvetica-Bold", "Helvetica-Bold");
    XCTAssertEqual(md::PlatformFontProvider::currentGeneration(), registered);

    md::PlatformFontProvider::registerFamily("MarklineSyntheticItalicTest", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    CTFontRef italic = md::PlatformFontProvider::createFont("MarklineSyntheticItalicTest", md::Font::ITALIC, 14);
    XCTAssertTrue(italic != nullptr);
    if (italic) {
        const bool hasItalicTrait = (CTFontGetSymbolicTraits(italic) & kCTFontItalicTrait) != 0;
        const CGAffineTransform matrix = CTFontGetMatrix(italic);
        XCTAssertTrue(hasItalicTrait || std::abs(matrix.c) > 0.01);
        CFRelease(italic);
    }
}

- (void)testCoreTextCoverageAvoidsLoadingFullFontCollections {
    md::PlatformFontProvider::clearCache();
    md::PlatformFontCoverageRequest request;
    request.font.kind = md::PlatformFontBridgeKind::IOSCoreText;
    request.font.familyName = "System";
    request.font.fontSize = 14;
    request.font.fontGeneration = md::PlatformFontProvider::currentGeneration();
    request.codePoint = 0x1F600;
    request.script = "Zsye";

    const md::PlatformFontCoverageResult coverage = md::PlatformFontProvider::coverageProvider()(request);
    XCTAssertTrue(coverage.covered);
    XCTAssertFalse(coverage.resolvedFamilyName.empty());
    const md::CoreTextFontDataCacheStats coverageStats = md::PlatformFontProvider::cacheStats();
    XCTAssertEqual(coverageStats.loads, static_cast<size_t>(0));
    XCTAssertEqual(coverageStats.loadedBytes, static_cast<size_t>(0));

    request.font.familyName = coverage.resolvedFamilyName;
    const md::HarfBuzzFontBlob blob = md::PlatformFontProvider::blobProvider()(request.font);
    XCTAssertTrue(blob.isValid());
    XCTAssertLessThan(blob.byteSize(), static_cast<size_t>(32 * 1024 * 1024));
    XCTAssertTrue(md::adapters::harfBuzzFaceCoversCodePoint(blob.face, request.codePoint));
    XCTAssertFalse(blob.fingerprint.empty());
    const auto repeated = md::PlatformFontProvider::blobProvider()(request.font);
    XCTAssertTrue(blob.sharesBackingWith(repeated));
    XCTAssertEqual(blob.fingerprint, repeated.fingerprint);
    XCTAssertTrue(blob.horizontalAdvances == repeated.horizontalAdvances);
    auto uncachedFingerprint = blob;
    uncachedFingerprint.fingerprint.clear();
    // Table-backed providers must supply identity; a face alone cannot be hashed as bytes.
    XCTAssertFalse(uncachedFingerprint.isValid());
    XCTAssertTrue(md::HarfBuzzShapingRequest::computeFontBlobFingerprint(uncachedFingerprint).empty());
}

- (void)testExplicitFontCacheClearInvalidatesBindingsAndRebuildsEmoji {
    const std::string text = u8"cached emoji 😀👍🏽";
    const auto oldDocument = buildIOSSelectionDocument(text, 390, 16);
    XCTAssertTrue(oldDocument != nullptr);
    if (!oldDocument) return;
    const uint64_t generation = md::PlatformFontProvider::currentGeneration();
    md::PlatformFontProvider::clearCache();
    XCTAssertGreaterThan(md::PlatformFontProvider::currentGeneration(), generation);
    const auto document = buildIOSSelectionDocument(text, 390, 16);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    size_t resolvedCount = 0;
    for (const auto& item : document->getRenderTree()->queryIndex()) {
        if (!item.textData().containsColorGlyphs || !item.retainedGlyphRun) continue;
        XCTAssertEqual(item.textData().fontGeneration, md::PlatformFontProvider::currentGeneration());
        const auto resolved = md::PlatformFontProvider::glyphFontResolver()(item.textData().stableFontId, item.textData().fontSize, item.textData().fontGeneration);
        XCTAssertTrue(resolved.font != nullptr);
        if (resolved.font) {
            CFRelease(resolved.font);
            ++resolvedCount;
        }
    }
    XCTAssertGreaterThan(resolvedCount, size_t(0));
}

- (void)testExtendedGrammarReachesRenderTreeAndRenderPlan {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    if (!plistPath) {
        plistPath = [[NSBundle bundleForClass:[self class]] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    }
    XCTAssertNotNil(plistPath);
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)24);

    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    for (NSUInteger index = 0; index < fixtures.count; ++index) {
        const std::string source = [fixtures[index] UTF8String];
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        builder.parse(source);
        const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
        const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
        XCTAssertTrue(tree != nullptr, @"fixture %lu did not build a RenderTree", (unsigned long)index);
        XCTAssertTrue(tree->layoutRoot() != nullptr, @"fixture %lu did not build a RenderNode root", (unsigned long)index);
        XCTAssertEqual(tree->layoutRoot()->kind(), md::RenderNodeKind::Document, @"fixture %lu did not preserve Document RenderNode", (unsigned long)index);

        const md::RenderPlan plan = tree->buildRenderPlan();
        XCTAssertFalse(plan.commands.empty(), @"fixture %lu produced an empty RenderPlan", (unsigned long)index);
        XCTAssertTrue(plan.validate().ready(), @"fixture %lu requested a fallback renderer", (unsigned long)index);
    }
}

- (void)testEmptyMarkdownBuildsAValidZeroHeightPublication {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("");

    XCTAssertTrue(builder.parsedDocumentReady());
    const std::shared_ptr<md::RenderDocument> document = builder.buildParsed();
    XCTAssertTrue(document != nullptr);
    XCTAssertTrue(document && document->renderPlan() && document->renderPlan()->validate().ready());
    if (document) {
        XCTAssertEqual(document->getDocumentWidth(), 320);
        XCTAssertEqual(document->getDocumentHeight(), 0);
    }
    XCTAssertTrue([MarklineEngine canParseMarkdown:@""]);
}

- (void)testEveryExtendedGrammarFixtureFitsPublishedDocumentHeight {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    if (!plistPath) {
        plistPath = [[NSBundle bundleForClass:[self class]] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    }
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)24);

    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    for (NSUInteger index = 0; index < fixtures.count; ++index) {
        MarklineParam *param = [[MarklineParam alloc] init];
        param.maxWidth = 320.0;
        param.fontSize = 14.0;
        param.lineSpace = 0.2;
        param.fontName = @"PingFangSC";
        param.align = MarklineAlignLeft;
        param.content = fixtures[index];
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document, @"fixture %lu did not build a document", (unsigned long)index);
        XCTAssertTrue(document.document != nullptr, @"fixture %lu did not publish a C++ RenderDocument", (unsigned long)index);
        if (!document || !document.document) continue;

        const double publishedHeight = document.height;
        const auto tree = document.document->getRenderTree();
        XCTAssertTrue(tree != nullptr && tree->layoutRoot() != nullptr);
        if (tree && tree->layoutRoot()) {
            XCTAssertLessThanOrEqual(
                tree->layoutRoot()->rect().height,
                publishedHeight + 0.5,
                @"fixture %lu root exceeds published height", (unsigned long)index);
        }
        for (const auto& command : document.document->renderPlan()->commands) {
            const md::FrameRect& rect = command.payload.visibleRect;
            if (rect.width <= 0.0 || rect.height <= 0.0) continue;
            XCTAssertGreaterThanOrEqual(rect.y + 0.01, 0.0, @"fixture %lu has content above its document", (unsigned long)index);
            XCTAssertLessThanOrEqual(rect.y + rect.height, publishedHeight + 0.5, @"fixture %lu clips its last visible command", (unsigned long)index);
        }
    }
}

- (void)testOrderedListsPreserveStartDelimiterAndMeasuredMarkerGeometry {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("7) Seven\n"
        "8) Eight\n\n"
        "    3) Nested three\n"
        "    4) Nested four\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    std::vector<md::FrameRenderPayload> markers;
    std::vector<md::FrameRenderPayload> text;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type != md::FrameRenderCommandType::DrawText) continue;
        if (command.payload.semantic == md::RenderSemantic::ListMarker) {
            markers.push_back(command.payload);
        } else {
            text.push_back(command.payload);
        }
    }

    XCTAssertEqual(markers.size(), static_cast<size_t>(4));
    if (markers.size() != 4) return;
    XCTAssertTrue(markers[0].textData().text == "7) ");
    XCTAssertTrue(markers[1].textData().text == "8) ");
    XCTAssertTrue(markers[2].textData().text == "3) ");
    XCTAssertTrue(markers[3].textData().text == "4) ");
    for (const auto& marker : markers) {
        XCTAssertGreaterThan(marker.rect.width, 0.0);
        const auto body = std::find_if(text.begin(), text.end(), [&](const md::FrameRenderPayload& candidate) { return std::abs(candidate.baseline - marker.baseline) <= 0.5; });
        XCTAssertTrue(body != text.end());
        if (body != text.end()) {
            XCTAssertGreaterThanOrEqual(body->rect.x + 0.5, marker.rect.x + marker.rect.width);
        }
    }
}

- (void)testTaskListRowIsInteractiveAndKeepsExactActionRange {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("- [x] done\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto tree = document->getRenderTree();
    XCTAssertTrue(tree != nullptr);
    if (!tree) return;

    const auto marker = std::find_if(document->renderPlan()->commands.begin(), document->renderPlan()->commands.end(), [](const md::FrameRenderCommand& command) {
            return command.payload.semantic == md::RenderSemantic::ListMarker;
        });
    XCTAssertTrue(marker != document->renderPlan()->commands.end());
    if (marker == document->renderPlan()->commands.end()) return;
    XCTAssertEqual(marker->payload.textData().text, std::string(u8"\u2611\uFE0E "));
    const md::FrameRenderItem* markerFragment = tree->fragment(marker->fragmentId);
    XCTAssertTrue(markerFragment != nullptr);
    if (!markerFragment) return;
    XCTAssertEqual(markerFragment->sourceRange.start, 3);
    XCTAssertEqual(markerFragment->sourceRange.end, 4);

    const auto task = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& item) {
            return item.role == md::HitRegionRoleTask;
        });
    XCTAssertTrue(task != tree->queryIndex().end());
    if (task == tree->queryIndex().end()) return;
    XCTAssertGreaterThan(task->rect.width, marker->payload.visibleRect.width);
    XCTAssertTrue(task->sourceRange.isValid());
    XCTAssertLessThanOrEqual(task->sourceRange.start, 3);
    XCTAssertGreaterThanOrEqual(task->sourceRange.end, 4);

    const auto event = document->createActivateEvent(task->rect.x + task->rect.width * 0.75, task->rect.y + task->rect.height * 0.5);
    XCTAssertTrue(event != nullptr);
    if (!event) return;
    XCTAssertEqual(event->target().role(), md::HitRegionRoleTask);
    XCTAssertEqual(event->target().taskMark(), std::string("x"));
    XCTAssertEqual(event->target().sourceRange().start, 3);
    XCTAssertEqual(event->target().sourceRange().end, 4);
}

- (void)testListParagraphUsesTransactionLayoutAfterMarkerMeasurement {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("PingFangSC", 14));
    builder.parse("12. A long list item that must wrap through the paragraph transaction "
        "after the ordered marker has been measured.\n");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);
    if (!tree || !tree->layoutRoot()) return;

    const md::ParagraphRenderNode* paragraph = nullptr;
    std::function<void(const md::RenderNode&)> findParagraph = [&](const md::RenderNode& object) {
            if (!paragraph && object.kind() == md::RenderNodeKind::Paragraph) {
                paragraph = static_cast<const md::ParagraphRenderNode*>(&object);
            }
            for (const auto& child : object.children()) {
                if (child) findParagraph(*child);
            }
        };
    findParagraph(*tree->layoutRoot());
    XCTAssertTrue(paragraph != nullptr);
    XCTAssertTrue(paragraph && paragraph->usesTransactionLayout());

    const md::RenderPlan plan = tree->buildRenderPlan();
    const auto marker = std::find_if(plan.commands.begin(), plan.commands.end(), [](const md::FrameRenderCommand& command) {
            return command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::ListMarker;
        });
    XCTAssertTrue(marker != plan.commands.end());
    if (marker == plan.commands.end()) return;

    std::set<int> textBaselines;
    for (const auto& command : plan.commands) {
        if (command.type != md::FrameRenderCommandType::DrawText || command.payload.semantic == md::RenderSemantic::ListMarker) continue;
        XCTAssertGreaterThanOrEqual(command.payload.rect.x + 0.5, marker->payload.rect.x + marker->payload.rect.width);
        XCTAssertLessThanOrEqual(command.payload.rect.x + command.payload.rect.width, param->maxWidth + 0.5);
        textBaselines.insert(static_cast<int>(std::lround(command.payload.baseline)));
    }
    XCTAssertGreaterThan(textBaselines.size(), static_cast<size_t>(1));
}

- (void)testLongLinkIndexPreservesCompleteLabelAndInheritedMetadata {
    md::ContainerRenderNode root(md::RenderNodeKind::Document);
    root.setNodeIdentity(1, -1);
    root.setSourceRange({0, 4096});
    root.setInteraction(md::HitRegionRoleLink, "https://example.com", {}, "link-owner");
    auto content = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{4096, 4096, 20});
    content->setNodeIdentity(2, 1);
    content->setRect({0, 0, 4096, 20});
    std::vector<md::FrameRenderItem> fragments;
    for (int index = 0; index < 4096; ++index) {
        md::FrameRenderItem item;
        item.type = md::FrameTypeInline;
        item.editTextData().text = "x";
        item.rect = {static_cast<double>(index), 0, 1, 20};
        item.sourceRange = {index, index + 1};
        fragments.push_back(std::move(item));
    }
    fragments[2048].accessibilityLabel = "image";
    content->setLocalRenderItems(std::move(fragments));
    root.appendChild(std::move(content));
    const auto snapshot = md::RenderSnapshot::build(root);
    XCTAssertEqual(snapshot->interactionRegions().size(), static_cast<size_t>(4096));
    md::EventTarget target;
    md::EventPath path;
    XCTAssertTrue(snapshot->targetForIdentifier(1, target, path));
    const std::string label = std::string(2048, 'x') + "image" + std::string(2047, 'x');
    XCTAssertEqual(target.label(), label);
    XCTAssertEqual(target.sourceRange().start, 0);
    XCTAssertEqual(target.sourceRange().end, 4096);
    for (const auto& region : snapshot->interactionRegions()) {
        const auto& fragment = snapshot->fragments()[region.fragmentIndex];
        XCTAssertEqual(fragment.interactionTargetId, 1);
        XCTAssertEqual(fragment.interactionOwnerId, std::string("link-owner"));
        XCTAssertEqual(fragment.role, md::HitRegionRoleLink);
        XCTAssertEqual(fragment.url, std::string("https://example.com"));
    }
    const auto hit = snapshot->hitTest(2048.5, 10);
    XCTAssertTrue(hit.hasTarget);
    XCTAssertEqual(hit.target.label(), label);
    XCTAssertEqual(hit.raw.sourceRange.start, 2048);
}

- (void)testInteractionIndexValidatesTargetRangeAndPreservesExplicitFragmentRole {
    for (int scenario = 0; scenario < 3; ++scenario) {
        md::ContainerRenderNode root(md::RenderNodeKind::Document);
        root.setNodeIdentity(1, -1);
        // A valid interaction range wins over the node range; neither range is required on the fragment.
        if (scenario != 2) root.setSourceRange({0, 10});
        root.setInteraction(md::HitRegionRoleTask, "task-url", scenario == 1 ? md::SourceRange{20, 30} : md::SourceRange{}, "task-owner", "checked");
        auto content = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{10, 10, 20});
        content->setNodeIdentity(2, 1);
        content->setRect({0, 0, 10, 20});
        md::FrameRenderItem item;
        item.type = md::FrameTypeInline;
        item.rect = {0, 0, 5, 20};
        item.editTextData().text = "a";
        md::FrameRenderItem explicitItem = item;
        explicitItem.rect.x = 5;
        explicitItem.role = md::HitRegionRoleImage;
        explicitItem.url = "image-url";
        explicitItem.taskMark = "explicit";
        explicitItem.interactionOwnerId = "task-owner";
        content->setLocalRenderItems({item, explicitItem});
        root.appendChild(std::move(content));
        const auto snapshot = md::RenderSnapshot::build(root);
        XCTAssertEqual(snapshot->interactionRegions().size(), static_cast<size_t>(scenario == 2 ? 0 : 2));
        const auto hit = snapshot->hitTest(2, 10);
        XCTAssertEqual(hit.hasTarget, scenario != 2);
        if (scenario == 2) continue;
        XCTAssertEqual(hit.target.sourceRange().start, scenario == 0 ? 0 : 20);
        XCTAssertEqual(hit.target.label(), std::string("aa"));
        const auto& inherited = snapshot->fragments()[snapshot->interactionRegions()[0].fragmentIndex];
        const auto& explicitFragment = snapshot->fragments()[snapshot->interactionRegions()[1].fragmentIndex];
        XCTAssertEqual(inherited.role, md::HitRegionRoleTask);
        XCTAssertEqual(inherited.taskMark, std::string("checked"));
        XCTAssertEqual(inherited.url, std::string("task-url"));
        XCTAssertEqual(explicitFragment.role, md::HitRegionRoleImage);
        XCTAssertEqual(explicitFragment.url, std::string("image-url"));
        XCTAssertEqual(explicitFragment.taskMark, std::string("explicit"));
    }
}

- (void)testRenderObjectCloneCopiesSubtreeAndResetsNodeIdentities {
    md::ContainerRenderNode root(md::RenderNodeKind::Document);
    root.setNodeIdentity(1, -1);
    root.setStableNodeId("root");
    auto cell = std::make_unique<md::TableCellRenderNode>(md::Align::Right);
    cell->setNodeIdentity(2, 1);
    cell->setStableNodeId("cell");
    auto text = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{30, 30, 20, 12, 8});
    text->setNodeIdentity(3, 2);
    text->setStableNodeId("text");
    text->setText("original");
#if defined(DEBUG) && DEBUG
    text->setStyleToken("bold");
#endif
    text->addFontStyle(md::Font::BOLD);
    text->setSemantic(md::RenderSemantic::InlineCode);
    text->setForegroundColor(uint32_t(0xff112233));
    text->setSourceRange({4, 12});
    text->setInteraction(md::HitRegionRoleLink, "https://example.com", {}, "link-owner");
    md::FrameRenderItem local;
    local.editTextData().text = "local";
    text->setLocalRenderItems({local});
    cell->appendChild(std::move(text));
    root.appendChild(std::move(cell));
    md::LayoutContext context;
    context.constraints.maxWidth = 100.0;
    root.measure(context);
    root.layout(context);
    root.setReusesCommittedLayout(true);

    const auto clone = root.clone();
    XCTAssertEqual(clone->kind(), md::RenderNodeKind::Document);
    XCTAssertTrue(clone->reusesCommittedLayout());
    XCTAssertEqual(clone->children().size(), size_t(1));
    const auto* clonedCell = dynamic_cast<const md::TableCellRenderNode*>(clone->children().front().get());
    XCTAssertTrue(clonedCell != nullptr);
    if (!clonedCell) return;
    XCTAssertEqual(clonedCell->alignment(), md::Align::Right);
    XCTAssertEqual(clonedCell->children().size(), size_t(1));
    const md::RenderNode* original = &root;
    const md::RenderNode* copied = clone.get();
    for (int depth = 0; depth < 3; ++depth) {
        XCTAssertTrue(original != copied);
        XCTAssertEqual(copied->nodeId(), -1);
        XCTAssertEqual(copied->parentNodeId(), -1);
        XCTAssertEqual(copied->stableNodeId(), original->stableNodeId());
        XCTAssertEqual(copied->text(), original->text());
#if defined(DEBUG) && DEBUG
        XCTAssertEqual(copied->styleToken(), original->styleToken());
#endif
        XCTAssertEqual(copied->semantic(), original->semantic());
        XCTAssertEqual(copied->url(), original->url());
        XCTAssertEqual(copied->hasResolvedEnvironment(), original->hasResolvedEnvironment());
        XCTAssertEqualWithAccuracy(copied->rect().width, original->rect().width, 0.001);
        XCTAssertEqualWithAccuracy(copied->rect().height, original->rect().height, 0.001);
        XCTAssertEqualWithAccuracy(copied->baseline(), original->baseline(), 0.001);
        if (depth < 2) {
            original = original->children().front();
            copied = copied->children().front();
        }
    }
    XCTAssertTrue(copied->hasForegroundColor());
    XCTAssertEqual(copied->foregroundRGBA(), uint32_t(0xff112233));
    XCTAssertEqual(copied->sourceRange().start, 4);
    XCTAssertEqual(copied->sourceRange().end, 12);
    XCTAssertEqual(copied->interaction().ownerId(), std::string("link-owner"));
    XCTAssertEqual(copied->localRenderItems().front().textData().text, std::string("local"));
    clone->children().front()->children().front()->setText("changed");
    XCTAssertEqual(original->text(), std::string("original"));
    XCTAssertEqual(root.children().front()->children().front()->nodeId(), 3);
}

- (void)testRenderObjectProjectionKeepsDefaultsAndInheritedStyle {
    md::LeafRenderNode object({30, 30, 20, 12, 8}, md::RenderNodeKind::Text);
    object.setNodeIdentity(7, 3);
    object.setText("sample");
#if defined(DEBUG) && DEBUG
    object.setStyleToken("bold");
#endif
    object.addFontStyle(md::Font::BOLD);
    object.setSourceRange({2, 8});
    object.setInteraction(md::HitRegionRoleLink, "https://example.com", {}, "link-owner");
    md::LayoutContext context;
    context.fontName = "Menlo";
    context.fontSize = 18.0;
    object.measure(context);
    object.layout(context);
    object.setBaseline(12.0);
    const md::FrameRect rect{40, 60, 30, 20};
    const auto item = object.renderItem(rect, 11, 5, "heading.2");
    XCTAssertEqual(item.id, 11);
    XCTAssertEqual(item.parentId, -1);
    XCTAssertEqual(item.nodeId, 7);
    XCTAssertEqual(item.type, md::FrameTypeText);
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(item.styleToken, std::string("heading.2.bold"));
#endif
    XCTAssertEqual(item.textData().fontName, std::string("Menlo"));
    XCTAssertEqualWithAccuracy(item.textData().fontSize, 18.0, 0.001);
    XCTAssertEqualWithAccuracy(item.baseline, 72.0, 0.001);
    XCTAssertEqual(item.accessibilityLabel, std::string("sample"));
    XCTAssertFalse(item.hasForegroundColor);
    XCTAssertEqual(item.foregroundRGBA, uint32_t(0));
    XCTAssertEqual(item.interactionOwnerId, std::string("link-owner"));
    const auto local = object.renderLocalItem(rect, {}, 11, 5, "heading.2");
    XCTAssertEqual(local.id, item.id);
    XCTAssertEqual(local.parentId, item.parentId);
    XCTAssertEqual(local.nodeId, item.nodeId);
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(local.styleToken, item.styleToken);
#endif
    XCTAssertEqual(local.url, item.url);
    XCTAssertEqual(local.textData().text, item.textData().text);
    XCTAssertEqualWithAccuracy(local.rect.x, 40.0, 0.001);
    XCTAssertEqualWithAccuracy(local.baseline, 72.0, 0.001);
    XCTAssertEqual(local.sourceRange.start, 2);
    XCTAssertEqual(local.sourceRange.end, 8);
    XCTAssertTrue(local.accessibilityLabel.empty());
}

- (void)testLocalRenderItemKeepsExplicitOverridesAndOffsetsOnce {
    md::LeafRenderNode object({30, 30, 20});
    object.setNodeIdentity(7, 3);
    object.setText("object");
    object.setBaseline(12.0);
    object.setForegroundColor(uint32_t(0xff112233));
    object.setBackgroundColor(uint32_t(0xff445566));
    md::FrameRenderItem local;
    local.id = 101;
    local.parentId = 100;
    local.nodeId = 99;
    local.type = md::FrameTypeCode;
    local.rect = {3, 4, 10, 8};
    local.baseline = 6.0;
    local.paintOrder = 17;
    local.editTextData().text = "local";
    local.accessibilityLabel = "label";
#if defined(DEBUG) && DEBUG
    local.styleToken = "code.inline";
#endif
    local.semantic = md::RenderSemantic::InlineCode;
    local.editTextData().fontName = "explicit-font";
    local.editTextData().fontSize = 9.0;
    local.foregroundRGBA = 0;
    local.hasForegroundColor = true;
    local.sourceRange = {20, 25};
    const auto item = object.renderLocalItem({40, 60, 30, 20}, local, 11, 5, "heading.2");
    XCTAssertEqual(item.id, 101);
    XCTAssertEqual(item.parentId, 100);
    XCTAssertEqual(item.nodeId, 7);
    XCTAssertEqual(item.type, md::FrameTypeCode);
    XCTAssertEqual(item.paintOrder, 17);
    XCTAssertEqual(item.textData().text, std::string("local"));
    XCTAssertEqual(item.accessibilityLabel, std::string("label"));
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(item.styleToken, std::string("code.inline"));
#endif
    XCTAssertEqual(item.semantic, md::RenderSemantic::InlineCode);
    XCTAssertEqual(item.textData().fontName, std::string("explicit-font"));
    XCTAssertEqualWithAccuracy(item.textData().fontSize, 9.0, 0.001);
    XCTAssertEqualWithAccuracy(item.rect.x, 43.0, 0.001);
    XCTAssertEqualWithAccuracy(item.rect.y, 64.0, 0.001);
    XCTAssertEqualWithAccuracy(item.rect.width, 10.0, 0.001);
    XCTAssertEqualWithAccuracy(item.baseline, 66.0, 0.001);
    XCTAssertEqual(item.foregroundRGBA, uint32_t(0));
    XCTAssertTrue(item.hasForegroundColor);
    XCTAssertEqual(item.backgroundRGBA, uint32_t(0xff445566));
    XCTAssertTrue(item.hasBackgroundColor);
    XCTAssertEqual(item.sourceRange.start, 20);
    XCTAssertEqual(item.sourceRange.end, 25);
    XCTAssertEqualWithAccuracy(local.rect.x, 3.0, 0.001);
    XCTAssertEqualWithAccuracy(local.baseline, 6.0, 0.001);
}

- (void)testRenderSemanticsDoNotDependOnDiagnosticLabels {
    md::LeafRenderNode object({30, 30, 20}, md::RenderNodeKind::Text);
    object.setSemantic(md::RenderSemantic::InlineCode);
    object.setText("code");
#if defined(DEBUG) && DEBUG
    object.setStyleToken("renamed-debug-label");
#endif
    const auto item = object.renderItem({10, 20, 30, 20}, 1, 0);
    XCTAssertEqual(item.semantic, md::RenderSemantic::InlineCode);
    XCTAssertEqualWithAccuracy(item.rect.x, 10.0 - md::kInlineCodeHorizontalPadding, 0.001);
    XCTAssertEqualWithAccuracy(item.rect.width, 30.0 + md::kInlineCodeHorizontalPadding * 2.0, 0.001);
    const auto command = md::RenderCommandFactory::commandFor(item);
    XCTAssertEqual(command.payload.semantic, md::RenderSemantic::InlineCode);
    const auto cloned = object.clone();
    XCTAssertEqual(cloned->semantic(), md::RenderSemantic::InlineCode);

    md::LeafRenderNode child({30, 30, 20}, md::RenderNodeKind::Text);
    const auto inherited = child.renderItem({10, 20, 30, 20}, 2, 1, "renamed-debug-label", md::RenderSemantic::InlineCode);
    XCTAssertEqual(inherited.semantic, md::RenderSemantic::InlineCode);
    XCTAssertEqualWithAccuracy(inherited.rect.x, item.rect.x, 0.001);
    XCTAssertEqualWithAccuracy(inherited.rect.width, item.rect.width, 0.001);
    const auto inheritedLocal = child.renderLocalItem({10, 20, 30, 20}, {}, 2, 1, "renamed-debug-label", true, md::RenderSemantic::CodeBlock);
    XCTAssertEqual(inheritedLocal.semantic, md::RenderSemantic::CodeBlock);

    md::FrameRenderItem header;
    header.type = md::FrameTypeTableCell;
    header.semantic = md::RenderSemantic::TableHeader;
#if defined(DEBUG) && DEBUG
    header.styleToken = "renamed-table-header";
#endif
    XCTAssertEqual(md::RenderCommandFactory::payloadFor(header).tableBackgroundRGBA, uint32_t(0xfff3f4f6));

    md::FrameRenderItem keyword;
    keyword.type = md::FrameTypeInline;
    keyword.semantic = md::RenderSemantic::CodeBlock;
    keyword.codeTokenKind = md::CodeTokenKind::Keyword;
    keyword.editTextData().text = "return";
#if defined(DEBUG) && DEBUG
    keyword.styleToken = "renamed-keyword";
#endif
    const auto payload = md::RenderCommandFactory::payloadFor(keyword);
    XCTAssertEqual(payload.codeTokenKind, md::CodeTokenKind::Keyword);
    XCTAssertTrue(md::isCodeSemantic(payload.semantic));
}

- (void)testDiagnosticLabelDoesNotEnableFontStyles {
    md::LeafRenderNode object({30, 30, 20}, md::RenderNodeKind::Text);
#if defined(DEBUG) && DEBUG
    object.setStyleToken("heading.bold.italic");
#endif
    md::MeasureContext context;
    context.fontStyle = md::Font::PLAIN;
    object.measure(context);
    XCTAssertEqual(object.resolvedEnvironment().fontStyle, md::Font::PLAIN);
    object.addFontStyle(md::Font::ITALIC);
    object.setHeadingLevel(2);
    object.measure(context);
    XCTAssertEqual(object.resolvedEnvironment().fontStyle & (md::Font::BOLD | md::Font::ITALIC), md::Font::BOLD | md::Font::ITALIC);
}

- (void)testUnsupportedSyntaxUsesTypedDiagnosticInsteadOfNodeName {
    auto diagnostic = md::ParserDiagnostic::create(md::ParserDiagnosticSeverity::Warning, md::ParserDiagnosticKind::UnsupportedSpan, "unsupported", "renamed-label", {0, 4});
    diagnostic.syntaxKind = md::MarkdownSyntaxAstKind::FootnoteReference;
    const auto candidates = md::MarkdownSyntaxCandidateCollector::collect({diagnostic}, "[^a]");
    XCTAssertEqual(candidates.size(), 1u);
    if (!candidates.empty()) {
        XCTAssertEqual(candidates.front().kind, md::MarkdownSyntaxAstKind::FootnoteReference);
        XCTAssertEqual(candidates.front().label, std::string("a"));
    }
    diagnostic.syntaxKind = md::MarkdownSyntaxAstKind::None;
    diagnostic.nodeName = "footnote-reference";
    XCTAssertTrue(md::MarkdownSyntaxCandidateCollector::collect({diagnostic}).empty());
}

- (void)testTransactionLocalItemsSkipWholeNodeRunInheritance {
    md::LeafRenderNode object({30, 30, 20});
    md::FrameRenderTextRun run; run.startByte = 0; run.endByte = 4;
#if defined(DEBUG) && DEBUG
#if defined(DEBUG) && DEBUG
    run.styleToken = "text.bold";
#endif
#endif

    object.setTextRuns({run});
    object.setText("text");
    object.setNodeIdentity(7, 3);
    md::FrameRenderItem local; local.type = md::FrameTypeInline; local.rect = {0, 0, 30, 20};
    const auto ordinary = object.renderLocalItem({10, 20, 30, 20}, local, 1, 1);
    const auto transaction = object.renderLocalItem({10, 20, 30, 20}, local, 1, 1, {}, false);
    XCTAssertEqual(ordinary.textData().textRuns.size(), 1u);
    XCTAssertTrue(transaction.textData().textRuns.empty());
    XCTAssertEqual(transaction.textData().textRuns.capacity(), 0u);
    XCTAssertEqual(ordinary.textData().text, transaction.textData().text);
    XCTAssertEqual(ordinary.nodeId, transaction.nodeId);
    XCTAssertEqual(ordinary.rect.x, transaction.rect.x);
    XCTAssertEqual(ordinary.baseline, transaction.baseline);
    local.editTextData().textRuns = {run};
    const auto explicitRuns = object.renderLocalItem({10, 20, 30, 20}, local, 1, 1, {}, false);
    XCTAssertEqual(explicitRuns.textData().textRuns.size(), 1u);
    XCTAssertEqual(object.textRuns().size(), 1u);
}

- (void)testListItemLayoutKeepsBaselineAndBlockPositionsInBothDirections {
    md::LayoutContext context;
    context.constraints.maxWidth = 200.0;
    auto style = std::make_shared<md::MarkdownLayoutStyle>();
    style->listLeftPadding = 6.0;
    context.markdownStyle = style;
    for (const bool rtl : {false, true}) {
        for (const int contentCount : {0, 1, 2}) {
            md::ListItemRenderNode item;
            item.setListRightToLeft(rtl);
            auto marker = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{10, 10, 10, 7, 3});
#if defined(DEBUG) && DEBUG
            marker->setStyleToken("list.marker");
#endif
            marker->setSemantic(md::RenderSemantic::ListMarker);
            item.appendChild(std::move(marker));
            if (contentCount == 2) item.appendChild(std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{100, 100, 20, 12, 8}));
            if (contentCount > 0) item.appendChild(std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{80, 80, 12, 8, 4}, md::RenderNodeKind::List));
            const auto size = item.measure(context);
            XCTAssertEqualWithAccuracy(size.minContentWidth, contentCount == 0 ? 16.0 : contentCount == 1 ? 96.0 : 116.0, 0.001);
            XCTAssertEqualWithAccuracy(size.maxContentWidth, size.minContentWidth, 0.001);
            XCTAssertEqualWithAccuracy(size.height, contentCount == 0 ? 10.0 : contentCount == 1 ? 22.0 : 32.0, 0.001);
            XCTAssertEqualWithAccuracy(size.ascent, contentCount == 2 ? 12.0 : 7.0, 0.001);
            XCTAssertEqualWithAccuracy(size.descent, contentCount == 2 ? 8.0 : 3.0, 0.001);
            item.layout(context);
            const auto& children = item.children();
            XCTAssertEqualWithAccuracy(children.front()->rect().x, rtl ? 184.0 : 6.0, 0.001);
            XCTAssertEqualWithAccuracy(children.front()->rect().y, contentCount == 2 ? 5.0 : 0.0, 0.001);
            XCTAssertEqualWithAccuracy(item.baseline(), contentCount == 2 ? 12.0 : 7.0, 0.001);
            XCTAssertEqualWithAccuracy(item.rect().height, contentCount == 0 ? 10.0 : contentCount == 1 ? 22.0 : 32.0, 0.001);
            if (contentCount > 0) {
                XCTAssertEqualWithAccuracy(children.back()->rect().y, contentCount == 2 ? 20.0 : 10.0, 0.001);
                XCTAssertEqualWithAccuracy(children.back()->rect().x, rtl ? 0.0 : 16.0, 0.001);
                XCTAssertEqualWithAccuracy(children.back()->rect().width, 184.0, 0.001);
            }
            if (contentCount == 2) XCTAssertEqualWithAccuracy(children[1]->rect().y, 0.0, 0.001);
        }
    }
}

- (void)testRaggedTableKeepsSharedColumnsAndCellAlignmentInBothDirections {
    md::LayoutContext context;
    context.constraints.maxWidth = 200.0;
    auto style = std::make_shared<md::MarkdownLayoutStyle>();
    style->tableCellInsets = {2, 3, 4, 5};
    style->tableBorderWidth = 1.0;
    context.markdownStyle = style;
    for (const bool rtl : {false, true}) {
        context.rtl = rtl;
        md::TableRenderNode table;
        auto section = std::make_unique<md::ContainerRenderNode>();
        for (int rowIndex = 0; rowIndex < 2; ++rowIndex) {
            auto row = std::make_unique<md::TableRowRenderNode>();
            for (int column = 0; column <= rowIndex; ++column) {
                auto cell = std::make_unique<md::TableCellRenderNode>(column == 1 ? md::Align::Right : md::Align::Left);
                const double width = rowIndex == 0 ? 60.0 : column == 0 ? 20.0 : 80.0;
                const double height = rowIndex == 0 ? 10.0 : column == 0 ? 12.0 : 8.0;
                cell->appendChild(std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{width, width, height}));
                row->appendChild(std::move(cell));
            }
            section->appendChild(std::move(row));
        }
        table.appendChild(std::move(section));
        table.measure(context);
        table.layout(context);
        const auto& rows = table.children().front()->children();
        XCTAssertEqualWithAccuracy(table.rect().width, 200.0, 0.001);
        XCTAssertEqualWithAccuracy(table.rect().height, 34.0, 0.001);
        XCTAssertEqualWithAccuracy(rows[0]->rect().height, 16.0, 0.001);
        XCTAssertEqualWithAccuracy(rows[1]->rect().y, 16.0, 0.001);
        for (const auto& row : rows) {
            XCTAssertEqualWithAccuracy(row->children()[0]->rect().width, 90.0, 0.001);
            XCTAssertEqualWithAccuracy(row->children()[0]->rect().x, rtl ? 110.0 : 0.0, 0.001);
        }
        const auto& lastCell = rows[1]->children()[1];
        XCTAssertEqualWithAccuracy(lastCell->rect().width, 110.0, 0.001);
        XCTAssertEqualWithAccuracy(lastCell->rect().x, rtl ? 0.0 : 90.0, 0.001);
        XCTAssertEqualWithAccuracy(lastCell->rect().height, 18.0, 0.001);
        XCTAssertEqualWithAccuracy(lastCell->children().front()->rect().x, 25.0, 0.001);
    }
}

- (void)testCodeBlockMeasurementPreservesEmptyAndPopulatedMetrics {
    md::MeasureContext context;
    context.lineHeight = 20.0;
    context.codeCharWidth = 8.0;
    context.fontName = "monospace";
    context.paragraphLayoutRuntime = createIOSParagraphRuntime("monospace", 14);
    auto style = std::make_shared<md::MarkdownLayoutStyle>();
    style->typography.codeBlockFontScale = 1.0;
    style->codeContentInsets = {2, 3, 4, 5};
    style->showsCodeBlockLineNumbers = true;
    context.markdownStyle = style;
    const md::InlineTextMeasurer measurer(context);
    const auto textMetrics = measurer.measure(md::InlineItem::textRun("abc"));
    const double characterWidth = measurer.measureWidth(md::InlineItem::textRun("M"));
    for (const bool empty : {true, false}) {
        md::CodeBlockRenderNode block;
        if (!empty) {
            auto line = std::make_unique<md::CodeLineRenderNode>();
            line->setText("abc");
            line->setSourceRange({0, 3});
            block.appendChild(std::move(line));
        }
        const auto size = block.measure(context);
        XCTAssertEqualWithAccuracy(size.minContentWidth, empty ? 0.0 : textMetrics.width + characterWidth * 3 + 8, 0.001);
        XCTAssertEqualWithAccuracy(size.maxContentWidth, size.minContentWidth, 0.001);
        XCTAssertEqualWithAccuracy(size.height, empty ? 26.0 : textMetrics.ascent + textMetrics.descent + 6, 0.001);
        XCTAssertEqualWithAccuracy(size.ascent, empty ? 18.0 : textMetrics.ascent + 2, 0.001);
        XCTAssertEqualWithAccuracy(size.descent, size.height - size.ascent, 0.001);
        XCTAssertEqualWithAccuracy(size.ascent + size.descent, size.height, 0.001);
    }
}

- (void)testEmptyListItemPlacesNestedListBelowItsOwnMarker {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("-\n  1. nested first\n  2. nested second\n- sibling\n");
    XCTAssertTrue(document != nullptr);
    if (!document || !document->renderPlan()) return;

    std::vector<md::FrameRenderPayload> markers;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::ListMarker) {
            markers.push_back(command.payload);
        }
    }
    XCTAssertEqual(markers.size(), static_cast<size_t>(4));
    if (markers.size() != 4) return;
    XCTAssertEqual(markers[1].textData().text, std::string("1. "));
    XCTAssertEqual(markers[2].textData().text, std::string("2. "));
    XCTAssertGreaterThan(markers[1].baseline, markers[0].baseline);
    XCTAssertGreaterThan(markers[2].baseline, markers[1].baseline);
    XCTAssertGreaterThan(markers[3].baseline, markers[2].baseline);
}

- (void)testOrderedListPreservesZeroStartAndDelimiter {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 14.0;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("0) zero\n1) one\n");
    XCTAssertTrue(document != nullptr);
    if (!document || !document->renderPlan()) return;

    std::vector<std::string> markers;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::ListMarker) {
            markers.push_back(command.payload.textData().text);
        }
    }
    XCTAssertEqual(markers.size(), static_cast<size_t>(2));
    if (markers.size() != 2) return;
    XCTAssertEqual(markers[0], std::string("0) "));
    XCTAssertEqual(markers[1], std::string("1) "));
}

- (void)testQuoteLayoutKeepsChromeAndWrappedTextAligned {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 150.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("> Outer quote wraps across several words without adding a leading space.\n"
        ">\n"
        ">> Nested quote also wraps across another line.\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    std::vector<md::FrameRenderPayload> rules;
    std::vector<md::FrameRenderPayload> text;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::QuoteRule) {
            rules.push_back(command.payload);
        }
        if (command.type == md::FrameRenderCommandType::DrawText && !command.payload.textData().text.empty()) {
            text.push_back(command.payload);
        }
    }
    XCTAssertEqual(rules.size(), static_cast<size_t>(2));
    XCTAssertFalse(text.empty());
    if (rules.size() != 2 || text.empty()) return;

    std::sort(rules.begin(), rules.end(), [](const auto& left, const auto& right) {
        return left.rect.x < right.rect.x;
    });
    XCTAssertEqualWithAccuracy(rules[0].rect.width, 4.0, 0.01);
    XCTAssertEqualWithAccuracy(rules[1].rect.width, 4.0, 0.01);
    XCTAssertGreaterThan(rules[1].rect.x, rules[0].rect.x);
    XCTAssertGreaterThan(rules[0].rect.height, rules[1].rect.height);

    for (const auto& rule : rules) {
        double firstTextX = std::numeric_limits<double>::max();
        for (const auto& payload : text) {
            const double baseline = payload.baseline;
            if (baseline < rule.rect.y || baseline > rule.rect.y + rule.rect.height) continue;
            if (payload.rect.x + 0.5 < rule.rect.x + rule.rect.width) continue;
            firstTextX = std::min(firstTextX, payload.rect.x);
        }
        XCTAssertTrue(std::isfinite(firstTextX));
        if (std::isfinite(firstTextX)) {
            XCTAssertGreaterThanOrEqual(firstTextX + 0.5, rule.rect.x + rule.rect.width + 8.0);
        }
    }

    std::sort(text.begin(), text.end(), [](const auto& left, const auto& right) {
        if (std::abs(left.baseline - right.baseline) > 0.1) {
            return left.baseline < right.baseline;
        }
        return left.rect.x < right.rect.x;
    });
    double previousBaseline = -1.0;
    for (const auto& payload : text) {
        if (previousBaseline >= 0.0 && std::abs(payload.baseline - previousBaseline) <= 0.1) continue;
        previousBaseline = payload.baseline;
        XCTAssertFalse(payload.textData().text.front() == ' ' || payload.textData().text.front() == '\t');
    }
}

- (void)testBlockDirectionMirrorsQuoteAndKeepsListMarkersOnContainerStartSide {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];

    auto build = [](NSString *content) {
        MarklineParam *param = [[MarklineParam alloc] init];
        param.content = content;
        param.maxWidth = 370.0;
        param.fontSize = 14.0;
        param.lineSpace = 0.35;
        param.fontName = @"PingFangSC";
        param.align = MarklineAlignNatural;
        return [MarklineEngine buildDocumentWithParam:param];
    };
    auto commands = [](MarklineDocument *document) {
        return document && document.document && document.document->renderPlan() ? document.document->renderPlan()->commands : std::vector<md::FrameRenderCommand>();
    };

    MarklineDocument *rtlQuote = build(@"> هذه فقرة عربية خالصة لاختبار موضع خط الاقتباس واتجاه التفاف السطور داخل كتلة من اليمين إلى اليسار.\n");
    MarklineDocument *ltrQuote = build(@"> English starts this quote, ثم يأتي النص العربي داخل الفقرة without changing the block edge.\n");
    XCTAssertNotNil(rtlQuote);
    XCTAssertNotNil(ltrQuote);

    double rtlRuleX = -1.0;
    double rtlRuleWidth = 0.0;
    for (const auto& command : commands(rtlQuote)) {
        if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::QuoteRule) {
            rtlRuleX = command.payload.rect.x;
            rtlRuleWidth = command.payload.rect.width;
        }
    }
    double ltrRuleX = -1.0;
    for (const auto& command : commands(ltrQuote)) {
        if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::QuoteRule) {
            ltrRuleX = command.payload.rect.x;
        }
    }
    XCTAssertGreaterThan(rtlRuleX, 0.0);
    XCTAssertEqualWithAccuracy(rtlRuleX + rtlRuleWidth, 370.0, 0.5);
    XCTAssertEqualWithAccuracy(ltrRuleX, 0.0, 0.01);

    MarklineDocument *rtlList = build(@"* هذا عنصر عربي طويل يلتف على أكثر من سطر لاختبار موضع العلامة والمسافة المعلقة.\n"
         "* عنصر ثان يحتوي على English 2026 داخل النص العربي.\n"
         "* English appears first inside this item, لكن اتجاه القائمة يظل موحدا.\n");
    MarklineDocument *ltrList = build(@"* English starts the list, ثم يأتي نص عربي داخل العنصر.\n"
         "* عنصر عربي يبدأ هذا السطر while the list marker remains on the list's start side.\n");
    XCTAssertNotNil(rtlList);
    XCTAssertNotNil(ltrList);

    const std::vector<md::FrameRenderCommand> rtlCommands = commands(rtlList);
    std::vector<md::FrameRenderPayload> rtlMarkers;
    for (const auto& command : rtlCommands) {
        if (command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::ListMarker) {
            rtlMarkers.push_back(command.payload);
        }
    }
    std::vector<double> ltrMarkerX;
    for (const auto& command : commands(ltrList)) {
        if (command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::ListMarker) {
            ltrMarkerX.push_back(command.payload.rect.x);
        }
    }
    XCTAssertEqual(rtlMarkers.size(), static_cast<size_t>(3));
    XCTAssertEqual(ltrMarkerX.size(), static_cast<size_t>(2));
    for (const auto& marker : rtlMarkers) {
        XCTAssertGreaterThan(marker.rect.x, 300.0);
        XCTAssertLessThanOrEqual(marker.rect.x + marker.rect.width, 370.5);
        double firstLineTextRight = -1.0;
        for (const auto& command : rtlCommands) {
            if (command.type != md::FrameRenderCommandType::DrawText || command.payload.semantic == md::RenderSemantic::ListMarker ||
                std::abs(command.payload.baseline - marker.baseline) > 0.5) {
                continue;
            }
            firstLineTextRight = std::max(firstLineTextRight, command.payload.rect.x + command.payload.rect.width);
        }
        XCTAssertGreaterThan(firstLineTextRight, 0.0);
        XCTAssertGreaterThan(marker.rect.x, firstLineTextRight);
    }
    for (const double x : ltrMarkerX) XCTAssertEqualWithAccuracy(x, 0.0, 0.01);
}

- (void)testMarkdownConfigSnapshotsIntoQuoteRenderPlan {
    md::MLLayoutConfig& config = md::MLLayoutConfig::Instance();
    const double previousRuleWidth = config.getQuoteLeftRuleWidth();
    const std::shared_ptr<md::Insets> previousInsets = config.getQuoteContentInsets();
    config.setQuoteLeftRuleWidth(7.0);
    config.setQuoteContentInsets(std::make_shared<md::Insets>(3.0, 13.0, 5.0, 2.0));

    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("> configured quote\n");

    double ruleWidth = 0.0;
    double ruleX = 0.0;
    double textX = 0.0;
    if (document && document->renderPlan()) {
        for (const auto& command : document->renderPlan()->commands) {
            if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::QuoteRule) {
                ruleWidth = command.payload.rect.width;
                ruleX = command.payload.rect.x;
            }
        }
        const md::FrameRenderCommand* text = textCommandAtSourceOffset(*document->renderPlan(), document->getRenderTree(), 2);
        if (text) textX = text->payload.rect.x;
    }

    config.setQuoteLeftRuleWidth(previousRuleWidth);
    config.setQuoteContentInsets(previousInsets);

    XCTAssertTrue(document != nullptr);
    XCTAssertEqualWithAccuracy(ruleWidth, 7.0, 0.01);
    XCTAssertGreaterThanOrEqual(textX + 0.01, ruleX + ruleWidth + 13.0);
}

- (void)testInvalidGlobalLayoutMetricsCannotPoisonLaterDocuments {
    md::MLLayoutConfig& config = md::MLLayoutConfig::Instance();
    const double previousTableWidth = config.getTableBorderWidth();
    const double previousQuoteWidth = config.getQuoteLeftRuleWidth();
    const double previousListPadding = config.getListLeftPadding();
    const std::shared_ptr<md::Insets> previousTableInsets = config.getTableCellInsets();

    config.setTableBorderWidth(std::numeric_limits<double>::quiet_NaN());
    config.setQuoteLeftRuleWidth(-10.0);
    config.setListLeftPadding(std::numeric_limits<double>::infinity());
    config.setTableCellInsets(std::make_shared<md::Insets>(-1.0, std::numeric_limits<double>::quiet_NaN(), 4.0, std::numeric_limits<double>::infinity()));

    const md::MarkdownLayoutStyle snapshot = config.snapshot();
    XCTAssertEqual(snapshot.tableBorderWidth, 0.0);
    XCTAssertEqual(snapshot.quoteRuleWidth, 0.0);
    XCTAssertEqual(snapshot.listLeftPadding, 0.0);
    XCTAssertEqual(snapshot.tableCellInsets.top, 0.0);
    XCTAssertEqual(snapshot.tableCellInsets.left, 0.0);
    XCTAssertEqual(snapshot.tableCellInsets.bottom, 4.0);
    XCTAssertEqual(snapshot.tableCellInsets.right, 0.0);

    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("| A | B |\n| - | - |\n| one | two |\n");
    XCTAssertTrue(document != nullptr);

    config.setTableBorderWidth(previousTableWidth);
    config.setQuoteLeftRuleWidth(previousQuoteWidth);
    config.setListLeftPadding(previousListPadding);
    config.setTableCellInsets(previousTableInsets);
}

- (void)testListContainingQuoteKeepsQuoteInsideContentIndent {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const std::string source = "* First item.\n"
        "* Second item.\n"
        "  > Quote below the second item.\n"
        "* Third item.\n";
    const auto document = builder.build(source);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    std::vector<md::FrameRenderPayload> markers;
    const md::FrameRenderPayload* quoteRule = nullptr;
    const md::FrameRenderPayload* quoteText = nullptr;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::ListMarker) {
            markers.push_back(command.payload);
        }
        if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::QuoteRule) {
            quoteRule = &command.payload;
        }
    }
    const md::FrameRenderCommand* quoteTextCommand = textCommandAtSourceOffset(*document->renderPlan(), document->getRenderTree(), static_cast<int>(source.find("Quote")));
    if (quoteTextCommand) quoteText = &quoteTextCommand->payload;
    XCTAssertEqual(markers.size(), static_cast<size_t>(3));
    XCTAssertTrue(quoteRule != nullptr);
    XCTAssertTrue(quoteText != nullptr);
    if (markers.size() != 3 || !quoteRule || !quoteText) return;

    XCTAssertGreaterThanOrEqual(quoteRule->rect.x + 0.5, markers[1].rect.x + markers[1].rect.width);
    XCTAssertGreaterThanOrEqual(quoteText->rect.x + 0.5, quoteRule->rect.x + quoteRule->rect.width + 8.0);
    XCTAssertGreaterThan(quoteRule->rect.y, markers[1].rect.y);
    XCTAssertLessThanOrEqual(quoteText->rect.x + quoteText->rect.width, param->maxWidth + 0.5);
}

- (void)testStrikethroughAndAutolinkPublishPaintAndInteractionCommands {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("~~flat world~~\n\n"
        "http://www.example.com\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    bool strikeText = false;
    bool strikeRule = false;
    bool autolink = false;
    const auto tree = document->getRenderTree();
    for (const auto& command : document->renderPlan()->commands) {
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (command.type == md::FrameRenderCommandType::DrawText && fragment && fragment->sourceRange.start >= 2 && fragment->sourceRange.end <= 12) {
            strikeText = true;
        }
        if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::Strikethrough) {
            strikeRule = command.payload.rect.width > 0.0 && command.payload.rect.height > 0.0;
        }
        if (command.type == md::FrameRenderCommandType::DrawText && fragment && fragment->role == md::HitRegionRoleLink &&
            fragment->url == "http://www.example.com") {
            autolink = fragment->sourceRange.isValid();
        }
    }
    XCTAssertTrue(strikeText);
    XCTAssertTrue(strikeRule);
    XCTAssertTrue(autolink);
}

- (void)testExtendedGrammarIncludesScrollableCodeAndTableFixtures {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    if (!plistPath) {
        plistPath = [[NSBundle bundleForClass:[self class]] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    }
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)24);
    if (fixtures.count != 24) return;

    for (NSUInteger index = 15; index < 23; ++index) {
        NSUInteger fenceCount = [fixtures[index] componentsSeparatedByString:@"```"].count - 1;
        XCTAssertLessThanOrEqual(fenceCount, (NSUInteger)2, @"fixture %lu mixes multiple fenced code blocks", (unsigned long)index);
    }
    XCTAssertTrue([fixtures[22] containsString:@"可横向滚动代码块"]);
    XCTAssertTrue([fixtures[23] containsString:@"可横向滚动表格"]);

    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    const auto hasBlockContainer = [&](NSUInteger index, md::BlockContainerKind kind) {
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        builder.parse([fixtures[index] UTF8String]);
        const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
        const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
        if (!tree) return false;
        const md::RenderPlan plan = tree->buildRenderPlan();
        for (const auto& placement : plan.blockContainerPlacements) {
            if (placement.kind == kind && placement.content.width > placement.viewport.width) return true;
        }
        return false;
    };
    XCTAssertTrue(hasBlockContainer(22, md::BlockContainerKind::CodeBlock));
    XCTAssertTrue(hasBlockContainer(23, md::BlockContainerKind::Table));
}

- (void)testCodeBlockDemoKeepsLanguagesInSeparateRows {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_code_blocks" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)8);
    for (NSString *fixture in fixtures) {
        NSUInteger fenceCount = [fixture componentsSeparatedByString:@"```"].count - 1;
        XCTAssertLessThanOrEqual(fenceCount, (NSUInteger)2);
    }
}

- (void)testIOSCodePublicationLeavesNoCodeTextInMainPlan {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_code_blocks" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)8);
    if (fixtures.count != 8) return;

    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = fixtures[0];
    param.maxWidth = 320.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    param.lineSpace = 0.35;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document || !document.document) return;

    const std::shared_ptr<const md::RenderPlan> plan = document.document->renderPlan();
    XCTAssertTrue(plan != nullptr);
    if (!plan) return;
    XCTAssertFalse(plan->blockContainerPlacements.empty());
    if (plan->blockContainerPlacements.empty()) return;

    const std::shared_ptr<const md::BlockContainerRenderPlanSplit> split = document.document->getBlockContainerRenderPlanSplit();
    XCTAssertTrue(split != nullptr);
    if (!split) return;
    for (const md::FrameRenderCommand& command : split->mainPlan.commands) {
        XCTAssertTrue(command.payload.textData().text.find("const greeting") == std::string::npos, @"code text remained in the main render plan at y=%.1f",
                      command.payload.rect.y);
    }

    const auto mainPlan = document.document->getMainRenderPlan();
    XCTAssertTrue(mainPlan != nullptr);
    if (!mainPlan) return;
    for (const md::FrameRenderCommand& command : mainPlan->commands) {
        XCTAssertTrue(command.payload.textData().text.find("const greeting") == std::string::npos, @"main plan repainted code text at y=%.1f", command.payload.rect.y);
    }
}

- (void)testDocumentPublishesTableContainerHeight {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("| Name | Description |\n| --- | --- |\n| A | deliberately wide table cell |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto plan = document->renderPlan();
    const auto placement = std::find_if(plan->blockContainerPlacements.begin(), plan->blockContainerPlacements.end(),
        [](const md::BlockContainerPlacement& value) { return value.kind == md::BlockContainerKind::Table; });
    XCTAssertTrue(placement != plan->blockContainerPlacements.end());
    const auto blockContainers = document->getBlockContainerRenderPlanSplit();
    XCTAssertTrue(blockContainers != nullptr);
    if (!blockContainers) return;
    const auto host = std::find_if(blockContainers->containers.begin(), blockContainers->containers.end(),
        [](const md::BlockContainerRenderPlan& value) { return value.spec.kind == md::BlockContainerKind::Table; });
    XCTAssertTrue(host != blockContainers->containers.end());
    if (placement != plan->blockContainerPlacements.end() && host != blockContainers->containers.end()) {
        XCTAssertEqualWithAccuracy(host->spec.frame.height, placement->viewport.height, 0.01);
    }
}

- (void)testDocumentInitiatesBlockContainerMountAndPaint {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0;
    param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("| Name | Description |\n"
        "| --- | --- |\n"
        "| A | deliberately wide table cell |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    CapturingBlockContainerTarget mountTarget;
    document->mountBlockContainers(mountTarget);
    XCTAssertTrue(mountTarget.ended);
    XCTAssertEqual(mountTarget.announcedCount, mountTarget.containers.size());
    XCTAssertFalse(mountTarget.containers.empty());
    if (mountTarget.containers.empty()) return;

    for (size_t index = 0; index < mountTarget.containers.size(); ++index) {
        const auto& host = mountTarget.containers[index];
        XCTAssertEqual(host.index, index);
        XCTAssertTrue(host.spec.ready());
        XCTAssertTrue(host.plan != nullptr);
        XCTAssertFalse(host.plan->empty());

        const auto hostPlan = document->getBlockContainerRenderPlan(index);
        XCTAssertTrue(hostPlan != nullptr);
        if (!hostPlan) continue;
        XCTAssertEqual(hostPlan.get(), host.plan.get());
        const auto pinnedPlan = document->getBlockContainerRenderPlan(index, true);
        XCTAssertTrue(pinnedPlan != nullptr);
    }
    XCTAssertTrue(document->getBlockContainerRenderPlan(mountTarget.containers.size()) == nullptr);
}

- (void)testExtendedWideTableMountsScrollableIOSHost {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)24);
    if (fixtures.count != 24) return;

    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = fixtures[23];
    param.maxWidth = 320.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    param.lineSpace = 0.35;

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0.0, 0.0, 320.0, document.height);
    [view layoutIfNeeded];

    BlockContainerView *tableHost = nil;
    for (UIView *subview in view.subviews) {
        if ([subview isKindOfClass:[BlockContainerView class]]) {
            tableHost = (BlockContainerView *)subview;
            break;
        }
    }
    XCTAssertNotNil(tableHost);
    if (!tableHost) return;
    XCTAssertTrue(tableHost.scrollView.scrollEnabled);
    XCTAssertGreaterThan(tableHost.scrollView.contentSize.width, tableHost.scrollView.bounds.size.width);
    XCTAssertGreaterThan(tableHost.scrollView.contentSize.width, 320.0);

    const auto blockContainers = document.document->getBlockContainerRenderPlanSplit();
    XCTAssertTrue(blockContainers != nullptr);
    if (!blockContainers) return;
    const auto tablePlan = std::find_if(blockContainers->containers.begin(), blockContainers->containers.end(), [](const md::BlockContainerRenderPlan& host) {
            return host.spec.kind == md::BlockContainerKind::Table;
        });
    XCTAssertTrue(tablePlan != blockContainers->containers.end());
    if (tablePlan == blockContainers->containers.end()) return;

    double paintedRightEdge = 0.0;
    for (const auto& command : tablePlan->renderPlan.commands) {
        if (command.type != md::FrameRenderCommandType::DrawTableCell) continue;
        const md::FrameRect rect = command.payload.rect;
        paintedRightEdge = std::max(paintedRightEdge, rect.x + rect.width);
    }
    XCTAssertGreaterThan(paintedRightEdge, 320.0);
    XCTAssertEqualWithAccuracy(tablePlan->spec.viewport.contentRect.width, paintedRightEdge, 0.01);
    XCTAssertEqualWithAccuracy(tableHost.scrollView.contentSize.width, paintedRightEdge, 0.01);
}

- (void)testExtendedWideCodeMountsScrollableIOSHost {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertEqual(fixtures.count, (NSUInteger)24);
    if (fixtures.count != 24) return;

    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = fixtures[22];
    param.maxWidth = 320.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    param.lineSpace = 0.35;

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0.0, 0.0, 320.0, document.height);
    [view layoutIfNeeded];

    BlockContainerView *codeHost = nil;
    for (UIView *subview in view.subviews) {
        if ([subview isKindOfClass:[BlockContainerView class]]) {
            codeHost = (BlockContainerView *)subview;
            break;
        }
    }
    XCTAssertNotNil(codeHost);
    if (!codeHost) return;
    XCTAssertTrue(codeHost.scrollView.scrollEnabled);
    XCTAssertGreaterThan(codeHost.scrollView.contentSize.width, codeHost.scrollView.bounds.size.width);
    XCTAssertLessThanOrEqual(CGRectGetMaxY(codeHost.frame), document.height + 0.01);
}

- (void)testRenderObjectTableKeepsColumnsAndPaintPayload {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("| Name | Description |\n"
                  "| --- | ---: |\n"
                  "| A | short |\n"
                  "| Longer name | longer description |\n");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);
    const md::RenderPlan plan = tree->buildRenderPlan();

    std::vector<md::FrameRenderCommand> cells;
    size_t tableTextCount = 0;
    for (const auto& command : plan.commands) {
        if (command.type == md::FrameRenderCommandType::DrawTableCell) {
            XCTAssertTrue(command.payload.hasTablePaintPayload);
            XCTAssertNotEqual(command.payload.tableBackgroundRGBA, static_cast<uint32_t>(0));
            XCTAssertNotEqual(command.payload.tableBackgroundRGBA, static_cast<uint32_t>(0xffff0000));
            XCTAssertNotEqual(command.payload.tableBorderRGBA, static_cast<uint32_t>(0));
            XCTAssertGreaterThan(command.payload.borderWidth, 0.0);
            cells.push_back(command);
            continue;
        }
        if (command.type == md::FrameRenderCommandType::DrawText) {
            XCTAssertTrue(command.payload.hasForegroundColor);
            XCTAssertEqual(command.payload.foregroundRGBA, static_cast<uint32_t>(0xff1f2937));
            ++tableTextCount;
        }
    }
    XCTAssertEqual(cells.size(), static_cast<size_t>(6));
    XCTAssertGreaterThanOrEqual(tableTextCount, static_cast<size_t>(6));
    if (cells.size() != 6) return;
    for (size_t row = 1; row < 3; ++row) {
        XCTAssertEqualWithAccuracy(cells[row * 2].payload.rect.x, cells[0].payload.rect.x, 0.001);
        XCTAssertEqualWithAccuracy(cells[row * 2].payload.rect.width, cells[0].payload.rect.width, 0.001);
        XCTAssertEqualWithAccuracy(cells[row * 2 + 1].payload.rect.x, cells[1].payload.rect.x, 0.001);
        XCTAssertEqualWithAccuracy(cells[row * 2 + 1].payload.rect.width, cells[1].payload.rect.width, 0.001);
    }
    XCTAssertTrue(plan.validate().ready());
}

- (void)testTableBlockContainerDoesNotCaptureSurroundingParagraphs {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("Before table.\n\n"
                  "| Name | Platform | Parser | Long description |\n"
                  "| --- | --- | --- | --- |\n"
                  "| Markline | iOS | md4c | deliberately wide content |\n\n"
                  "After table.\n");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);

    const md::RenderPlan plan = tree->buildRenderPlan();
    const md::BlockContainerRenderPlanSplit split = md::BlockContainerPlanner::split(plan);
    XCTAssertEqual(split.containers.size(), static_cast<size_t>(1));
    if (split.containers.empty()) return;

    std::string hostText;
    for (const auto& command : split.containers.front().renderPlan.commands) {
        if (command.type == md::FrameRenderCommandType::DrawText) {
            hostText += command.payload.textData().text;
        }
    }
    std::string mainText;
    for (const auto& command : split.mainPlan.commands) {
        if (command.type == md::FrameRenderCommandType::DrawText) {
            mainText += command.payload.textData().text;
        }
    }
    XCTAssertTrue(hostText.find("Markline") != std::string::npos);
    XCTAssertTrue(hostText.find("Before") == std::string::npos);
    XCTAssertTrue(hostText.find("After") == std::string::npos);
    XCTAssertTrue(mainText.find("Before") != std::string::npos);
    XCTAssertTrue(mainText.find("After") != std::string::npos);
}

- (void)testMultipleTableHostsDoNotCaptureInterveningHeading {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_extended_grammar" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertGreaterThan(fixtures.count, (NSUInteger)10);
    if (fixtures.count <= 10) return;

    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = fixtures[10];
    param.maxWidth = 320.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    param.lineSpace = 0.35;

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document || !document.document) return;

    const auto blockContainers = document.document->getBlockContainerRenderPlanSplit();
    XCTAssertTrue(blockContainers != nullptr);
    if (!blockContainers) return;
    const auto mainPlan = document.document->getMainRenderPlan();
    XCTAssertTrue(mainPlan != nullptr);
    if (!mainPlan) return;

    const std::string heading = u8"对齐表格";
    const auto commandText = [](const md::FrameRenderCommand& command) -> std::string {
        if (!command.payload.textData().text.empty()) return command.payload.textData().text;
        if (command.payload.retainedGlyphRun) return command.payload.retainedGlyphRun->textPaint.text;
        return command.payload.textData().text;
    };
    size_t tableHostCount = 0;
    size_t hostHeadingCount = 0;
    size_t tableTextCommandCount = 0;
    std::string hostHeadingText;
    std::string tableText;
    for (const auto& host : blockContainers->containers) {
        if (host.spec.kind != md::BlockContainerKind::Table) continue;
        ++tableHostCount;
        for (const auto& command : host.renderPlan.commands) {
            if (command.type == md::FrameRenderCommandType::DrawText) {
                ++tableTextCommandCount;
                tableText += commandText(command);
            }
            if (headingLevelForCommand(document.document->getRenderTree().get(), command) > 0) {
                hostHeadingText += commandText(command);
            }
            if (commandText(command).find(heading) != std::string::npos) {
                ++hostHeadingCount;
            }
        }
    }

    std::string mainHeadingText;
    for (const auto& command : mainPlan->commands) {
        if (headingLevelForCommand(document.document->getRenderTree().get(), command) > 0) {
            mainHeadingText += commandText(command);
        }
        if (commandText(command).find(heading) == std::string::npos) continue;
        XCTAssertTrue(headingLevelForCommand(document.document->getRenderTree().get(), command) > 0);
    }
    XCTAssertEqual(tableHostCount, (size_t)2);
    XCTAssertGreaterThan(tableTextCommandCount, (size_t)0);
    XCTAssertEqual(hostHeadingCount, (size_t)0);
    XCTAssertTrue(hostHeadingText.find(heading) == std::string::npos);
    XCTAssertTrue(tableText.find("Syntax") != std::string::npos);
    XCTAssertTrue(tableText.find(u8"作品名称") != std::string::npos);
    XCTAssertTrue(mainHeadingText.find(heading) != std::string::npos, @"main headings were %s", mainHeadingText.c_str());
}

- (void)testExtendedInlineBasicsReachDirectRenderCommands {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("**bold** *italic* ~~strike~~ <u>underline</u> `code`\n\n---");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);

    const md::RenderPlan plan = tree->buildRenderPlan();
    bool hasBold = false;
    bool hasItalic = false;
    bool hasInlineCode = false;
    size_t ruleCount = 0;
    for (const auto& command : plan.commands) {
        if (command.type == md::FrameRenderCommandType::DrawText) {
            if ((command.payload.textData().fontStyle & md::Font::BOLD) != 0) {
                hasBold = true;
                XCTAssertNotEqual(command.payload.textData().fontStyle & md::Font::BOLD, 0);
            }
            if ((command.payload.textData().fontStyle & md::Font::ITALIC) != 0) {
                hasItalic = true;
                XCTAssertNotEqual(command.payload.textData().fontStyle & md::Font::ITALIC, 0);
            }
            hasInlineCode = hasInlineCode || command.payload.semantic == md::RenderSemantic::InlineCode;
        }
        if (command.type == md::FrameRenderCommandType::DrawRule) ++ruleCount;
    }
    XCTAssertTrue(hasBold);
    XCTAssertTrue(hasItalic);
    XCTAssertTrue(hasInlineCode);
    XCTAssertGreaterThanOrEqual(ruleCount, static_cast<size_t>(3));
    XCTAssertTrue(plan.validate().ready());
}

- (void)testInlineCodeBackgroundKeepsOuterSpacing {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("At the `command` prompt, type `nano`.");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);
    const md::RenderPlan plan = tree->buildRenderPlan();

    size_t codeCount = 0;
    for (const auto& background : plan.commands) {
        if (background.payload.semantic != md::RenderSemantic::InlineCodeBackground) continue;
        const md::FrameRenderItem* codeFragment = tree->fragment(background.fragmentId);
        XCTAssertTrue(codeFragment != nullptr && codeFragment->sourceRange.isValid());
        if (!codeFragment || !codeFragment->sourceRange.isValid()) continue;
        const md::FrameRenderCommand* before = nullptr;
        const md::FrameRenderCommand* after = nullptr;
        int beforeEnd = -1;
        int afterStart = std::numeric_limits<int>::max();
        for (const auto& candidate : plan.commands) {
            if (candidate.type != md::FrameRenderCommandType::DrawText || candidate.payload.semantic == md::RenderSemantic::InlineCode) continue;
            const md::FrameRenderItem* fragment = tree->fragment(candidate.fragmentId);
            if (!fragment || !fragment->sourceRange.isValid()) continue;
            if (fragment->sourceRange.end <= codeFragment->sourceRange.start && fragment->sourceRange.end > beforeEnd) {
                before = &candidate;
                beforeEnd = fragment->sourceRange.end;
            }
            if (fragment->sourceRange.start >= codeFragment->sourceRange.end && fragment->sourceRange.start < afterStart) {
                after = &candidate;
                afterStart = fragment->sourceRange.start;
            }
        }
        XCTAssertTrue(before != nullptr);
        XCTAssertTrue(after != nullptr);
        if (!before || !after) continue;
        XCTAssertGreaterThan(background.payload.rect.x, before->payload.rect.x + before->payload.rect.width);
        XCTAssertGreaterThan(after->payload.rect.x, background.payload.rect.x + background.payload.rect.width);
        ++codeCount;
    }
    XCTAssertEqual(codeCount, static_cast<size_t>(2));
}

- (void)testInlineCodeUsesParagraphFontMetrics {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("command\n\n`command`");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);
    const md::RenderPlan plan = tree->buildRenderPlan();

    md::FrameRect plainBounds;
    md::FrameRect codeBounds;
    const bool foundPlain = textBoundsForSourceRange(plan, tree, {0, 7}, plainBounds);
    const bool foundCode = textBoundsForSourceRange(plan, tree, {10, 17}, codeBounds);
    XCTAssertTrue(foundPlain);
    XCTAssertTrue(foundCode);
    if (foundPlain && foundCode) XCTAssertEqualWithAccuracy(codeBounds.width - 2.0 * md::kInlineCodeHorizontalPadding, plainBounds.width, 0.5);
}

- (void)testMatureInlineCodePublishesGroupedBackgroundAndLinkColor {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 320.0;
    param.fontSize = 14.0;
    param.lineSpace = 0.2;
    param.fontName = @"PingFangSC";
    param.align = MarklineAlignLeft;
    param.content = @"At the `command` prompt, type `nano`. [link](https://example.com)";

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    XCTAssertTrue(document.document != nullptr);
    if (!document || !document.document) return;

    const std::shared_ptr<const md::RenderPlan> plan = document.document->renderPlan();
    XCTAssertTrue(plan != nullptr);
    if (!plan) return;

    size_t backgroundCount = 0;
    size_t codeTextCount = 0;
    bool linkHasColor = false;
    const auto tree = document.document->getRenderTree();
    for (const auto& command : plan->commands) {
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (command.type == md::FrameRenderCommandType::DrawContainer && command.payload.semantic == md::RenderSemantic::InlineCodeBackground) {
            ++backgroundCount;
            XCTAssertGreaterThan(command.payload.rect.width, 20.0);
        }
        if (command.type == md::FrameRenderCommandType::DrawText && command.payload.semantic == md::RenderSemantic::InlineCode) {
            ++codeTextCount;
            XCTAssertTrue(command.payload.inlineCodePaddingResolved);
        }
        if (command.type == md::FrameRenderCommandType::DrawText && fragment && fragment->role == md::HitRegionRoleLink) {
            linkHasColor = command.payload.foregroundColor != nullptr || command.payload.hasForegroundColor;
        }
    }
    XCTAssertEqual(backgroundCount, static_cast<size_t>(2));
    XCTAssertGreaterThan(codeTextCount, backgroundCount);
    XCTAssertTrue(linkHasColor);
}

- (void)testUnderlineProducesOneRulePerWrappedLine {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    const std::shared_ptr<md::ParagraphLayoutRuntime> runtime = createIOSParagraphRuntime("PingFangSC", 14);
    builder.setParagraphLayoutRuntime(runtime);
    builder.parse("<u>这是一条很长的下划线，这是一条很长的下划线，这是一条很长的下划线</u>");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);
    const md::ParagraphRenderNode* paragraphObject = nullptr;
    std::function<void(const md::RenderNode&)> findParagraph = [&](const md::RenderNode& object) {
            if (!paragraphObject && object.kind() == md::RenderNodeKind::Paragraph) {
                paragraphObject = static_cast<const md::ParagraphRenderNode*>(&object);
            }
            for (const auto& child : object.children()) {
                if (child) findParagraph(*child);
            }
    };
    findParagraph(*tree->layoutRoot());
    XCTAssertTrue(paragraphObject != nullptr);
    XCTAssertTrue(paragraphObject->sourceRange().isValid());
    XCTAssertTrue(paragraphObject->usesTransactionLayout());
    const std::shared_ptr<const md::ParagraphLayoutTransactionResult> transaction = paragraphObject->transactionResult();
    XCTAssertTrue(transaction && transaction->ready());
    XCTAssertGreaterThan(transaction->paragraphFrame.lines.size(), static_cast<size_t>(1));
    const md::ParagraphFragmentProjection fragments = md::ParagraphFragmentBuilder::build(*transaction);
    XCTAssertTrue(fragments.ready());
    const md::RenderPlan plan = tree->buildRenderPlan();

    std::vector<md::FrameRect> rules;
    for (const auto& command : plan.commands) {
        if (command.type == md::FrameRenderCommandType::DrawRule && command.payload.semantic == md::RenderSemantic::Underline) {
            rules.push_back(command.payload.rect);
        }
    }
    XCTAssertGreaterThan(rules.size(), static_cast<size_t>(1));
    for (size_t index = 1; index < rules.size(); ++index) {
        XCTAssertGreaterThan(rules[index].y, rules[index - 1].y);
        XCTAssertLessThanOrEqual(rules[index].width, param->maxWidth);
    }
}

- (void)testExtensionUnderlineWrapsAndContributesToDocumentHeight {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 361.0;
    param.fontSize = 14.0;
    param.lineSpace = 0.35;
    param.fontName = @"PingFangSC";
    param.align = MarklineAlignLeft;
    param.content = @"# 下划线\n<u>这是一条很长的下划线，这是一条很长的下划线，这是一条很长的下划线</u>";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    XCTAssertTrue(document.document != nullptr);
    if (!document || !document.document) return;

    const std::shared_ptr<const md::RenderPlan> plan = document.document->renderPlan();
    XCTAssertTrue(plan != nullptr);
    size_t underlineRuleCount = 0;
    double lastUnderlineBottom = 0.0;
    std::set<int> underlineTextLines;
    uint32_t firstUnderlineGlyph = 0;
    const auto tree = document.document->getRenderTree();
    for (const auto& command : plan->commands) {
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (command.type == md::FrameRenderCommandType::DrawText && fragment && fragment->sourceRange.start >= static_cast<int>(std::string(u8"# 下划线\n").size())) {
            if (fragment) underlineTextLines.insert(fragment->lineIndex);
            XCTAssertTrue(command.payload.retainedGlyphRun != nullptr);
            if (command.payload.retainedGlyphRun && !command.payload.retainedGlyphRun->glyphs.empty()) {
                if (firstUnderlineGlyph == 0) {
                    firstUnderlineGlyph = command.payload.retainedGlyphRun->glyphs.front().glyphId;
                }
                XCTAssertEqualWithAccuracy(command.payload.retainedGlyphRun->baselineY, command.payload.baseline, 0.01);
                XCTAssertEqualWithAccuracy(command.payload.retainedGlyphRun->glyphs.front().y, command.payload.baseline, 0.01);
            }
        }
        if (command.type != md::FrameRenderCommandType::DrawRule || command.payload.semantic != md::RenderSemantic::Underline) continue;
        ++underlineRuleCount;
        lastUnderlineBottom = std::max(lastUnderlineBottom, command.payload.visibleRect.y + command.payload.visibleRect.height);
    }
    XCTAssertGreaterThan(underlineTextLines.size(), static_cast<size_t>(1));
    XCTAssertGreaterThan(underlineRuleCount, static_cast<size_t>(1));
    CTFontRef coreTextFont = CTFontCreateWithName(CFSTR("PingFangSC-Regular"), 14.0, nullptr);
    UniChar firstCharacter = 0x8FD9;
    CGGlyph coreTextGlyph = 0;
    XCTAssertTrue(coreTextFont != nullptr);
    XCTAssertTrue(CTFontGetGlyphsForCharacters(coreTextFont, &firstCharacter, &coreTextGlyph, 1));
    XCTAssertEqual(firstUnderlineGlyph, static_cast<uint32_t>(coreTextGlyph));
    if (coreTextFont) CFRelease(coreTextFont);
    XCTAssertGreaterThanOrEqual(static_cast<double>(document.height), lastUnderlineBottom);
}

- (void)testHorizontalRuleOwnsVerticalSpacing {
    md::RuleRenderNode rule(1.0, 8.0);
    md::LayoutEnvironment environment;
    environment.constraints.maxWidth = 320.0;

    const md::IntrinsicSize size = rule.measure(environment);
    rule.layout(environment);

    XCTAssertEqualWithAccuracy(size.height, 17.0, 0.01);
    XCTAssertEqualWithAccuracy(rule.rect().height, 17.0, 0.01);
    XCTAssertEqual(rule.localRenderItems().size(), static_cast<size_t>(1));
    const md::FrameRect line = rule.localRenderItems().front().rect;
    XCTAssertEqualWithAccuracy(line.y, 8.0, 0.01);
    XCTAssertEqualWithAccuracy(line.height, 1.0, 0.01);
    XCTAssertEqualWithAccuracy(rule.rect().height - line.y - line.height, 8.0, 0.01);
}

- (void)testRuleOnlyRenderPlanCountsAsPaintedContent {
    md::RenderPlan plan;
    plan.usesRenderTree = true;
    plan.publicationOutcome = md::TextPublicationOutcome::Committed;

    md::FrameRenderCommand command;
    command.type = md::FrameRenderCommandType::DrawRule;
    command.frameType = md::FrameTypeRule;
    command.payload.rect = {0.0, 8.0, 320.0, 1.0};
    command.payload.visibleRect = command.payload.rect;
    plan.commands.push_back(command);

    CountingGraphics backend;
    const md::RenderPlanPaintResult result = backend.paint(std::make_shared<const md::RenderPlan>(plan));

    XCTAssertTrue(result.publishable);
    XCTAssertEqual(result.directRuleCommands, static_cast<size_t>(1));
    XCTAssertEqual(result.paintedCommands(), static_cast<size_t>(1));
}

- (void)testStyledLinksKeepInteractionOnTextLeaves {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("[plain](https://plain.test) **[bold](https://bold.test)** "
                  "*[italic](https://italic.test)* [`code`](https://code.test)");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);
    const md::RenderPlan plan = tree->buildRenderPlan();

    bool plain = false;
    bool bold = false;
    bool italic = false;
    bool code = false;
    for (const auto& command : plan.commands) {
        const md::FrameRenderItem* fragment = tree->fragment(command.fragmentId);
        if (command.type != md::FrameRenderCommandType::DrawText || !fragment || fragment->role != md::HitRegionRoleLink) continue;
        if (fragment->url == "https://plain.test") plain = true;
        if (fragment->url == "https://bold.test") {
            bold = (command.payload.textData().fontStyle & md::Font::BOLD) != 0;
        }
        if (fragment->url == "https://italic.test") {
            italic = (command.payload.textData().fontStyle & md::Font::ITALIC) != 0;
        }
        if (fragment->url == "https://code.test") {
            code = command.payload.semantic == md::RenderSemantic::InlineCode;
        }
    }

    XCTAssertTrue(plain);
    XCTAssertTrue(bold);
    XCTAssertTrue(italic);
    XCTAssertTrue(code);
}

- (void)testStyledLinksCreateEventsWithTransactionLayout {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    struct Case {
        std::string markdown;
        std::string url;
    };
    const std::vector<Case> cases = {
        {"**[bold](https://bold.test)**", "https://bold.test"},
        {"*[italic](https://italic.test)*", "https://italic.test"},
        {"[**inner bold**](https://inner-bold.test)", "https://inner-bold.test"},
        {"[***bold italic***](https://both.test)", "https://both.test"}
    };

    for (const Case& testCase : cases) {
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 14));
        const auto document = builder.build(testCase.markdown);
        XCTAssertTrue(document != nullptr, @"markdown: %s", testCase.markdown.c_str());
        if (!document) continue;

        const auto plan = document->renderPlan();
        const auto tree = document->getRenderTree();
        const auto link = std::find_if(plan->commands.begin(), plan->commands.end(), [&](const md::FrameRenderCommand& command) {
            const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
            return fragment && fragment->role == md::HitRegionRoleLink && fragment->url == testCase.url;
        });
        XCTAssertTrue(link != plan->commands.end(), @"markdown: %s", testCase.markdown.c_str());
        if (link == plan->commands.end()) continue;

        const md::FrameRect& rect = link->payload.visibleRect;
        const auto event = document->createActivateEvent(rect.x + rect.width * 0.5, rect.y + rect.height * 0.5);
        XCTAssertTrue(event != nullptr, @"markdown: %s", testCase.markdown.c_str());
        if (!event) continue;
        XCTAssertEqual(event->target().role(), md::HitRegionRoleLink);
        XCTAssertEqual(event->target().url(), testCase.url);
        XCTAssertFalse(event->path().empty());
        XCTAssertEqual(event->path().nodeIdentifiers().front(), 0);
        XCTAssertEqual(event->path().nodeIdentifiers().back(), event->target().identifier());
        XCTAssertTrue(event->path().contains(event->target().identifier()));
        const md::FrameRenderItem* linkFragment = tree->fragment(link->fragmentId);
        XCTAssertTrue(linkFragment != nullptr);
        if (linkFragment) XCTAssertEqual(linkFragment->interactionTargetId, event->target().identifier());
    }
}

- (void)testDeepStyledMultilineLinkUsesOneLogicalEventTarget {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 150.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 14));
    const auto document = builder.build("before [***deep styled link that wraps across several lines***](https://deep.test) after");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const auto plan = document->renderPlan();
    const auto tree = document->getRenderTree();
    std::vector<const md::FrameRenderCommand *> linkCommands;
    for (const md::FrameRenderCommand& command : plan->commands) {
        if (command.type != md::FrameRenderCommandType::DrawText) continue;
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (fragment && fragment->url == "https://deep.test") linkCommands.push_back(&command);
    }
    XCTAssertGreaterThanOrEqual(linkCommands.size(), static_cast<size_t>(2));
    if (linkCommands.empty()) return;

    int targetIdentifier = -1;
    for (const md::FrameRenderCommand *command : linkCommands) {
        const md::FrameRect& rect = command->payload.visibleRect;
        const auto event = document->createActivateEvent(rect.x + rect.width * 0.5, rect.y + rect.height * 0.5);
        XCTAssertTrue(event != nullptr);
        if (!event) continue;
        if (targetIdentifier < 0) targetIdentifier = event->target().identifier();
        XCTAssertEqual(event->target().identifier(), targetIdentifier);
        const md::FrameRenderItem* fragment = tree->fragment(command->fragmentId);
        XCTAssertTrue(fragment != nullptr);
        if (fragment) XCTAssertEqual(fragment->interactionTargetId, targetIdentifier);
        XCTAssertEqual(event->path().nodeIdentifiers().back(), targetIdentifier);
    }

    const auto plainFragment = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& item) {
        return item.type == md::FrameTypeInline && !item.textData().text.empty() && item.interactionTargetId < 0 && item.sourceRange.isValid() && item.sourceRange.start == 0 && item.rect.width > 4.0 && item.rect.height > 0.0;
    });
    XCTAssertTrue(plainFragment != tree->queryIndex().end());
    if (plainFragment == tree->queryIndex().end()) return;
    XCTAssertTrue(document->createActivateEvent(plainFragment->rect.x + plainFragment->rect.width * 0.5, plainFragment->rect.y + plainFragment->rect.height * 0.5) == nullptr);
}

- (void)testEqualUrlsKeepDistinctLogicalEventOwners {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 220.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 14));
    const auto document = builder.build("**[first alpha](https://same.test)** between *[second beta](https://same.test)*");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    std::unordered_map<std::string, int> targetByOwner;
    const auto plan = document->renderPlan();
    const auto tree = document->getRenderTree();
    for (const md::FrameRenderCommand& command : plan->commands) {
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (command.type != md::FrameRenderCommandType::DrawText || !fragment || fragment->url != "https://same.test") continue;
        XCTAssertFalse(fragment->interactionOwnerId.empty());
        const md::FrameRect& rect = command.payload.visibleRect;
        const auto event = document->createActivateEvent(rect.x + rect.width * 0.5, rect.y + rect.height * 0.5);
        XCTAssertTrue(event != nullptr);
        if (!event) continue;
        const auto inserted = targetByOwner.emplace(fragment->interactionOwnerId, event->target().identifier());
        if (!inserted.second) XCTAssertEqual(inserted.first->second, event->target().identifier());
        XCTAssertEqual(fragment->interactionTargetId, event->target().identifier());
    }
    XCTAssertEqual(targetByOwner.size(), static_cast<size_t>(2));
    if (targetByOwner.size() == 2) {
        auto first = targetByOwner.begin();
        auto second = std::next(first);
        XCTAssertNotEqual(first->second, second->second);
    }
}

- (void)testEveryRenderObjectHasUniqueStableIdentity {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 14));
    const auto document = builder.build("# Heading\n\n> quoted **text**\n\n- [x] task\n- [link](https://identity.test)\n\n| A | B |\n| - | - |\n| one | two |\n\n```cpp\nint value = 1;\n```");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const auto snapshot = document->getRenderTree()->renderSnapshot();
    XCTAssertTrue(snapshot != nullptr);
    if (!snapshot) return;
    std::set<std::string> stableIds;
    for (const md::LayoutNodeRecord& node : snapshot->nodes()) {
        XCTAssertGreaterThanOrEqual(node.nodeId, 0);
        XCTAssertFalse(node.stableNodeId.empty());
        XCTAssertTrue(stableIds.insert(node.stableNodeId).second);
    }
    XCTAssertGreaterThan(stableIds.size(), static_cast<size_t>(10));
}

- (void)testRenderPlanIsAProjectionOfThePublishedRenderSnapshot {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 14));
    const auto document = builder.build("before [***linked text***](https://snapshot.test) and `inline code` after");
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const auto tree = document->getRenderTree();
    const auto snapshot = tree->renderSnapshot();
    const auto plan = document->renderPlan();
    XCTAssertTrue(snapshot != nullptr);
    XCTAssertTrue(plan != nullptr);
    if (!snapshot || !plan) return;
    XCTAssertEqual(plan->commands.size(), snapshot->fragments().size());
    XCTAssertEqual(plan->blockContainerPlacements.size(), snapshot->blockContainerPlacements().size());
    XCTAssertEqualWithAccuracy(plan->layoutWidth, snapshot->layoutWidth(), 0.01);
    XCTAssertEqual(plan->documentGeneration, snapshot->documentGeneration());

    bool foundRetainedGlyphs = false;
    for (size_t index = 0; index < plan->commands.size(); ++index) {
        const md::FrameRenderCommand& command = plan->commands[index];
        const md::FrameRenderItem& fragment = snapshot->fragments()[index];
        XCTAssertEqual(command.fragmentId, fragment.id);
        XCTAssertEqual(command.frameType, fragment.type);
        XCTAssertEqualWithAccuracy(command.payload.rect.x, fragment.rect.x, 0.01);
        XCTAssertEqualWithAccuracy(command.payload.rect.y, fragment.rect.y, 0.01);
        XCTAssertEqualWithAccuracy(command.payload.rect.width, fragment.rect.width, 0.01);
        XCTAssertEqualWithAccuracy(command.payload.rect.height, fragment.rect.height, 0.01);
        XCTAssertEqual(command.blockContainerId, fragment.blockContainerId);
        if (fragment.retainedGlyphRun) {
            foundRetainedGlyphs = true;
            XCTAssertEqual(command.payload.retainedGlyphRun, fragment.retainedGlyphRun);
        }
    }
    XCTAssertTrue(foundRetainedGlyphs);
}

- (void)testLinkColorIsCapturedByPublishedRenderPlan {
    md::MLLayoutConfig& config = md::MLLayoutConfig::Instance();
    const std::shared_ptr<md::Color> previous = config.getLinkForegroundColor();
    const std::shared_ptr<md::GraphicsFactory> graphicsFactory = md::FactoryProvider::getInstance()->getGraphicsFactory();
    const std::shared_ptr<md::Color> first = graphicsFactory->createColor(20, 80, 160);
    const std::shared_ptr<md::Color> second = graphicsFactory->createColor(180, 40, 60);
    config.setLinkForegroundColor(first);

    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("[stable](https://example.com)");
    config.setLinkForegroundColor(second);

    std::shared_ptr<md::Color> publishedColor;
    if (document && document->renderPlan()) {
        const auto tree = document->getRenderTree();
        for (const auto& command : document->renderPlan()->commands) {
            const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
            if (fragment && fragment->role == md::HitRegionRoleLink && command.payload.hasTextPayload()) {
                publishedColor = command.payload.foregroundColor;
                break;
            }
        }
    }
    config.setLinkForegroundColor(previous);

    XCTAssertTrue(document != nullptr);
    XCTAssertTrue(publishedColor == first);
}

- (void)testMixedParagraphKeepsRetainedTextAndImageGeometry {
    for (double width : {96.0, 320.0}) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = width;
        param->fontSize = 14.0;
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        installIOSImageProvider(builder);
        const auto document = builder.build("before <img src=\"https://example.com/mixed.png\" alt=\"image\" width=\"40\" height=\"48\"> after");
        XCTAssertTrue(document != nullptr);
        if (!document || !document->renderPlan()) continue;
        const auto tree = document->getRenderTree();
        size_t images = 0;
        std::string text;
        for (const auto& fragment : tree->queryIndex()) {
            if (fragment.type == md::FrameTypeInline && !fragment.textData().text.empty()) {
                XCTAssertTrue(fragment.retainedGlyphRun != nullptr);
                text += fragment.textData().text;
            }
            if (fragment.type != md::FrameTypeCustomView) continue;
            ++images;
            XCTAssertTrue(fragment.platformView != nullptr);
            XCTAssertFalse(fragment.stableNodeId.empty());
            XCTAssertEqualWithAccuracy(fragment.rect.width, 40.0, 0.01);
            XCTAssertEqualWithAccuracy(fragment.rect.height, 48.0, 0.01);
            XCTAssertLessThanOrEqual(fragment.rect.x + fragment.rect.width, width + 0.01);
            XCTAssertLessThanOrEqual(fragment.rect.y + fragment.rect.height, tree->layoutRoot()->rect().height + 0.01);
            const auto hit = tree->hitTest(fragment.rect.x + 1.0, fragment.rect.y + 1.0);
            XCTAssertTrue(hit.hasTarget);
            XCTAssertEqual(hit.target.role(), md::HitRegionRoleImage);
        }
        XCTAssertEqual(images, size_t(1));
        XCTAssertEqual(text, std::string("before  after"));
        XCTAssertTrue(document->renderPlan()->validate().ready());
    }
}

- (void)testRTLImageReordersWithSurroundingRetainedText {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->align = md::Align::Natural;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    installIOSImageProvider(builder);
    const std::string source = "אב <img src=\"https://example.com/rtl.png\" width=\"40\" height=\"32\"> גד";
    const auto document = builder.build(source);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto& fragments = document->getRenderTree()->queryIndex();
    const auto image = std::find_if(fragments.begin(), fragments.end(), [](const md::FrameRenderItem& item) { return item.type == md::FrameTypeCustomView; });
    XCTAssertTrue(image != fragments.end());
    if (image == fragments.end()) return;
    size_t before = 0;
    size_t after = 0;
    for (const auto& item : fragments) {
        if (!item.retainedGlyphRun) continue;
        if (item.sourceRange.end <= image->sourceRange.start) {
            ++before;
            XCTAssertGreaterThanOrEqual(item.rect.x + 0.01, image->rect.x + image->rect.width);
        }
        if (item.sourceRange.start >= image->sourceRange.end) {
            ++after;
            XCTAssertLessThanOrEqual(item.rect.x + item.rect.width, image->rect.x + 0.01);
        }
    }
    XCTAssertGreaterThan(before, size_t(0));
    XCTAssertGreaterThan(after, size_t(0));
    XCTAssertTrue(document->renderPlan()->validate().ready());
}

- (void)testBlockedEmptyImageAndUnavailableCustomViewKeepTextFallback {
    for (NSString *source in @[@"before ![](javascript:bad) after", @"before <markline-widget>fallback</markline-widget> after"]) {
        MarklineParam *param = [[MarklineParam alloc] init];
        param.content = source;
        param.maxWidth = 320.0;
        param.allowedCustomHTMLTags = @[@"markline-widget"];
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document);
        if (!document.document || !document.document->renderPlan()) continue;
        std::string text;
        for (const auto& command : document.document->renderPlan()->commands) {
            XCTAssertNotEqual(command.type, md::FrameRenderCommandType::DrawCustomView);
            if (command.type == md::FrameRenderCommandType::DrawText) text += command.payload.textData().text;
        }
        XCTAssertNotEqual(text.find("before"), std::string::npos);
        XCTAssertNotEqual(text.find("after"), std::string::npos);
    }
}

- (void)testCustomElementReusesMountedViewAcrossPublicationsAndKeepsHostsIndependent {
    __block NSUInteger factories = 0;
    __block uint64_t revision = 0;
    MarklineCustomElementProvider *provider = [[MarklineCustomElementProvider alloc] initWithPrepare:^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        return [[[MarklinePreparedCustomElement alloc] initWithWidth:64 height:18 depth:6 markdownRect:CGRectZero accessibilityText:@"Badge" factory:^UIView *(CGSize size, CGRect body) {
            ++factories;
            return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
        }] withRevision:revision];
    }];
    MarklineParam *param = [MarklineParam new]; param.maxWidth = 240;
    param.customElements = @[[MarklineCustomElementRegistration tag:@"badge" structure:MarklineCustomElementStructureInline provider:provider]];
    param.content = @"Before <badge>Ready</badge> after.\n\nTail.";
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:param];
    param.content = [param.content stringByAppendingString:@"\nMore."];
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(first); XCTAssertNotNil(next); XCTAssertEqual(factories, 0u);
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0,0,240,200)];
    UIView *otherHost = [[UIView alloc] initWithFrame:host.frame];
    md::Graphics2D_iOS graphics, other; graphics.parentView = host; other.parentView = otherHost;
    UIGraphicsBeginImageContextWithOptions(host.bounds.size, NO, 1);
    CGContextRef context = UIGraphicsGetCurrentContext(); graphics.setContext(context); other.setContext(context);
    XCTAssertTrue(graphics.paint(first.document->renderPlan()).publishable);
    UIView *original = host.subviews.firstObject;
    XCTAssertEqual(factories, 1u);
    XCTAssertTrue(graphics.paint(next.document->renderPlan()).publishable);
    XCTAssertEqual(host.subviews.firstObject, original); XCTAssertEqual(factories, 1u);
    XCTAssertTrue(other.paint(next.document->renderPlan()).publishable);
    XCTAssertEqual(factories, 2u); XCTAssertNotEqual(otherHost.subviews.firstObject, original);
    XCTAssertEqual(original.superview, host);
    XCTAssertTrue(other.paint(next.document->renderPlan()).publishable);
    XCTAssertEqual(factories, 2u);
    revision = 1;
    MarklineDocument *changed = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(changed);
    XCTAssertTrue(graphics.paint(changed.document->renderPlan()).publishable);
    XCTAssertEqual(factories, 3u);
    XCTAssertNotEqual(host.subviews.firstObject, original);
    graphics.setContext(nullptr); other.setContext(nullptr); UIGraphicsEndImageContext();
}

- (void)testCachedImagePreparationReusesOnlyReadyProductsAndKeepsViewsLazy {
    __block NSUInteger preparations = 0, factories = 0;
    MarklineCustomElementRegistration *registration = [MarklineCustomElementRegistration cachedImageWithPrepare:
        ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
            ++preparations;
            return [[MarklinePreparedCustomElement alloc] initWithWidth:32 height:16 depth:0
                markdownRect:CGRectZero accessibilityText:request.body factory:^UIView *(CGSize size, CGRect body) {
                    ++factories;
                    return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
                }];
        }];
    md::CustomElementRequest input;
    input.key = md::CustomElementKey::image(); input.stableNodeId = "image-one";
    input.body = "Alt"; input.attributes["src"] = "https://example.test/image.png";
    input.sourceRange = {0, 32};
    md::CustomElementLayoutContext layout; layout.constraints.maxWidth = 240;
    auto *request = [[MarklineCustomElementRequest alloc] initWithCoreRequest:input];
    auto *context = [[MarklineCustomElementContext alloc] initWithCoreContext:layout];
    auto *first = registration.provider.prepare(request, context);
    auto *second = registration.provider.prepare(request, context);
    XCTAssertEqual(first, second); XCTAssertEqual(preparations, 1u); XCTAssertEqual(factories, 0u);
    auto a = [first coreElement], b = [second coreElement];
    XCTAssertNotEqual(a->hostedView.get(), b->hostedView.get());
    layout.constraints.maxWidth = 180;
    registration.provider.prepare(request, [[MarklineCustomElementContext alloc] initWithCoreContext:layout]);
    XCTAssertEqual(preparations, 2u);
    input.attributes["src"] = "https://example.test/other.png";
    registration.provider.prepare([[MarklineCustomElementRequest alloc] initWithCoreRequest:input], context);
    XCTAssertEqual(preparations, 3u); XCTAssertEqual(factories, 0u);
}

- (void)testCachedImageRetriesFailedAndPendingPreparations {
    __block NSUInteger calls = 0;
    MarklineCustomElementRegistration *registration = [MarklineCustomElementRegistration cachedImageWithPrepare:
        ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
            if (++calls == 1) return nil;
            MarklinePreparedCustomElement *product = [[MarklinePreparedCustomElement alloc] initWithWidth:32 height:16
                depth:0 markdownRect:CGRectZero accessibilityText:@"Image" factory:^UIView *(CGSize size, CGRect body) {
                    return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
                }];
            return calls == 2 ? [product pending] : product;
        }];
    md::CustomElementRequest input; input.key = md::CustomElementKey::image(); input.stableNodeId = "retry-image";
    md::CustomElementLayoutContext layout; layout.constraints.maxWidth = 240;
    auto *request = [[MarklineCustomElementRequest alloc] initWithCoreRequest:input];
    auto *context = [[MarklineCustomElementContext alloc] initWithCoreContext:layout];
    XCTAssertNil(registration.provider.prepare(request, context));
    XCTAssertEqual(registration.provider.prepare(request, context).status, MarklineCustomElementStatusPending);
    auto *ready = registration.provider.prepare(request, context);
    XCTAssertEqual(ready.status, MarklineCustomElementStatusReady);
    XCTAssertEqual(registration.provider.prepare(request, context), ready);
    XCTAssertEqual(calls, 3u);
}

- (void)testCustomElementDrawableUsesPreparedImageWithoutSubview {
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(4, 4), NO, 1);
    [UIColor.greenColor setFill]; UIRectFill(CGRectMake(0, 0, 4, 4));
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    __block NSUInteger preparations = 0;
    MarklineParam *param = [MarklineParam new];
    param.content = @"Before <badge alt=\"Badge\"/> after"; param.maxWidth = 240;
    param.customElements = customTag(@"badge", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        ++preparations;
        XCTAssertGreaterThan(context.rasterScale, 0);
        return [[MarklinePreparedCustomElement alloc] initWithImage:image.CGImage width:32 height:16 depth:4 accessibilityText:@"Badge"];
    });
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document); XCTAssertGreaterThan(preparations, 0u);
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 240, 100)];
    auto graphics = std::make_shared<md::Graphics2D_iOS>(); graphics->parentView = host;
    std::vector<uint8_t> pixels(240 * 100 * 4);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(pixels.data(), 240, 100, 8, 240 * 4, space, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space); XCTAssertNotEqual(context, nullptr);
    graphics->setContext(context);
    const auto before = preparations;
    XCTAssertTrue(graphics->paint(document.document->renderPlan()).publishable);
    graphics->setContext(nullptr); CGContextRelease(context);
    XCTAssertEqual(preparations, before); XCTAssertEqual(host.subviews.count, 0u);
    size_t green = 0;
    for (size_t i = 0; i < pixels.size(); i += 4) if (pixels[i + 1] > 200 && pixels[i] < 20 && pixels[i + 2] < 20) ++green;
    XCTAssertGreaterThan(green, 100u);
}

- (void)testCustomMeasurementUsesQuoteWidthAndDefersNativeView {
    __block NSUInteger mounts = 0;
    __block NSUInteger measurements = 0;
    __block double measuredWidth = 0;
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"> <adaptive-widget />";
    param.maxWidth = 240;
    param.allowedCustomHTMLTags = @[@"adaptive-widget"];
    param.customElements = customTag(@"adaptive-widget", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        ++measurements;
        measuredWidth = context.maximumSize.width;
        XCTAssertGreaterThan(context.fontSize, 0.0);
        double width = context.maximumSize.width, height = 4800 / width;
        return [[MarklinePreparedCustomElement alloc] initWithWidth:width height:height depth:4 markdownRect:CGRectZero accessibilityText:@"" factory:^UIView *(CGSize size, CGRect rect) {
            ++mounts;
            XCTAssertTrue(NSThread.isMainThread);
            XCTAssertEqualWithAccuracy(size.width, measuredWidth, 0.01);
            XCTAssertEqualWithAccuracy(size.height, 4800 / size.width + 4, 0.01);
            return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
        }];
    });
    for (NSNumber *width in @[@240, @120]) {
        param.maxWidth = width.doubleValue;
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document);
        XCTAssertEqual(mounts, 0u);
        XCTAssertGreaterThan(measurements, 0u);
        XCTAssertGreaterThan(measuredWidth, 0.0);
        XCTAssertLessThan(measuredWidth, param.maxWidth);
        NSUInteger attachments = 0;
        for (const auto& fragment : document.document->getRenderTree()->queryIndex()) {
            if (fragment.type != md::FrameTypeCustomView) continue;
            ++attachments;
            XCTAssertEqualWithAccuracy(fragment.rect.width, measuredWidth, 0.01);
            XCTAssertEqualWithAccuracy(fragment.rect.height, 4800 / measuredWidth + 4, 0.01);
        }
        XCTAssertEqual(attachments, 1u);
        UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0, 0, param.maxWidth, 200)];
        auto graphics = std::make_shared<md::Graphics2D_iOS>();
        graphics->parentView = host;
        UIGraphicsBeginImageContextWithOptions(host.bounds.size, NO, 1);
        graphics->setContext(UIGraphicsGetCurrentContext());
        XCTAssertTrue(graphics->paint(document.document->renderPlan()).publishable);
        graphics->setContext(nullptr);
        UIGraphicsEndImageContext();
        XCTAssertEqual(mounts, 1u);
        mounts = 0;
    }
}

- (void)testMixedCustomAttachmentReservesDescentWithoutCreatingView {
    __block NSUInteger mounts = 0;
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"before <markline-widget /> after";
    param.maxWidth = 320.0;
    param.allowedCustomHTMLTags = @[@"markline-widget"];
    param.customElements = customTag(@"markline-widget", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        return [[MarklinePreparedCustomElement alloc] initWithWidth:24 height:40 depth:8 markdownRect:CGRectZero accessibilityText:@"" factory:^UIView *(CGSize size, CGRect rect) {
            ++mounts;
            return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
        }];
    });
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    XCTAssertEqual(mounts, 0u);
    size_t attachments = 0;
    if (!document.document || !document.document->getRenderTree()) return;
    for (const auto& fragment : document.document->getRenderTree()->queryIndex()) {
        if (fragment.type == md::FrameTypeInline && !fragment.textData().text.empty()) XCTAssertTrue(fragment.retainedGlyphRun != nullptr);
        if (fragment.type != md::FrameTypeCustomView) continue;
        ++attachments;
        XCTAssertEqualWithAccuracy(fragment.rect.height, 48.0, 0.01);
        XCTAssertEqualWithAccuracy(fragment.baseline - fragment.rect.y, 40.0, 0.01);
        XCTAssertTrue(fragment.platformView != nullptr);
    }
    XCTAssertEqual(attachments, size_t(1));
    XCTAssertTrue(document.document->renderPlan()->validate().ready());
}

- (void)testIOSImageUsesCustomViewRenderObjectWithStablePlaceholderSize {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    installIOSImageProvider(builder);
    builder.parse("![Sample image](https://example.com/sample.jpg \"Title\")");
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree != nullptr);

    const md::RenderPlan plan = tree->buildRenderPlan();
    bool foundImage = false;
    for (const auto& command : plan.commands) {
        const md::FrameRenderItem* fragment = tree->fragment(command.fragmentId);
        if (command.type != md::FrameRenderCommandType::DrawCustomView || !fragment || fragment->role != md::HitRegionRoleImage) continue;
        XCTAssertEqual(fragment->url, std::string("https://example.com/sample.jpg"));
        XCTAssertEqual(fragment->textData().text, std::string("Sample image"));
        XCTAssertEqualWithAccuracy(command.payload.rect.width, 320.0, 0.01);
        XCTAssertEqualWithAccuracy(command.payload.rect.height, 180.0, 0.01);
        XCTAssertTrue(command.payload.platformView != nullptr);
        foundImage = true;
    }
    XCTAssertTrue(foundImage);
    XCTAssertTrue(plan.validate().ready());
}

- (void)testIOSImageDataSurvivesDeferredViewCreation {
    std::weak_ptr<md::MLImageData> imageDataLifetime;
    std::unique_ptr<md::RenderNode> renderNode;
    {
        const auto imageData = std::make_shared<md::MLImageData>(md::MLImageData{"", "Shared image", "Title", 123.0, 45.0});
        imageDataLifetime = imageData;
        auto param = std::make_shared<md::MLBuildParam>();
        ViewRenderBlock create = ^UIView *(NSDictionary *, double, double, double) {
            return [[ImageView_iOS alloc] initWithImageData:imageData buildParam:param deferLoading:YES];
        };
        auto product = std::make_shared<md::PreparedCustomElement>(); product->size = {123, 45, 0};
        product->hostedView = std::make_shared<md::View_iOS>(123, 45, 0, create, @{});
        renderNode = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{123, 123, 45}, md::RenderNodeKind::CustomView);
        renderNode->setPlatformView(std::make_shared<md::CustomElementView>(product));
    }
    XCTAssertFalse(imageDataLifetime.expired());

    @autoreleasepool {
        UIView *view = (__bridge UIView *)renderNode->platformView()->getNativeView();
        XCTAssertNotNil(view);
        XCTAssertEqualWithAccuracy(view.frame.size.width, 123.0, 0.01);
        XCTAssertEqualWithAccuracy(view.frame.size.height, 45.0, 0.01);
        renderNode.reset();
        XCTAssertFalse(imageDataLifetime.expired());
        const auto retainedData = imageDataLifetime.lock();
        if (retainedData) XCTAssertEqual(retainedData->alt, std::string("Shared image"));
        XCTAssertEqualWithAccuracy(view.frame.size.width, 123.0, 0.01);
    }
    XCTAssertTrue(imageDataLifetime.expired());
}

- (void)testIOSCustomHtmlRequiresExplicitWhitelistAndReachesGenerator {
    __block NSUInteger blockedGenerationCount = 0;
    MarklineParam *blockedParam = [[MarklineParam alloc] init];
    blockedParam.content = @"before <markline-widget id=\"blocked\" /> after";
    blockedParam.maxWidth = 320.0;
    MarklineDocument *blockedDocument = [MarklineEngine buildDocumentWithParam:blockedParam];
    XCTAssertNotNil(blockedDocument);
    XCTAssertEqual(blockedGenerationCount, 0u);

    __block NSUInteger allowedGenerationCount = 0;
    MarklineParam *allowedParam = [blockedParam copy];
    allowedParam.allowedCustomHTMLTags = @[@"MARKLINE-WIDGET"];
    allowedParam.customElements = customTag(@"MARKLINE-WIDGET", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        ++allowedGenerationCount;
        XCTAssertEqualObjects(request.tag, @"markline-widget");
        XCTAssertEqualObjects(request.attributes[@"id"], @"blocked");
        return [[MarklinePreparedCustomElement alloc] initWithWidth:24 height:12 depth:0 markdownRect:CGRectZero accessibilityText:@"" factory:^UIView *(CGSize size, CGRect rect) {
            return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
        }];
    });
    MarklineDocument *allowedDocument = [MarklineEngine buildDocumentWithParam:allowedParam];
    XCTAssertNotNil(allowedDocument);
    XCTAssertEqual(allowedGenerationCount, 1u);
    bool foundCustomView = false;
    if (allowedDocument.document && allowedDocument.document->renderPlan()) {
        for (const auto& command : allowedDocument.document->renderPlan()->commands) {
            if (command.type == md::FrameRenderCommandType::DrawCustomView) {
                foundCustomView = true;
                break;
            }
        }
    }
    XCTAssertTrue(foundCustomView);
}

- (void)testCustomHtmlWhitelistCannotOverrideBuiltinScriptTags {
    __block NSUInteger generationCount = 0;
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"value<sup>2</sup> and H<sub>2</sub>O";
    param.maxWidth = 320.0;
    param.allowedCustomHTMLTags = @[@"sup", @"sub"];
    param.customElements = customTag(@"sup", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) { ++generationCount; return nil; });

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    XCTAssertEqual(generationCount, 0u);
    XCTAssertTrue(document.document && document.document->renderPlan() && document.document->renderPlan()->validate().ready());
}

- (void)testSafeBuiltinInlineHtmlPreservesSemanticsAndSanitizesUrls {
    md::MarkdownParser parser;
    parser.parse("Before <a href=\"https://example.com/raw\">raw link</a> "
                 "<span class=\"label\">nested <b>text</b></span> "
                 "<img src=\"https://example.com/image.png\" alt=\"sample\" width=\"40\" height=\"20\"> "
                 "<a href=\"javascript:alert(1)\">blocked link</a> after");

    const std::shared_ptr<md::SyntaxNode> root = parser.rootNode();
    XCTAssertTrue(root != nullptr);
    const std::vector<std::shared_ptr<md::SyntaxNode>> links = nodesNamed(root, "a");
    const std::vector<std::shared_ptr<md::SyntaxNode>> images = nodesNamed(root, "img");
    const std::vector<std::shared_ptr<md::SyntaxNode>> spans = nodesNamed(root, "span");
    XCTAssertEqual(links.size(), 2u);
    XCTAssertEqual(images.size(), 1u);
    XCTAssertEqual(spans.size(), 1u);
    if (links.size() == 2u) {
        XCTAssertEqual(links[0]->mAttributes["href"], std::string("https://example.com/raw"));
        const std::string empty;
        XCTAssertEqual(links[1]->mAttributes["href"], empty);
        XCTAssertEqual(links[1]->mAttributes["blocked_url"], std::string("true"));
    }
    if (images.size() == 1u) {
        XCTAssertEqual(images[0]->mAttributes["src"], std::string("https://example.com/image.png"));
        XCTAssertEqual(images[0]->mAttributes["alt"], std::string("sample"));
    }
    XCTAssertNotEqual(parser.getRawContent().find("nested text"), std::string::npos);
}

- (void)testRawHtmlImageUsesPlatformFactoryAndUnsafeSourceFallsBackToAltText {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = false;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    installIOSImageProvider(builder);
    const auto document = builder.build("<img src=\"https://example.com/raw.png\" alt=\"raw image\" width=\"40\" height=\"20\"> and <img src=\"javascript:bad\" alt=\"blocked raw image\">");
    XCTAssertTrue(document != nullptr);
    if (!document || !document->renderPlan()) return;

    bool foundImage = false;
    std::string renderedText;
    const auto tree = document->getRenderTree();
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawText) renderedText += command.payload.textData().text;
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (command.type == md::FrameRenderCommandType::DrawCustomView && fragment &&
            fragment->role == md::HitRegionRoleImage && fragment->url == "https://example.com/raw.png") {
            foundImage = command.payload.platformView != nullptr;
        }
    }
    XCTAssertTrue(foundImage);
    XCTAssertNotEqual(renderedText.find("blocked raw image"), std::string::npos);
}

- (void)testUnsafeImageFallsBackToAltTextWithoutMountOrInteraction {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    installIOSImageProvider(builder);
    const auto document = builder.build("Before ![blocked image](javascript:alert) after");
    XCTAssertTrue(document != nullptr);
    if (!document || !document->renderPlan()) return;

    std::string renderedText;
    bool foundImage = false;
    for (const auto& command : document->renderPlan()->commands) {
        renderedText += command.payload.textData().text;
        const md::FrameRenderItem* fragment = document->getRenderTree() ? document->getRenderTree()->fragment(command.fragmentId) : nullptr;
        if (command.type == md::FrameRenderCommandType::DrawCustomView || (fragment && fragment->role == md::HitRegionRoleImage)) {
            foundImage = true;
        }
    }
    XCTAssertFalse(foundImage);
    XCTAssertNotEqual(renderedText.find("blocked image"), std::string::npos);
}

- (void)testStyledInlineBoundariesShapeSurroundingSpaces {
    const std::string source = "This is really ***really*** important text.";
    md::MarkdownParser parser;
    parser.parse(source);
    const std::shared_ptr<md::SyntaxNode> paragraph = firstNodeNamed(parser.rootNode(), "p");
    XCTAssertTrue(paragraph != nullptr);
    const std::vector<md::InlineItem> inlineItems = md::buildInlineItems(*paragraph);

    size_t shapedSpaceCount = 0;
    std::string visibleText;
    std::string boldItalicText;
    for (const auto& item : inlineItems) {
        visibleText += item.text;
        shapedSpaceCount += static_cast<size_t>(std::count(item.text.begin(), item.text.end(), ' '));
        if (item.style.bold && item.style.italic) boldItalicText += item.text;
    }
    XCTAssertEqual(shapedSpaceCount, static_cast<size_t>(5));
    XCTAssertEqual(visibleText, std::string("This is really really important text."));
    XCTAssertEqual(boldItalicText, std::string("really"));
}

- (void)testParserBudgetFailureCannotBuildAndReportsOnce {
    md::MarkdownParser parser;
    md::ParserLimits limits;
    limits.maxInputBytes = 8;
    parser.setLimits(limits);
    NSUInteger callbackCount = 0;
    std::string message;
    parser.setParseErrorCallback([&](const std::string& error) {
        ++callbackCount;
        message = error;
    });

    parser.parse("this input is too large");

    XCTAssertTrue(parser.budgetExceeded());
    XCTAssertTrue(parser.rootNode() == nullptr);
    XCTAssertTrue(parser.buildSpecNode() == nullptr);
    XCTAssertEqual(callbackCount, static_cast<NSUInteger>(1));
    XCTAssertNotEqual(message.find("byte budget"), std::string::npos);
}

- (void)testInvalidUtf8FailsBeforeAstConstructionAndReportsOnce {
    md::MarkdownParser parser;
    NSUInteger callbackCount = 0;
    std::string message;
    parser.setParseErrorCallback([&](const std::string& error) {
        ++callbackCount;
        message = error;
    });

    const char invalidBytes[] = {'o', 'k', static_cast<char>(0xff), 'b', 'a', 'd'};
    parser.parse(std::string(invalidBytes, sizeof(invalidBytes)));

    XCTAssertTrue(parser.rootNode() == nullptr);
    XCTAssertTrue(parser.buildSpecNode() == nullptr);
    XCTAssertEqual(callbackCount, static_cast<NSUInteger>(1));
    XCTAssertNotEqual(message.find("invalid UTF-8"), std::string::npos);
    XCTAssertEqual(parser.diagnostics().size(), static_cast<size_t>(1));
    if (parser.diagnostics().size() == 1) {
        XCTAssertEqual(parser.diagnostics().front().severity, md::ParserDiagnosticSeverity::Error);
        XCTAssertEqual(parser.diagnostics().front().kind, md::ParserDiagnosticKind::InvalidUtf8);
    }
}

- (void)testIOSAccessibilityUsesCoreSnapshotAndDispatchesActivateEvent {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"[Open Markline](https://example.com)\n\n- [x] Ship release";
    param.maxWidth = 320.0;
    param.fontName = @"System";
    param.fontSize = 16.0;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0.0, 0.0, param.maxWidth, document.height);
    [view layoutIfNeeded];
    NSArray<UIAccessibilityElement *> *elements = view.accessibilityElements;
    XCTAssertGreaterThan(elements.count, static_cast<NSUInteger>(0));

    UIAccessibilityElement *link = nil;
    BOOL foundTaskStatus = NO;
    for (UIAccessibilityElement *element in elements) {
        if ((element.accessibilityTraits & UIAccessibilityTraitLink) != 0) link = element;
        if ([element.accessibilityValue isEqualToString:@"Checked"]) foundTaskStatus = YES;
        XCTAssertFalse(CGRectIsEmpty(element.accessibilityFrameInContainerSpace));
    }
    XCTAssertNotNil(link);
    XCTAssertTrue(foundTaskStatus);

    MarklineRejectingSelectionDelegate *delegate = [[MarklineRejectingSelectionDelegate alloc] init];
    delegate.disposition = MarklineEventDispositionContinue;
    view.delegate = delegate;
    XCTAssertTrue([link accessibilityActivate]);
    XCTAssertEqual(delegate.activateEventCount, static_cast<NSUInteger>(1));
    XCTAssertEqual(delegate.lastActivateOrigin, MarklineEventOriginAccessibility);
}

- (void)testIOSViewRelayoutRebuildsForLatestWidthOffMainThread {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"A long paragraph that must wrap onto more lines after the view becomes narrower. It also contains **bold text** and [a link](https://example.com).";
    param.maxWidth = 320.0;
    param.fontName = @"System";
    param.fontSize = 16.0;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;

    const CGFloat originalHeight = document.height;
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0.0, 0.0, 180.0, originalHeight);
    XCTestExpectation *expectation = [self expectationWithDescription:@"relayout"];
    [view relayoutToWidth:180.0 completion:^(BOOL adopted) {
        XCTAssertTrue(adopted);
        XCTAssertEqualWithAccuracy(view.intrinsicContentSize.width, 180.0, 0.01);
        XCTAssertGreaterThan(view.intrinsicContentSize.height, originalHeight);
        [expectation fulfill];
    }];
    [self waitForExpectations:@[expectation] timeout:5.0];
}

- (void)testIOSViewRelayoutRejectsSupersededCustomResult {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"A long paragraph used to verify that an older asynchronous relayout result cannot replace the newest width.";
    param.maxWidth = 320.0;
    param.fontName = @"System";
    param.fontSize = 16.0;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    __block MarklineParam *firstParam = nil;
    __block MarklineParam *secondParam = nil;
    __block MarklineRelayoutCompletion firstResult = nil;
    __block MarklineRelayoutCompletion secondResult = nil;
    view.relayoutHandler = ^(MarklineParam *request, MarklineRelayoutCompletion completion) {
        if (!firstResult) {
            firstParam = [request copy];
            firstResult = [completion copy];
        } else {
            secondParam = [request copy];
            secondResult = [completion copy];
        }
    };

    XCTestExpectation *firstExpectation = [self expectationWithDescription:@"stale relayout"];
    XCTestExpectation *secondExpectation = [self expectationWithDescription:@"latest relayout"];
    view.frame = CGRectMake(0.0, 0.0, 240.0, document.height);
    [view relayoutToWidth:240.0 completion:^(BOOL adopted) {
        XCTAssertFalse(adopted);
        [firstExpectation fulfill];
    }];
    view.frame = CGRectMake(0.0, 0.0, 180.0, document.height);
    [view relayoutToWidth:180.0 completion:^(BOOL adopted) {
        XCTAssertTrue(adopted);
        [secondExpectation fulfill];
    }];

    XCTAssertNotNil(firstResult);
    XCTAssertNotNil(secondResult);
    secondResult([MarklineEngine buildDocumentWithParam:secondParam]);
    firstResult([MarklineEngine buildDocumentWithParam:firstParam]);
    [self waitForExpectations:@[firstExpectation, secondExpectation] timeout:5.0];
    XCTAssertEqualWithAccuracy(view.intrinsicContentSize.width, 180.0, 0.01);
}

- (void)testInlineHtmlBreakIsAClosedNodeAndPreservesFollowingText {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("before<br>after");
    XCTAssertTrue(document != nullptr);
    if (!document || !document->renderPlan()) return;

    const auto tree = document->getRenderTree();
    const md::FrameRenderCommand* before = textCommandAtSourceOffset(*document->renderPlan(), tree, 0);
    const md::FrameRenderCommand* after = textCommandAtSourceOffset(*document->renderPlan(), tree, 10);
    XCTAssertTrue(before != nullptr);
    XCTAssertTrue(after != nullptr);
    if (!before || !after) return;
    XCTAssertGreaterThan(after->payload.baseline, before->payload.baseline);
}

- (void)testNestedInlineHtmlPreservesCombinedFontStylesThroughLayout {
    MarklineParam *param = [MarklineParam new];
    param.maxWidth = 320;
    param.fontSize = 16;
    param.content = @"<b>123<i>456</i></b>789";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;
    const auto plan = document.document->renderPlan();
    const auto tree = document.document->getRenderTree();
    const auto* bold = textCommandAtSourceOffset(*plan, tree, 3);
    const auto* boldItalic = textCommandAtSourceOffset(*plan, tree, 9);
    const auto* plain = textCommandAtSourceOffset(*plan, tree, 20);
    XCTAssertTrue(bold && boldItalic && plain);
    if (!bold || !boldItalic || !plain) return;
    XCTAssertEqual(bold->payload.textData().fontStyle & (md::Font::BOLD | md::Font::ITALIC), md::Font::BOLD);
    XCTAssertEqual(boldItalic->payload.textData().fontStyle & (md::Font::BOLD | md::Font::ITALIC), md::Font::BOLD | md::Font::ITALIC);
    XCTAssertEqual(plain->payload.textData().fontStyle & (md::Font::BOLD | md::Font::ITALIC), 0);
}

- (void)testMisnestedInlineHtmlRecoversBeforeFollowingText {
    md::MarkdownParser parser;
    parser.parse("before <b><i>nested</b> after</i> tail");
    const std::shared_ptr<md::SyntaxNode> paragraph = firstNodeNamed(parser.rootNode(), "p");
    XCTAssertTrue(paragraph != nullptr);
    if (!paragraph) return;

    const std::vector<md::InlineItem> items = md::buildInlineItems(*paragraph);
    std::string visibleText;
    bool nestedStyled = false;
    bool followingTextUnstyled = false;
    for (const md::InlineItem& item : items) {
        visibleText += item.text;
        if (item.text.find("nested") != std::string::npos) {
            nestedStyled = item.style.bold && item.style.italic;
        }
        if (item.text.find(" after") != std::string::npos) {
            followingTextUnstyled = !item.style.bold && !item.style.italic;
        }
    }
    XCTAssertEqual(visibleText, std::string("before nested after tail"));
    XCTAssertTrue(nestedStyled);
    XCTAssertTrue(followingTextUnstyled);
}

- (void)testBlockViewportClampsAndMapsCoordinates {
    const md::BlockViewport viewport = md::BlockViewport::build(
        1000.0, 400.0, 320.0, 200.0,
        md::BlockOverflowMode::Scroll, md::BlockOverflowMode::Clip,
        900.0, 99.0);

    XCTAssertTrue(viewport.horizontalOverflow);
    XCTAssertTrue(viewport.verticalOverflow);
    XCTAssertTrue(viewport.horizontallyScrollable());
    XCTAssertFalse(viewport.verticallyScrollable());
    XCTAssertEqualWithAccuracy(viewport.maxOffset.x, 680.0, 0.001);
    XCTAssertEqualWithAccuracy(viewport.offset.x, 680.0, 0.001);
    XCTAssertEqualWithAccuracy(viewport.offset.y, 0.0, 0.001);

    const md::BlockViewportOffset contentPoint = viewport.contentOffsetForViewportPoint(10.0, 20.0);
    XCTAssertEqualWithAccuracy(contentPoint.x, 690.0, 0.001);
    XCTAssertEqualWithAccuracy(contentPoint.y, 20.0, 0.001);

    const md::FrameRect visible = viewport.contentRectInViewport({650.0, 10.0, 100.0, 50.0});
    XCTAssertEqualWithAccuracy(visible.x, 0.0, 0.001);
    XCTAssertEqualWithAccuracy(visible.width, 70.0, 0.001);
}

- (void)testFencedCodePreservesSourceLinesThroughRenderObject {
    const std::string source = "```js\nconst a = 1;\nreturn a;\n```\n";
    md::MarkdownParser parser; parser.parse(source);
    const std::shared_ptr<md::SyntaxNode> code = firstNodeNamed(parser.rootNode(), "fence_code");
    XCTAssertTrue(code != nullptr);
    XCTAssertEqual(code->mAttributes["language"], std::string("js"));
    XCTAssertEqual(code->getRawContent(), std::string("const a = 1;\nreturn a;\n"));
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build(source);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    size_t codeTextCommands = 0;
    size_t highlightedRuns = 0;
    bool foundKeyword = false;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawText && md::isCodeSemantic(command.payload.semantic)) {
            ++codeTextCommands;
            highlightedRuns += command.payload.textData().textRuns.size();
            if (command.payload.hasRetainedGlyphPayload() && command.payload.hasForegroundColor) {
                ++highlightedRuns;
                foundKeyword = foundKeyword || command.payload.codeTokenKind == md::CodeTokenKind::Keyword;
            }
            for (const auto& run : command.payload.textData().textRuns) {
                foundKeyword = foundKeyword || run.codeTokenKind == md::CodeTokenKind::Keyword;
                XCTAssertTrue(run.endByte > run.startByte);
                XCTAssertTrue(run.hasForegroundColor);
            }
        }
    }
    XCTAssertGreaterThan(codeTextCommands, static_cast<size_t>(0));
    XCTAssertGreaterThan(highlightedRuns, static_cast<size_t>(0));
    XCTAssertTrue(foundKeyword);
}

- (void)testExtendedCodeLanguagesPublishSyntaxSpans {
    const std::vector<std::pair<std::string, std::string>> fixtures = {{"js", "const value = call(42);"},
        {"typescript", "type User = { score: number };"},
        {"python", "def greet(name):\n    return name"},
        {"json", "{\"enabled\": true, \"count\": 2}"},
        {"c", "static int add(int a, int b) { return a + b; }"},
        {"cpp", "const std::string value = \"Markline\";"}};
    for (const auto& fixture : fixtures) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 320.0;
        param->fontSize = 14.0;
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        const std::string source = "```" + fixture.first + "\n" + fixture.second + "\n```\n";
        const auto document = builder.build(source);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;
        size_t spanCount = 0;
        for (const auto& command : document->renderPlan()->commands) {
            if (command.type != md::FrameRenderCommandType::DrawText || !md::isCodeSemantic(command.payload.semantic)) continue;
            spanCount += command.payload.textData().textRuns.size();
            if (command.payload.hasRetainedGlyphPayload() && command.payload.hasForegroundColor) ++spanCount;
        }
        XCTAssertGreaterThan(spanCount, static_cast<size_t>(0), @"language %s produced no syntax spans", fixture.first.c_str());
    }
}

- (void)testParsedNodesOwnStableIdentityAndInlineData {
    md::MarkdownParser parser;
    parser.parse("| Name | Details |\n| --- | --- |\n| Markline | **RenderObject** |\n");
    std::vector<std::shared_ptr<md::SyntaxNode>> cells = nodesNamed(parser.rootNode(), "th");
    const std::vector<std::shared_ptr<md::SyntaxNode>> bodyCells = nodesNamed(parser.rootNode(), "td");
    cells.insert(cells.end(), bodyCells.begin(), bodyCells.end());
    XCTAssertEqual(cells.size(), static_cast<size_t>(4));
    for (const auto& cell : cells) {
        XCTAssertFalse(cell->stableNodeId().empty());
        XCTAssertFalse(md::buildInlineItems(*cell).empty());
    }
}

- (void)testMarkdownTablePublishesCellLevelDirectCommands {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("| Name | Platform | Description |\n| --- | --- | --- |\n"
        "| Markline | iOS | real table cell |\n| Markline | Android | wide table |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    size_t textCount = 0, cellCount = 0;
    for (const auto& command : document->renderPlan()->commands) {
        if (command.type == md::FrameRenderCommandType::DrawText) ++textCount;
        if (command.type == md::FrameRenderCommandType::DrawTableCell) ++cellCount;
    }
    XCTAssertGreaterThan(textCount, static_cast<size_t>(0));
    XCTAssertGreaterThan(cellCount, static_cast<size_t>(0));
}

- (void)testMarkdownTableParserFixturePreservesSixColumnsAndInlineCellBoundary {
    md::MarkdownParser parser;
    parser.parse("| Name | Platform | Parser | Layout | Event handling | Long description |\n"
                 "| --- | --- | --- | --- | --- | --- |\n"
                 "| Markline | iOS | md4c | RenderTree | click | A long cell |\n");
    const std::vector<std::shared_ptr<md::SyntaxNode>> rows = nodesNamed(parser.rootNode(), "tr");
    XCTAssertEqual(rows.size(), static_cast<size_t>(2));
    for (const auto& row : rows) {
        XCTAssertEqual(row->mChildren.size(), static_cast<size_t>(6));
        for (const auto& cell : row->mChildren) XCTAssertFalse(md::buildInlineItems(*cell).empty());
    }
}

- (void)testMarkdownTablePreservesNestedInlineCellSemantics {
    const std::string source =
        "| **bold** | [link](https://example.com) |\n| --- | --- |\n| value | target |\n";
    md::MarkdownParser parser; parser.parse(source);
    const std::vector<std::shared_ptr<md::SyntaxNode>> header = nodesNamed(parser.rootNode(), "th");
    XCTAssertEqual(header.size(), static_cast<size_t>(2));
    XCTAssertTrue(md::buildInlineItems(*header[0]).front().style.bold);
    XCTAssertEqual(md::buildInlineItems(*header[1]).front().role, md::HitRegionRoleLink);
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build(source);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    bool foundLink = false;
    for (const auto& item : document->getRenderTree()->queryIndex()) {
        if (item.role == md::HitRegionRoleLink && item.url == "https://example.com") foundLink = true;
    }
    XCTAssertTrue(foundLink);
}

- (void)testMainlineTableKeepsBlockContainerContract {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("| Name | Platform | Parser | Layout | Events | Description |\n"
        "| --- | --- | --- | --- | --- | --- |\n"
        "| Markline | iOS | md4c | RenderObject | click | wide content |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto& placements = document->renderPlan()->blockContainerPlacements;
    const auto table = std::find_if(placements.begin(), placements.end(),
        [](const md::BlockContainerPlacement& value) { return value.kind == md::BlockContainerKind::Table; });
    XCTAssertTrue(table != placements.end());
    if (table != placements.end()) XCTAssertGreaterThanOrEqual(table->content.width, table->viewport.width);
}

- (void)testMarkdownTableSplitsMultipleInteractiveInlineFrames {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 360.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build(
        "| [one](https://one.example) and [two](https://two.example) | plain |\n"
        "| --- | --- |\n| value | other |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    std::vector<std::string> urls;
    for (const auto& item : document->getRenderTree()->queryIndex()) {
        if (item.role == md::HitRegionRoleLink) urls.push_back(item.url);
    }
    std::sort(urls.begin(), urls.end());
    urls.erase(std::unique(urls.begin(), urls.end()), urls.end());
    XCTAssertEqual(urls.size(), static_cast<size_t>(2));
}

- (void)testNestedTableContentKeepsRenderObjectGeometryAndRenderTree {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("| Content |\n| --- |\n| nested text |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto tree = document->getRenderTree();
    XCTAssertEqual(tree->layoutRoot()->kind(), md::RenderNodeKind::Document);
    bool foundTable = false, foundCell = false;
    for (const auto& item : tree->queryIndex()) {
        foundTable = foundTable || item.type == md::FrameTypeTable;
        foundCell = foundCell || item.type == md::FrameTypeTableCell;
    }
    std::string renderedText;
    for (const auto& command : document->renderPlan()->commands) if (command.type == md::FrameRenderCommandType::DrawText) renderedText += command.payload.textData().text;
    const bool foundText = renderedText.find("nested text") != std::string::npos;
    XCTAssertTrue(foundTable); XCTAssertTrue(foundCell); XCTAssertTrue(foundText);
}

- (void)testMainlinePreservesRenderPlansAndSourceRanges {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build(
        "A [link](https://example.com) paragraph.\n\n"
        "```js\nconst answer = 42;\nreturn answer;\n```\n\n"
        "| A | B | C | D | E | F |\n| --- | --- | --- | --- | --- | --- |\n"
        "| 1 | 2 | 3 | 4 | 5 | 6 |\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto plan = document->renderPlan();
    const auto tree = document->getRenderTree();
    XCTAssertTrue(plan->usesRenderTree); XCTAssertFalse(plan->requiresFallback);
    bool link = false, code = false, cell = false;
    for (const auto& command : plan->commands) {
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        link = link || (fragment && fragment->role == md::HitRegionRoleLink && fragment->sourceRange.isValid());
        code = code || (fragment && md::isCodeSemantic(command.payload.semantic) && fragment->sourceRange.isValid());
        cell = cell || (fragment && command.type == md::FrameRenderCommandType::DrawTableCell && fragment->sourceRange.isValid());
    }
    XCTAssertTrue(link); XCTAssertTrue(code); XCTAssertTrue(cell);
}

- (void)testParsedHardBreakPublishesThroughParagraphTransaction {
    md::MarkdownParser parser;
    parser.parse("before  \nafter\n");
    const std::shared_ptr<md::SyntaxNode> paragraph = firstNodeNamed(parser.rootNode(), "p");
    XCTAssertTrue(paragraph != nullptr);
    const std::vector<md::InlineItem> inlineItems = md::buildInlineItems(*paragraph);

    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "parsed-hard-break-transaction";
    request.items = inlineItems;
    request.maxWidth = 240.0;
    request.lineHeight = 20.0;
    request.generation = 31;

    md::PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    const std::shared_ptr<md::ParagraphLayoutRuntime> runtime = createIOSParagraphRuntime("PingFangSC", 14);
    const std::shared_ptr<const md::ParagraphLayoutTransactionResult> result = runtime->execute(request);
    XCTAssertTrue(result != nullptr);
    if (!result) return;
    XCTAssertTrue(result->ready());
    XCTAssertTrue(result->published);
    XCTAssertGreaterThanOrEqual(result->paragraphFrame.lines.size(), static_cast<size_t>(2));

    bool retainedHardBreak = false;
    for (const auto& line : result->paragraphFrame.lines) {
        for (const auto& frame : line.children) {
            retainedHardBreak = retainedHardBreak || frame.item.type == md::InlineItemType::HardBreak;
        }
    }
    XCTAssertTrue(retainedHardBreak);

}

- (void)testPublishedParagraphProjectsSourceMapAndPaintOrderIntoRenderTree {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0; param->fontSize = 14.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const auto document = builder.build("before  \nafter\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto tree = document->getRenderTree();
    XCTAssertTrue(tree->layoutRoot() != nullptr);
    int lastPaintOrder = -1;
    bool foundRange = false;
    for (const auto& item : tree->queryIndex()) {
        XCTAssertGreaterThanOrEqual(item.paintOrder, lastPaintOrder);
        lastPaintOrder = item.paintOrder;
        if (!item.sourceRange.isValid()) continue;
        foundRange = true;
        XCTAssertFalse(tree->collectRenderItemsInSourceRange(item.sourceRange).empty());
    }
    XCTAssertTrue(foundRange);
}

- (void)testNativeBlockContainerPreservesHorizontalOffsetAcrossRedraw {
    BlockContainerView *host = [[BlockContainerView alloc] initWithFrame:CGRectMake(0, 0, 320, 40)];
    [host configureWithContentSize:CGSizeMake(960, 40)
                       viewportSize:CGSizeMake(320, 40)
         allowsHorizontalScrolling:YES
           allowsVerticalScrolling:NO
                       contentOffset:CGPointZero];
    host.scrollView.contentOffset = CGPointMake(180, 0);

    // drawRect reuses the same host for an unchanged publication. A
    // reconfiguration must not snap the native viewport back to zero.
    [host configureWithContentSize:CGSizeMake(960, 40)
                       viewportSize:CGSizeMake(320, 40)
         allowsHorizontalScrolling:YES
           allowsVerticalScrolling:NO
                       contentOffset:CGPointZero];
    XCTAssertEqualWithAccuracy(host.scrollView.contentOffset.x, 180.0, 0.01);
    XCTAssertEqualWithAccuracy(host.scrollView.contentOffset.y, 0.0, 0.01);
    XCTAssertTrue(host.scrollView.scrollEnabled);
    XCTAssertEqualWithAccuracy(host.scrollView.contentSize.width, 960.0, 0.01);
}

- (void)testNativeBlockContainerMapsContentPointsIntoDocumentCoordinates {
    UIView *documentView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 400, 200)];
    BlockContainerView *host = [[BlockContainerView alloc] initWithFrame:CGRectMake(24, 36, 320, 40)];
    [documentView addSubview:host];
    [host configureWithContentSize:CGSizeMake(960, 40) viewportSize:CGSizeMake(320, 40) allowsHorizontalScrolling:YES allowsVerticalScrolling:NO contentOffset:CGPointZero];
    host.scrollView.contentOffset = CGPointMake(180, 0);
    const CGPoint documentPoint = [host documentPointForContentPoint:CGPointMake(210, 12) inView:documentView];
    XCTAssertEqualWithAccuracy(documentPoint.x, 234.0, 0.01);
    XCTAssertEqualWithAccuracy(documentPoint.y, 48.0, 0.01);
}

- (void)testNativeBlockContainerPinsSelectionProjectionToVisibleEdges {
    UIView *documentView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 400, 200)];
    BlockContainerView *host = [[BlockContainerView alloc] initWithFrame:CGRectMake(24, 36, 320, 40)];
    [documentView addSubview:host];
    [host configureWithContentSize:CGSizeMake(960, 40) viewportSize:CGSizeMake(320, 40) allowsHorizontalScrolling:YES allowsVerticalScrolling:NO contentOffset:CGPointZero];
    host.scrollView.contentOffset = CGPointMake(180, 0);

    const CGPoint before = [host documentPointForVisiblePoint:CGPointMake(-80, 48) inView:documentView];
    const CGPoint after = [host documentPointForVisiblePoint:CGPointMake(500, 48) inView:documentView];
    XCTAssertEqualWithAccuracy(before.x, 204.0, 0.01);
    XCTAssertEqualWithAccuracy(after.x, 524.0, 0.01);
    XCTAssertEqualWithAccuracy(before.y, 48.0, 0.01);
    XCTAssertEqualWithAccuracy(after.y, 48.0, 0.01);
}

- (void)testSelectionGestureKeepsUsingLockedBlockContainerOutsideViewport {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"```text\nA very long code line that is intentionally wider than the native viewport and remains selectable while scrolling.\n```";
    param.maxWidth = 180.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    MarklineDocument *platformDocument = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(platformDocument);
    if (!platformDocument) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:platformDocument];
    view.frame = CGRectMake(0.0, 0.0, param.maxWidth, platformDocument.height);
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    XCTAssertNotNil(host);
    if (!host) return;
    host.scrollView.contentOffset = CGPointMake(40.0, 0.0);

    const CGPoint inside = CGPointMake(CGRectGetMidX(host.frame), CGRectGetMidY(host.frame));
    [view beginSelectionGestureAtViewPoint:inside preferCurrentSelectionHost:NO];
    XCTAssertEqual(view.selectionBlockContainer, host);
    XCTAssertFalse(host.scrollView.scrollEnabled);

    const CGPoint outside = CGPointMake(CGRectGetMaxX(host.frame) + 80.0, CGRectGetMidY(host.frame));
    const CGPoint projected = [view selectionDocumentPointForViewPoint:outside];
    XCTAssertEqualWithAccuracy(projected.x, CGRectGetMaxX(host.frame) + 40.0, 0.01);
    XCTAssertEqualWithAccuracy(projected.y, outside.y, 0.01);

    [view endSelectionGesture];
    XCTAssertNil(view.selectionBlockContainer);
    XCTAssertTrue(host.scrollView.scrollEnabled);
}

- (void)testSelectionGestureLocksHostFromCoreSnapshotWhenDraggingHandle {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"```text\nA very long code line that is intentionally wider than the native viewport and keeps its selection host.\n```";
    param.maxWidth = 180.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    MarklineDocument *platformDocument = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(platformDocument);
    if (!platformDocument) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:platformDocument];
    view.frame = CGRectMake(0.0, 0.0, param.maxWidth, platformDocument.height);
    const auto command = std::find_if(platformDocument.document->renderPlan()->commands.begin(), platformDocument.document->renderPlan()->commands.end(), [](const md::FrameRenderCommand& candidate) {
        return candidate.type == md::FrameRenderCommandType::DrawText && !candidate.blockContainerId.empty() && candidate.payload.visibleRect.width > 0.0;
    });
    XCTAssertTrue(command != platformDocument.document->renderPlan()->commands.end());
    if (command == platformDocument.document->renderPlan()->commands.end()) return;

    const md::FrameRect rect = command->payload.visibleRect;
    const CGPoint documentPoint = CGPointMake(rect.x + 4.0, rect.y + rect.height * 0.5);
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point" : @(documentPoint), @"viewPoint" : @(documentPoint)}];
    XCTAssertTrue(platformDocument.document->selectionUpdate().active());

    NSString *identifier = [NSString stringWithUTF8String:command->blockContainerId.c_str()];
    BlockContainerView *expectedHost = view.blockContainers[identifier];
    XCTAssertNotNil(expectedHost);
    [view beginSelectionGestureAtViewPoint:CGPointMake(-100.0, -100.0) preferCurrentSelectionHost:YES];
    XCTAssertEqual(view.selectionBlockContainer, expectedHost);
    [view endSelectionGesture];
}

- (void)testSelectionAutoScrollUsesPhysicalViewportEdges {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"```text\nA very long code line that is intentionally wider than the native viewport and can auto scroll in both directions.\n```";
    param.maxWidth = 180.0;
    param.fontSize = 14.0;
    param.fontName = @"PingFangSC";
    MarklineDocument *platformDocument = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(platformDocument);
    if (!platformDocument) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:platformDocument];
    view.frame = CGRectMake(0.0, 0.0, param.maxWidth, platformDocument.height);
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    XCTAssertNotNil(host);
    if (!host) return;
    host.scrollView.contentOffset = CGPointMake(60.0, 0.0);
    [view beginSelectionGestureAtViewPoint:CGPointMake(CGRectGetMidX(host.frame), CGRectGetMidY(host.frame)) preferCurrentSelectionHost:NO];

    [view updateSelectionAutoScrollAtViewPoint:CGPointMake(CGRectGetMinX(host.frame), CGRectGetMidY(host.frame)) event:MarklineSelectEventChangeSelection];
    XCTAssertLessThan(view.selectionAutoScrollVelocityX, 0.0);
    [view updateSelectionAutoScrollAtViewPoint:CGPointMake(CGRectGetMaxX(host.frame), CGRectGetMidY(host.frame)) event:MarklineSelectEventChangeSelection];
    XCTAssertGreaterThan(view.selectionAutoScrollVelocityX, 0.0);
    [view endSelectionGesture];
    XCTAssertEqualWithAccuracy(view.selectionAutoScrollVelocityX, 0.0, 0.01);
}

- (void)testRightToLeftBlockContainersPublishLogicalLeadingOffset {
    const std::vector<std::string> fixtures = {u8"```text\nهذه جملة عربية طويلة جدا لاختبار بداية التمرير من الحافة المنطقية الصحيحة داخل كتلة الشفرة\n```",
        u8"| العنوان الطويل جدا | الوصف العربي الطويل جدا الذي يحتاج إلى تمرير أفقي |\n| --- | --- |\n| قيمة عربية طويلة | تفاصيل عربية طويلة جدا لاختبار اتجاه الجدول |"
    };
    for (const std::string& fixture : fixtures) {
        const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(fixture, 180.0, 14.0, MarklineAlignNatural);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;
        CapturingBlockContainerTarget target;
        document->mountBlockContainers(target);
        XCTAssertFalse(target.containers.empty());
        if (target.containers.empty()) continue;
        const md::BlockViewport& viewport = target.containers.front().spec.viewport;
        XCTAssertTrue(viewport.horizontallyScrollable());
        XCTAssertGreaterThan(viewport.maxOffset.x, 0.0);
        XCTAssertEqualWithAccuracy(viewport.offset.x, viewport.maxOffset.x, 0.01);
    }
}

- (void)testRightToLeftTablePlacesFirstSourceColumnOnRight {
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(u8"| العمود الأول الطويل | العمود الثاني الطويل |\n| --- | --- |\n| قيمة أولى طويلة | قيمة ثانية طويلة |", 180.0, 14.0, MarklineAlignNatural);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    std::vector<const md::FrameRenderItem*> cells;
    for (const md::FrameRenderItem& item : document->getRenderTree()->queryIndex()) {
        if (item.type == md::FrameTypeTableCell && item.sourceRange.isValid()) cells.push_back(&item);
    }
    std::sort(cells.begin(), cells.end(), [](const md::FrameRenderItem *left, const md::FrameRenderItem *right) {
        return left->sourceRange.start < right->sourceRange.start;
    });
    XCTAssertGreaterThanOrEqual(cells.size(), static_cast<size_t>(2));
    if (cells.size() < 2) return;
    XCTAssertGreaterThan(cells[0]->rect.x, cells[1]->rect.x);
}

- (void)testRenderPlanOwnsViewportCompatibilityPolicy {
    md::RenderPlan plan;
    plan.layoutWidth = 320.0;

    const md::RenderPlanViewportResult current = plan.viewportResult(320.4);
    XCTAssertTrue(current.ready());
    XCTAssertEqual(current.decision, md::RenderPlanViewportDecision::Ready);

    const md::RenderPlanViewportResult stale = plan.viewportResult(321.0);
    XCTAssertFalse(stale.ready());
    XCTAssertEqual(stale.decision, md::RenderPlanViewportDecision::RelayoutRequired);
    XCTAssertEqual(stale.machineReason, std::string("layout-width-superseded"));

    const md::RenderPlanViewportResult invalid = plan.viewportResult(0.0);
    XCTAssertEqual(invalid.decision, md::RenderPlanViewportDecision::InvalidConstraint);
    XCTAssertEqual(invalid.machineReason, std::string("layout-width-invalid"));
}

- (void)testGlobalLayoutConfigurationAppliesAfterEngineStart {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"engine started";
    param.maxWidth = 240.0;
    param.fontSize = 14.0;
    XCTAssertTrue([MarklineEngine buildDocumentWithParam:param] != nil);

    md::MLLayoutConfig& config = md::MLLayoutConfig::Instance();
    const double previousPadding = config.getListLeftPadding();
    __block BOOL applied = NO;
    [MarklineEngine setupGlobalLayoutConfig:^{
        applied = YES;
        md::MLLayoutConfig::Instance().setListLeftPadding(17.0);
    }];
    XCTAssertTrue(applied);
    XCTAssertEqualWithAccuracy(config.getListLeftPadding(), 17.0, 0.001);
    config.setListLeftPadding(previousPadding);
}

- (void)testHeadingSpacingSeparatesSectionsWithoutOpeningADocumentGap {
    const std::vector<std::string> precedingBlocks = {"Previous paragraph.", "- First\n- Second", "```\ncode\n```", "| A |\n| --- |\n| B |", "## Previous heading"};
    for (const auto& prefix : precedingBlocks) {
        for (int level = 1; level <= 6; ++level) {
            const auto document = buildIOSSelectionDocument(prefix + "\n\n" + std::string(level, '#') + " Heading\n\nFollowing paragraph.", 320.0, 14.0, MarklineAlignNatural);
            XCTAssertTrue(document != nullptr);
            if (!document) continue;
            const auto& root = document->getRenderTree()->layoutRoot();
            const auto& children = root->children();
            XCTAssertEqual(children.size(), static_cast<size_t>(3));
            if (children.size() != 3) continue;
            const auto& previous = *children[0];
            const auto& heading = static_cast<const md::ParagraphRenderNode&>(*children[1]);
            const auto& environment = root->resolvedEnvironment();
            double previousSpacing = 0.0;
            if (previous.kind() == md::RenderNodeKind::Paragraph) {
                previousSpacing = static_cast<const md::ParagraphRenderNode&>(previous).trailingSpacing(previous.resolvedEnvironment());
            }
            const double before = heading.rect().y - (previous.rect().y + previous.rect().height - previousSpacing);
            XCTAssertEqualWithAccuracy(before, std::max(previousSpacing, environment.lineHeight), 0.001);
            const auto& transaction = heading.transactionResult();
            XCTAssertTrue(transaction != nullptr);
            if (!transaction) continue;
            const double after = children[2]->rect().y - heading.rect().y - transaction->paragraphFrame.height;
            XCTAssertEqualWithAccuracy(after, heading.resolvedEnvironment().lineHeight * 0.3, 0.001);
            XCTAssertGreaterThan(before, after);
        }
    }
    const auto document = buildIOSSelectionDocument("## First heading\n\nBody", 320.0, 14.0, MarklineAlignNatural);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto& root = document->getRenderTree()->layoutRoot();
    XCTAssertEqualWithAccuracy(root->children().front()->rect().y, 0.0, 0.001);
    XCTAssertEqualWithAccuracy(root->intrinsicSize().height, root->rect().height, 0.001);
}

- (void)testHeadingsInsideQuotesAndListItemsUseTheSameSpacing {
    const std::vector<std::string> fixtures = {"> Previous.\n>\n> ## Heading\n>\n> Next.", "- Previous.\n\n  ## Heading\n\n  Next."};
    for (const auto& source : fixtures) {
        const auto document = buildIOSSelectionDocument(source, 320.0, 14.0, MarklineAlignNatural);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;
        bool found = false;
        std::function<void(const md::RenderNode&)> inspect = [&](const md::RenderNode& parent) {
            const auto& children = parent.children();
            for (size_t index = 1; index < children.size(); ++index) {
                if (children[index]->headingLevel() == 0) continue;
                found = true;
                const auto& previous = *children[index - 1];
                const double previousSpacing = previous.kind() == md::RenderNodeKind::Paragraph
                    ? static_cast<const md::ParagraphRenderNode&>(previous).trailingSpacing(previous.resolvedEnvironment()) : 0.0;
                const double before = children[index]->rect().y - previous.rect().y - previous.rect().height + previousSpacing;
                XCTAssertEqualWithAccuracy(before, std::max(previousSpacing, parent.resolvedEnvironment().lineHeight), 0.001);
            }
            for (const auto& child : children) inspect(*child);
        };
        inspect(*document->getRenderTree()->layoutRoot());
        XCTAssertTrue(found);
    }
}

- (void)testDefaultTypographyScalesAreResolvedByRenderObjects {
    auto makeBuilder = []() {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 320.0;
        param->fontSize = 14.0;
        param->fontName = "PingFangSC";
        auto builder = std::make_unique<md::RenderDocumentBuilder>(param);
        builder->setParagraphLayoutRuntime(createIOSParagraphRuntime("PingFangSC", 14));
        return builder;
    };

    auto headingBuilder = makeBuilder();
    const auto headingDocument = headingBuilder->build("# H1\n## H2\n### H3\n#### H4\n##### H5\n###### H6\n");
    XCTAssertTrue(headingDocument != nullptr);
    if (!headingDocument) return;

    const std::vector<double> expectedHeadingSizes = {21.0, 19.0, 18.0, 16.0, 14.0, 14.0};
    std::vector<double> actualHeadingSizes(6, 0.0);
    std::vector<int> actualHeadingStyles(6, 0);
    for (const auto& command : headingDocument->renderPlan()->commands) {
        for (size_t level = 0; level < actualHeadingSizes.size(); ++level) {
            if (headingLevelForCommand(headingDocument->getRenderTree().get(), command) == static_cast<int>(level + 1) && !command.payload.textData().text.empty()) {
                actualHeadingSizes[level] = command.payload.textData().fontSize;
                actualHeadingStyles[level] = command.payload.textData().fontStyle;
            }
        }
    }
    for (size_t level = 0; level < expectedHeadingSizes.size(); ++level) {
        XCTAssertEqualWithAccuracy(actualHeadingSizes[level], expectedHeadingSizes[level], 0.001);
        XCTAssertTrue((actualHeadingStyles[level] & md::Font::BOLD) != 0);
    }

    auto codeBuilder = makeBuilder();
    const auto codeDocument = codeBuilder->build("```\ncode\n```\n");
    XCTAssertTrue(codeDocument != nullptr);
    if (!codeDocument) return;
    double codeFontSize = 0.0;
    double gutterFontSize = 0.0;
    for (const auto& command : codeDocument->renderPlan()->commands) {
        if (command.payload.textData().text.empty()) continue;
        if (command.payload.semantic == md::RenderSemantic::CodeBlock) codeFontSize = command.payload.textData().fontSize;
        if (command.payload.semantic == md::RenderSemantic::CodeLineNumber) gutterFontSize = command.payload.textData().fontSize;
    }
    // Body shaping rounds the scaled size to the integer paragraph request;
    // line numbers retain the scaled layout environment's fractional size.
    XCTAssertEqualWithAccuracy(codeFontSize, 13.0, 0.001);
    XCTAssertEqualWithAccuracy(gutterFontSize, 12.6, 0.001);

    auto oneParagraphBuilder = makeBuilder();
    const auto oneParagraph = oneParagraphBuilder->build("one\n");
    auto twoParagraphBuilder = makeBuilder();
    const auto twoParagraph = twoParagraphBuilder->build("one\n\ntwo\n");
    XCTAssertTrue(oneParagraph != nullptr);
    XCTAssertTrue(twoParagraph != nullptr);
    if (!oneParagraph || !twoParagraph) return;
    const double paragraphGap = twoParagraph->getRenderTree()->layoutRoot()->rect().height - oneParagraph->getRenderTree()->layoutRoot()->rect().height * 2.0;
    XCTAssertEqualWithAccuracy(paragraphGap, 18.0 * 0.65, 0.001);
}

- (void)testArabicMixedDirectionParagraphUsesConcreteFontsAndWrapsInsideViewport {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];

    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"مرحبا بالعالم، هذا اختبار لاتجاه النص. الإصدار 2.0 يعمل مع English بشكل صحيح؟";
    param.maxWidth = 180.0;
    param.fontSize = 14.0;
    param.lineSpace = 0.2;
    param.fontName = @"PingFangSC";
    param.align = MarklineAlignNatural;

    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    XCTAssertTrue(document.document != nullptr);
    if (!document || !document.document) return;

    const std::shared_ptr<const md::RenderPlan> plan = document.document->renderPlan();
    XCTAssertTrue(plan != nullptr);
    XCTAssertFalse(plan->requiresFallback);
    if (!plan) return;

    std::set<int> lines;
    bool hasRtlRun = false;
    bool hasLtrRun = false;
    bool hasConcreteArabicFont = false;
    const auto tree = document.document->getRenderTree();
    for (const auto& command : plan->commands) {
        if (command.type != md::FrameRenderCommandType::DrawText || command.payload.textData().text.empty()) {
            continue;
        }
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (fragment) lines.insert(fragment->lineIndex);
        XCTAssertGreaterThanOrEqual(command.payload.rect.x, -0.5);
        XCTAssertLessThanOrEqual(command.payload.rect.x + command.payload.rect.width, param.maxWidth + 0.5);
        XCTAssertTrue(command.payload.retainedGlyphRun != nullptr);
        XCTAssertFalse(command.payload.textData().stableFontId.empty());
        if (!command.payload.retainedGlyphRun) continue;

        hasRtlRun = hasRtlRun || command.payload.retainedGlyphRun->direction == md::TextDirection::RightToLeft;
        hasLtrRun = hasLtrRun || command.payload.retainedGlyphRun->direction == md::TextDirection::LeftToRight;
        if (command.payload.retainedGlyphRun->direction == md::TextDirection::RightToLeft && command.payload.textData().fontName != "PingFangSC" &&
            command.payload.textData().fontName != "PingFangSC-Regular" && command.payload.textData().fontName != "SystemFallback") {
            hasConcreteArabicFont = true;
        }
        for (const auto& glyph : command.payload.retainedGlyphRun->glyphs) {
            XCTAssertNotEqual(glyph.glyphId, static_cast<uint32_t>(0));
        }
    }

    XCTAssertGreaterThan(lines.size(), static_cast<size_t>(1));
    XCTAssertTrue(hasRtlRun);
    XCTAssertTrue(hasLtrRun);
    XCTAssertTrue(hasConcreteArabicFont);
}

- (void)testQuotedRTLParagraphUsesMeasuredLineCapacity {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    const std::shared_ptr<md::ParagraphLayoutRuntime> runtime = createIOSParagraphRuntime("PingFangSC", 14);

    const std::string text = u8"\"كيف يمكنني الحفاظ على علاقة صحية\" is the Arabic translation for \"how can I keep a healthy relationship\". I hope this helps! Let me know if you have any other questions.\"";
    md::InlineItem item = md::InlineItem::textRun(text, {0, static_cast<int>(text.size())});
    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "rtl-quoted-reference";
    request.items = {item};
    request.maxWidth = 370.0;
    request.lineHeight = 18.9;
    request.align = md::Align::Natural;

    const auto result = runtime->execute(std::move(request));
    XCTAssertTrue(result && result->ready());
    if (!result || !result->ready()) return;
    XCTAssertEqual(result->paragraphFrame.bidiParagraph.baseDirection, md::TextDirection::RightToLeft);

    std::vector<std::string> logicalLines;
    for (const md::LineFrame& line : result->paragraphFrame.lines) {
        XCTAssertLessThanOrEqual(line.width, 370.5);
        int start = std::numeric_limits<int>::max();
        int end = 0;
        for (const md::InlineFrame& child : line.children) {
            start = std::min(start, child.item.sourceRange.start);
            end = std::max(end, child.item.sourceRange.end);
        }
        XCTAssertLessThan(start, end);
        if (start < end) {
            logicalLines.push_back(text.substr(static_cast<size_t>(start), static_cast<size_t>(end - start)));
        }
    }

    XCTAssertFalse(logicalLines.empty());

    md::MarkdownParser parser;
    parser.parse(text);
    const std::shared_ptr<md::SyntaxNode> paragraph = firstNodeNamed(parser.rootNode(), "p");
    XCTAssertTrue(paragraph != nullptr);
    if (!paragraph) return;
    XCTAssertEqual(md::buildInlineItems(*paragraph).size(), static_cast<size_t>(1));

    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = [NSString stringWithUTF8String:text.c_str()];
    param.maxWidth = 370.0;
    param.fontSize = 14.0;
    param.lineSpace = 0.35;
    param.fontName = @"PingFangSC";
    param.align = MarklineAlignNatural;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    XCTAssertTrue(document.document != nullptr);
    if (!document || !document.document) return;

    const std::shared_ptr<const md::RenderPlan> plan = document.document->renderPlan();
    XCTAssertTrue(plan != nullptr);
    if (!plan) return;
    std::set<int> renderLines;
    const auto tree = document.document->getRenderTree();
    for (const md::FrameRenderCommand& command : plan->commands) {
        if (command.type != md::FrameRenderCommandType::DrawText || command.payload.textData().text.empty()) {
            continue;
        }
        const md::FrameRenderItem* fragment = tree ? tree->fragment(command.fragmentId) : nullptr;
        if (fragment) renderLines.insert(fragment->lineIndex);
        XCTAssertEqualWithAccuracy(command.payload.textData().fontSize, 14.0, 0.001);
        XCTAssertLessThanOrEqual(command.payload.rect.x + command.payload.rect.width, 370.5);
    }
    XCTAssertEqual(renderLines.size(), logicalLines.size());
}

- (void)testRTLParagraphKeepsBidiContextAcrossStyledSpansAndReordersEachLine {
    const std::shared_ptr<md::ParagraphLayoutRuntime> runtime = createIOSParagraphRuntime("PingFangSC", 14);

    const std::string leading = u8"مرحبا بالعالم ";
    const std::string latin = "English text";
    const std::string trailing = u8" داخل فقرة عربية طويلة للاختبار";
    const std::string text = leading + latin + trailing;
    std::vector<md::InlineItem> items = {md::InlineItem::textRun(leading, {0, static_cast<int>(leading.size())}),
        md::InlineItem::textRun(latin, {static_cast<int>(leading.size()), static_cast<int>(leading.size() + latin.size())}),
        md::InlineItem::textRun(trailing, {static_cast<int>(leading.size() + latin.size()), static_cast<int>(text.size())})};
    items[1].style.bold = true;

    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "rtl-styled-spans";
    request.items = items;
    request.maxWidth = 120.0;
    request.lineHeight = 18.0;
    request.align = md::Align::Natural;
    const auto result = runtime->execute(std::move(request));

    XCTAssertTrue(result && result->ready());
    if (!result || !result->ready()) return;
    XCTAssertEqual(result->paragraphFrame.bidiParagraph.baseDirection, md::TextDirection::RightToLeft);
    XCTAssertGreaterThan(result->paragraphFrame.lines.size(), static_cast<size_t>(1));
    XCTAssertEqual(result->textRuntimes().size(), static_cast<size_t>(3));

    bool retainedNestedLevel = false;
    for (const auto& span : result->textRuntimes()) {
        XCTAssertEqual(span.bidiParagraph.baseDirection, md::TextDirection::RightToLeft);
        for (const auto& run : span.runs) {
            retainedNestedLevel = retainedNestedLevel || run.embeddingLevel >= 2;
        }
    }
    XCTAssertTrue(retainedNestedLevel);

    md::FriBidiResolver bidi;
    for (const md::LineFrame& line : result->paragraphFrame.lines) {
        XCTAssertFalse(line.children.empty());
        if (line.children.empty()) continue;
        const double right = line.children.back().x + line.children.back().width;
        XCTAssertEqualWithAccuracy(right, 120.0, 0.5);

        int logicalStart = std::numeric_limits<int>::max();
        int logicalEnd = 0;
        for (const md::InlineFrame& child : line.children) {
            logicalStart = std::min(logicalStart, child.item.sourceRange.start);
            logicalEnd = std::max(logicalEnd, child.item.sourceRange.end);
        }
        std::vector<size_t> expectedOffsets;
        XCTAssertTrue(bidi.reorderLine(text, static_cast<size_t>(logicalStart), static_cast<size_t>(logicalEnd), expectedOffsets));
        size_t previousRank = 0;
        bool first = true;
        for (const md::InlineFrame& child : line.children) {
            size_t rank = expectedOffsets.size();
            for (size_t index = 0; index < expectedOffsets.size(); ++index) {
                if (expectedOffsets[index] >= static_cast<size_t>(child.item.sourceRange.start) &&
                    expectedOffsets[index] < static_cast<size_t>(child.item.sourceRange.end)) {
                    rank = std::min(rank, index);
                }
            }
            XCTAssertLessThan(rank, expectedOffsets.size());
            if (!first) XCTAssertGreaterThanOrEqual(rank, previousRank);
            previousRank = rank;
            first = false;
        }
    }
}

- (void)testBidirectionalParagraphMatrixPreservesDirectionOrderAndNaturalAlignment {
    struct StyledSpan {
        std::string text;
        bool bold = false;
        bool italic = false;
    };
    struct BidiCase {
        std::string name;
        std::vector<StyledSpan> spans;
        md::TextDirection expectedBaseDirection = md::TextDirection::LeftToRight;
        double width = 150.0;
        bool expectsMixedDirections = false;
        bool expectsNestedLevel = false;
    };

    const std::vector<BidiCase> cases = {
        {"pure-arabic", {{u8"مرحبا بكم في مكتبة ماركلاين، هذا سطر عربي طويل لاختبار الالتفاف."}}, md::TextDirection::RightToLeft, 135.0, false, false},
        {"rtl-leading-neutrals-digits", {{u8"(2026) مرحبا بالعالم، الإصدار 2.0 يعمل بشكل صحيح؟"}}, md::TextDirection::RightToLeft, 145.0, true, true},
        {"ltr-with-arabic", {{u8"Markline renders العربية inside an English paragraph correctly."}}, md::TextDirection::LeftToRight, 150.0, true, false},
        {"hebrew-latin-digits", {{u8"שלום Markline 2026, בדיקת כיוון וגלישת שורות בתוך פסקה."}}, md::TextDirection::RightToLeft, 140.0, true, true},
        {"rtl-across-styled-spans",
            {{u8"هذه بداية عربية ", false, false}, {"bold English 42", true, false}, {u8" ثم نهاية عربية مائلة للاختبار.", false, true}},
            md::TextDirection::RightToLeft,
            125.0,
            true,
            true}};

    const std::shared_ptr<md::ParagraphLayoutRuntime> runtime = createIOSParagraphRuntime("PingFangSC", 14);
    XCTAssertTrue(runtime != nullptr);
    if (!runtime) return;

    md::FriBidiResolver bidi;
    for (const BidiCase& testCase : cases) {
        std::string paragraphText;
        std::vector<md::InlineItem> items;
        for (const StyledSpan& span : testCase.spans) {
            const size_t start = paragraphText.size();
            paragraphText += span.text;
            md::InlineItem item = md::InlineItem::textRun(span.text, {static_cast<int>(start), static_cast<int>(paragraphText.size())});
            item.style.bold = span.bold;
            item.style.italic = span.italic;
            items.push_back(std::move(item));
        }

        md::ParagraphLayoutTransactionRequest request;
        request.transactionId = "bidi-matrix-" + testCase.name;
        request.items = items;
        request.maxWidth = testCase.width;
        request.lineHeight = 18.0;
        request.align = md::Align::Natural;
        const auto result = runtime->execute(std::move(request));

        XCTAssertTrue(result && result->ready(), @"case: %s", testCase.name.c_str());
        if (!result || !result->ready()) continue;
        XCTAssertEqual(result->paragraphFrame.bidiParagraph.baseDirection, testCase.expectedBaseDirection, @"case: %s", testCase.name.c_str());
        XCTAssertGreaterThan(result->paragraphFrame.lines.size(), static_cast<size_t>(1), @"case: %s", testCase.name.c_str());
        XCTAssertEqual(result->textRuntimes().size(), testCase.spans.size(), @"case: %s", testCase.name.c_str());

        bool hasLtr = false;
        bool hasRtl = false;
        bool hasNestedLevel = false;
        for (const md::FontFallbackRuntimeResult& span : result->textRuntimes()) {
            XCTAssertEqual(span.bidiParagraph.baseDirection, testCase.expectedBaseDirection, @"case: %s", testCase.name.c_str());
            for (const md::FontFallbackRuntimeRun& run : span.runs) {
                hasLtr = hasLtr || run.direction == md::TextDirection::LeftToRight;
                hasRtl = hasRtl || run.direction == md::TextDirection::RightToLeft;
                hasNestedLevel = hasNestedLevel || run.embeddingLevel >= 2;
                XCTAssertTrue(run.shapingResult().productionTransactionCommitted, @"case: %s", testCase.name.c_str());
            }
        }
        if (testCase.expectsMixedDirections) {
            XCTAssertTrue(hasLtr && hasRtl, @"case: %s", testCase.name.c_str());
        }
        if (testCase.expectsNestedLevel) {
            XCTAssertTrue(hasNestedLevel, @"case: %s", testCase.name.c_str());
        }

        for (const md::LineFrame& line : result->paragraphFrame.lines) {
            XCTAssertFalse(line.children.empty(), @"case: %s", testCase.name.c_str());
            if (line.children.empty()) continue;
            double left = testCase.width;
            double right = 0.0;
            int logicalStart = std::numeric_limits<int>::max();
            int logicalEnd = 0;
            for (const md::InlineFrame& child : line.children) {
                left = std::min(left, static_cast<double>(child.x));
                right = std::max(right, static_cast<double>(child.x) + child.width);
                logicalStart = std::min(logicalStart, child.item.sourceRange.start);
                logicalEnd = std::max(logicalEnd, child.item.sourceRange.end);
                XCTAssertGreaterThanOrEqual(child.x, -0.5, @"case: %s", testCase.name.c_str());
                XCTAssertLessThanOrEqual(child.x + child.width, testCase.width + 0.5, @"case: %s", testCase.name.c_str());
            }
            if (testCase.expectedBaseDirection == md::TextDirection::RightToLeft) {
                XCTAssertEqualWithAccuracy(right, testCase.width, 0.5, @"case: %s", testCase.name.c_str());
            } else {
                XCTAssertEqualWithAccuracy(left, 0.0, 0.5, @"case: %s", testCase.name.c_str());
            }

            std::vector<size_t> expectedOffsets;
            XCTAssertTrue(bidi.reorderLine(
                paragraphText,
                static_cast<size_t>(logicalStart),
                static_cast<size_t>(logicalEnd),
                expectedOffsets), @"case: %s", testCase.name.c_str());
            size_t previousRank = 0;
            bool first = true;
            for (const md::InlineFrame& child : line.children) {
                size_t rank = expectedOffsets.size();
                for (size_t index = 0; index < expectedOffsets.size(); ++index) {
                    if (expectedOffsets[index] >= static_cast<size_t>(child.item.sourceRange.start) &&
                        expectedOffsets[index] < static_cast<size_t>(child.item.sourceRange.end)) {
                        rank = std::min(rank, index);
                    }
                }
                XCTAssertLessThan(rank, expectedOffsets.size(), @"case: %s", testCase.name.c_str());
                if (!first) {
                    XCTAssertGreaterThanOrEqual(rank, previousRank, @"case: %s", testCase.name.c_str());
                }
                previousRank = rank;
                first = false;
            }
        }
    }
}

- (void)testActivateEventsAreResolvedAndCompletedByCrossPlatformCore {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    struct Case {
        std::string markdown;
        md::HitRegionRole role;
        md::DefaultActionKind action;
        std::string url;
        std::string taskMark;
    };
    const std::vector<Case> cases = {
        {"[Open](https://example.com)\n", md::HitRegionRoleLink, md::DefaultActionKind::NavigateLink, "https://example.com", ""},
        {"![Alt](https://example.com/image.png)\n", md::HitRegionRoleImage, md::DefaultActionKind::OpenImage, "https://example.com/image.png", ""},
        {"- [x] done\n", md::HitRegionRoleTask, md::DefaultActionKind::ToggleTask, "", "x"}};

    for (const Case& testCase : cases) {
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        const std::shared_ptr<md::RenderDocument> document = builder.build(testCase.markdown);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;

        const std::shared_ptr<const md::RenderPlan> plan = document->renderPlan();
        XCTAssertTrue(plan != nullptr);
        if (!plan) continue;
        const auto tree = document->getRenderTree();
        const auto command = std::find_if(plan->commands.begin(), plan->commands.end(), [&](const md::FrameRenderCommand& candidate) {
            const md::FrameRenderItem* fragment = tree ? tree->fragment(candidate.fragmentId) : nullptr;
            return fragment && fragment->role == testCase.role;
        });
        XCTAssertTrue(command != plan->commands.end());
        if (command == plan->commands.end()) continue;

        const md::FrameRect& rect = command->payload.visibleRect;
        const std::shared_ptr<const md::ActivateEvent> event = document->createActivateEvent(rect.x + rect.width * 0.5, rect.y + rect.height * 0.5);
        XCTAssertTrue(event != nullptr);
        if (!event) continue;
        XCTAssertEqual(event->type(), md::EventType::Activate);
        XCTAssertEqual(event->origin(), md::EventOrigin::Touch);
        XCTAssertEqual(event->documentGeneration(), plan->documentGeneration);
        XCTAssertGreaterThan(event->sequence(), 0ULL);
        XCTAssertEqual(event->target().role(), testCase.role);
        XCTAssertEqual(event->target().url(), testCase.url);
        XCTAssertEqual(event->target().taskMark(), testCase.taskMark);
        XCTAssertTrue(event->target().sourceRange().isValid());
        const std::shared_ptr<const md::ActivateEvent> repeated = document->createActivateEvent(rect.x + rect.width * 0.5, rect.y + rect.height * 0.5);
        XCTAssertTrue(repeated != nullptr);
        if (repeated) XCTAssertGreaterThan(repeated->sequence(), event->sequence());

        const std::shared_ptr<const md::ActivateEvent> accessibility = document->createActivateEventForTarget(event->target().identifier(), md::EventOrigin::Accessibility);
        XCTAssertTrue(accessibility != nullptr);
        if (accessibility) {
            XCTAssertEqual(accessibility->origin(), md::EventOrigin::Accessibility);
            XCTAssertEqual(accessibility->target().identifier(), event->target().identifier());
            XCTAssertGreaterThan(accessibility->sequence(), event->sequence());
        }

        const md::DefaultActionDecision ready = document->completeActivateEvent(*event, md::EventDisposition::Continue);
        XCTAssertEqual(ready.status(), md::DefaultActionStatus::Ready);
        XCTAssertEqual(ready.action().kind(), testCase.action);
        XCTAssertTrue(ready.shouldExecute());

        const md::DefaultActionDecision prevented = document->completeActivateEvent(*event, md::EventDisposition::PreventDefault);
        XCTAssertEqual(prevented.status(), md::DefaultActionStatus::Prevented);
        XCTAssertFalse(prevented.shouldExecute());

        const md::DefaultActionDecision handled = document->completeActivateEvent(*event, md::EventDisposition::Handled);
        XCTAssertEqual(handled.status(), md::DefaultActionStatus::Handled);
        XCTAssertFalse(handled.shouldExecute());
    }
}

- (void)testActivateEventRejectsStaleDocumentGeneration {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 14.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->align = md::Align::Left;

    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const std::shared_ptr<md::RenderDocument> document = builder.build("[Open](https://example.com)\n");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto tree = document->getRenderTree();
    const auto command = std::find_if(document->renderPlan()->commands.begin(), document->renderPlan()->commands.end(), [&](const md::FrameRenderCommand& candidate) {
        const md::FrameRenderItem* fragment = tree ? tree->fragment(candidate.fragmentId) : nullptr;
        return fragment && fragment->role == md::HitRegionRoleLink;
    });
    XCTAssertTrue(command != document->renderPlan()->commands.end());
    if (command == document->renderPlan()->commands.end()) return;
    const md::FrameRenderItem* fragment = tree ? tree->fragment(command->fragmentId) : nullptr;
    XCTAssertTrue(fragment != nullptr);
    XCTAssertEqual(fragment ? fragment->role : md::HitRegionRoleNone, md::HitRegionRoleLink);

    const md::FrameRect& rect = command->payload.visibleRect;
    const std::shared_ptr<const md::ActivateEvent> resolved = document->createActivateEvent(rect.x + rect.width * 0.5, rect.y + rect.height * 0.5);
    XCTAssertTrue(resolved != nullptr);
    if (!resolved) return;
    const md::ActivateEvent stale(resolved->sequence(), resolved->documentGeneration() + 1, resolved->origin(), resolved->documentPoint(), resolved->target());
    const md::DefaultActionDecision decision = document->completeActivateEvent(stale, md::EventDisposition::Continue);
    XCTAssertEqual(decision.status(), md::DefaultActionStatus::StaleGeneration);
    XCTAssertFalse(decision.shouldExecute());
}

- (void)testSelectionEventsUsePublishedRenderTreeAndSharedSequence {
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument("Select this text across the line.\n", 320.0, 14.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const std::shared_ptr<const md::RenderPlan> plan = document->renderPlan();
    const auto text = std::find_if(plan->commands.begin(), plan->commands.end(), [](const md::FrameRenderCommand& command) {
        return command.type == md::FrameRenderCommandType::DrawText && command.payload.visibleRect.width > 0.0;
    });
    XCTAssertTrue(text != plan->commands.end());
    if (text == plan->commands.end()) return;

    const md::FrameRect& rect = text->payload.visibleRect;
    const std::shared_ptr<const md::SelectionEvent> start = document->createSelectionEvent(rect.x + 1.0, rect.y + rect.height * 0.5, rect.x + 1.0, rect.y + rect.height * 0.5, md::SelectionPhase::Start);
    XCTAssertTrue(start != nullptr);
    const std::shared_ptr<const md::SelectionEvent> event = document->createSelectionEvent(rect.x + 1.0, rect.y + rect.height * 0.5, rect.x + rect.width - 1.0, rect.y + rect.height * 0.5, md::SelectionPhase::Change);
    XCTAssertTrue(event != nullptr);
    if (event) {
        XCTAssertTrue(event->snapshot().valid());
        XCTAssertEqual(event->snapshot().sourceRange.start, event->sourceRange().start);
        XCTAssertEqual(event->snapshot().selectedText, event->selectedText());
    }
    if (!event) return;
    XCTAssertEqual(event->type(), md::EventType::Selection);
    XCTAssertEqual(event->phase(), md::SelectionPhase::Change);
    XCTAssertEqual(event->origin(), md::EventOrigin::Touch);
    XCTAssertEqual(event->documentGeneration(), plan->documentGeneration);
    XCTAssertTrue(event->sourceRange().isValid());
    XCTAssertGreaterThan(event->focusPoint().x(), event->anchorPoint().x());
}

- (void)testSelectionControllerOwnsLifecycleAndInvalidatesOnPublication {
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument("Select this text across the line.\n", 320.0, 14.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const std::shared_ptr<const md::RenderPlan> plan = document->renderPlan();
    const auto text = std::find_if(plan->commands.begin(), plan->commands.end(), [](const md::FrameRenderCommand& command) {
        return command.type == md::FrameRenderCommandType::DrawText && command.payload.visibleRect.width > 0.0;
    });
    XCTAssertTrue(text != plan->commands.end());
    if (text == plan->commands.end()) return;

    const md::FrameRect rect = text->payload.visibleRect;
    const double anchorX = rect.x + 1.0;
    const double focusX = rect.x + rect.width - 1.0;
    const double y = rect.y + rect.height * 0.5;
    XCTAssertTrue(document->createSelectionEvent(anchorX, y, focusX, y, md::SelectionPhase::Change) == nullptr);
    XCTAssertFalse(document->selectionUpdate().active());

    XCTAssertTrue(document->createSelectionEvent(anchorX, y, anchorX, y, md::SelectionPhase::Start) != nullptr);
    md::SelectionUpdate update = document->selectionUpdate();
    XCTAssertTrue(update.active());
    XCTAssertEqual(update.state, md::SelectionState::Selecting);
    XCTAssertEqual(update.documentGeneration, plan->documentGeneration);

    XCTAssertTrue(document->createSelectionEvent(anchorX, y, focusX, y, md::SelectionPhase::Change) != nullptr);
    update = document->selectionUpdate();
    XCTAssertTrue(update.active());
    XCTAssertEqual(update.state, md::SelectionState::Selecting);

    XCTAssertTrue(document->createSelectionEvent(anchorX, y, focusX, y, md::SelectionPhase::End) != nullptr);
    update = document->selectionUpdate();
    XCTAssertTrue(update.active());
    XCTAssertEqual(update.state, md::SelectionState::Selected);

    XCTAssertTrue(document->createSelectionEvent(anchorX, y, focusX, y, md::SelectionPhase::Cancel) != nullptr);
    XCTAssertFalse(document->selectionUpdate().active());

    XCTAssertTrue(document->createSelectionEvent(anchorX, y, focusX, y, md::SelectionPhase::Start) != nullptr);
    std::shared_ptr<md::RenderPlan> nextPlan = std::make_shared<md::RenderPlan>(*plan);
    ++nextPlan->documentGeneration;
    nextPlan->publicationReceipt.documentGeneration = nextPlan->documentGeneration;
    XCTAssertTrue(document->commitRenderDocument(nextPlan, document->getRenderTree()));
    XCTAssertFalse(document->selectionUpdate().active());
}

- (void)testPreparedSelectionGeometryRemainsImmutableAcrossQueriesAndPublications {
    const auto first = buildIOSSelectionDocument("alpha **beta** gamma &amp; delta", 320, 16, MarklineAlignLeft);
    const auto next = buildIOSSelectionDocument("new publication", 320, 16, MarklineAlignLeft);
    XCTAssertTrue(first && next);
    if (!first || !next) return;
    const auto publication = first->publicationSnapshot();
    const auto& layout = *publication->tree->renderSnapshot();
    const md::SelectionResolver resolver(layout, publication->sourceContent);
    const auto all = resolver.selectAll();
    XCTAssertTrue(all.valid());
    XCTAssertEqual(all.selectedText, std::string("alpha beta gamma & delta"));
    const md::EventPoint anchor(all.startPosition.caretRect.x + 1, all.startPosition.caretRect.y + all.startPosition.caretRect.height * 0.5);
    const md::EventPoint focus(all.endPosition.caretRect.x + 1, all.endPosition.caretRect.y + all.endPosition.caretRect.height * 0.5);
    const auto expected = resolver.resolve(anchor, focus, md::SelectionGranularity::Grapheme);
    XCTAssertTrue(expected.valid());
    for (size_t iteration = 0; iteration < 20; ++iteration) {
        const auto actual = first->resolveSelection(anchor.x(), anchor.y(), focus.x(), focus.y(), md::SelectionGranularity::Grapheme);
        XCTAssertEqual(actual.selectedText, expected.selectedText);
        XCTAssertEqual(actual.sourceRange.start, expected.sourceRange.start);
        XCTAssertEqual(actual.sourceRange.end, expected.sourceRange.end);
        XCTAssertEqual(actual.fragments.size(), expected.fragments.size());
        const auto reverse = resolver.resolve(focus, anchor, md::SelectionGranularity::Grapheme);
        XCTAssertEqual(reverse.selectedText, expected.selectedText);
        XCTAssertTrue(reverse.backward);
        XCTAssertEqual(resolver.findText("beta").size(), size_t(1));
        XCTAssertEqual(resolver.selectAll().selectedText, all.selectedText);
    }
    first->setSourceContent(next->getSourceContent());
    first->setRawContent(next->getRawContent());
    XCTAssertTrue(first->commitRenderDocument(next->renderPlan(), next->getRenderTree()));
    XCTAssertEqual(first->findText("beta").size(), size_t(0));
    XCTAssertEqual(first->findText("publication").size(), size_t(1));
    XCTAssertEqual(resolver.findText("beta").size(), size_t(1));
    XCTAssertEqual(resolver.selectAll().selectedText, all.selectedText);
    XCTAssertEqual(resolver.resolve(anchor, focus, md::SelectionGranularity::Grapheme).selectedText, expected.selectedText);
}

- (void)testPreparedSelectionGeometrySupportsConcurrentReadOnlyQueries {
    const auto document = buildIOSSelectionDocument("alpha **beta** gamma", 320, 16, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    const auto layout = document->getRenderTree()->renderSnapshot();
    const md::SelectionResolver resolver(*layout, document->getSourceContent());
    std::atomic<bool> valid{true};
    std::vector<std::thread> readers;
    for (size_t worker = 0; worker < 4; ++worker) {
        readers.emplace_back([&] {
            for (size_t iteration = 0; iteration < 20; ++iteration) {
                if (resolver.selectAll().selectedText != "alpha beta gamma" || resolver.findText("beta").size() != 1 || document->findText("alpha").size() != 1) valid.store(false);
            }
        });
    }
    for (auto& reader : readers) reader.join();
    XCTAssertTrue(valid.load());
}

- (void)testImageSelectionIsAtomicAndCopiesPlaceholder {
    MarklineParam *param = [MarklineParam new];
    param.maxWidth = 240; param.fontSize = 16;
    param.content = @"<img src=\"https://example.com/image.png\" alt=\"Private alt\" width=\"120\" height=\"80\">";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 240, document.height);
    const auto& frames = document.document->getRenderTree()->queryIndex();
    const auto image = std::find_if(frames.begin(), frames.end(), [](const md::FrameRenderItem& item) {
        return item.type == md::FrameTypeCustomView && !item.imageResourceId.empty();
    });
    XCTAssertTrue(image != frames.end());
    if (image == frames.end()) return;
    CGPoint point = CGPointMake(image->rect.x + image->rect.width / 2, image->rect.y + image->rect.height / 2);
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point": @(point), @"viewPoint": @(point)}];
    XCTAssertTrue(view.selectView.hasSelection);
    XCTAssertEqualObjects(view.selectedText, @"[图片]");
    XCTAssertEqual(view.selectView.rects.count, 1u);
    CGRect selected = view.selectView.rects.firstObject.CGRectValue;
    XCTAssertEqualWithAccuracy(selected.size.width, image->rect.width, 0.01);
    XCTAssertEqualWithAccuracy(selected.size.height, image->rect.height, 0.01);
    [view selectView:view.selectView didInvokeAction:@"markline.copy"];
    XCTAssertEqualObjects(UIPasteboard.generalPasteboard.string, @"[图片]");
    XCTAssertTrue(document.document->findText("Private alt").empty());
    XCTAssertTrue(document.document->findText("[图片]").empty());
}

- (void)testCustomContainerKeepsOneDocumentSelectionAndNativeChrome {
    MarklineParam *param = [MarklineParam new];
    param.maxWidth = 320; param.fontSize = 16;
    param.content = @"Before paragraph.\n\n<card>\n\n<business-owned-structure />\n\n</card>\n\nAfter paragraph.";
    param.allowedCustomHTMLTags = @[@"card"];
    __block UIView *chrome = nil;
    __block MarklineCustomElementContext *capturedContext = nil;
    MarklineCustomElementProvider *provider = [[MarklineCustomElementProvider alloc] initWithDeclaration:^MarklineCustomElementDeclaration *(MarklineCustomElementRequest *request) {
        return [[MarklineCustomElementDeclaration alloc] initWithMarkdownIdentifier:@"body" source:@"## Inside heading\n\nBody **bold** &amp; `code`."];
    } prepare:^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        capturedContext = context;
        CGSize body = [context measureMarkdownWithWidth:context.maximumSize.width - 32];
        return [[MarklinePreparedCustomElement alloc] initWithWidth:context.maximumSize.width height:40 + body.height + 50 depth:0 markdownRect:CGRectMake(16, 40, body.width, body.height) accessibilityText:@"" factory:^UIView *(CGSize size, CGRect markdownRect) {
            chrome = [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
            chrome.backgroundColor = UIColor.redColor;
            UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
            button.frame = CGRectMake(0, 0, size.width, 40); [button setTitle:@"Action" forState:UIControlStateNormal];
            [chrome addSubview:button]; return chrome;
        }];
    } concurrent:NO];
    param.customElements = @[[MarklineCustomElementRegistration tag:@"card" structure:MarklineCustomElementStructureMarkdownContainer provider:provider]];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    if (!document) return;
    XCTAssertThrowsSpecificNamed([capturedContext measureMarkdownWithWidth:100], NSException, NSInternalInconsistencyException);
    MarklineSelectionSnapshot *bodyMatch = [document findText:@"Body bold & code." caseSensitive:YES limit:1].firstObject;
    XCTAssertTrue([bodyMatch.startPosition.sourceRegionIdentifier hasSuffix:@"/body"]);
    XCTAssertEqual(bodyMatch.startPosition.sourceRegionOffset, [@"## Inside heading\n\n" lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 320, document.height);
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 390, 844)];
    UIViewController *controller = [UIViewController new]; window.rootViewController = controller;
    [controller.view addSubview:view]; [window makeKeyAndVisible];
    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithSize:view.bounds.size];
    [renderer imageWithActions:^(UIGraphicsImageRendererContext *context) { [view.layer renderInContext:context.CGContext]; }];
    [view layoutIfNeeded]; [chrome.superview layoutIfNeeded];
    XCTAssertNotNil(chrome);
    const auto before = document.document->findText("Before paragraph.");
    const auto inside = document.document->findText("Body bold & code.");
    const auto after = document.document->findText("After paragraph.");
    XCTAssertEqual(before.size(), 1u); XCTAssertEqual(inside.size(), 1u); XCTAssertEqual(after.size(), 1u);
    if (before.empty() || inside.empty() || after.empty()) return;
    const auto first = before[0].fragments.front().rect, last = after[0].fragments.back().rect;
    CGPoint start = CGPointMake(first.x + 1, first.y + first.height / 2);
    CGPoint finish = CGPointMake(last.x + last.width - 1, last.y + last.height / 2);
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point": @(start), @"viewPoint": @(start)}];
    [view.selectView fireEvent:MarklineSelectEventChangeSelection info:@{@"point": @(finish), @"viewPoint": @(finish)}];
    XCTAssertTrue([view.selectedText containsString:@"Inside heading"]);
    XCTAssertTrue([view.selectedText containsString:@"Body bold & code."]);
    XCTAssertTrue([view.selectedText containsString:@"After paragraph."]);
    XCTAssertFalse([view.selectedText containsString:@"<card"]);
    NSString *copied = view.selectedText;
    [view selectView:view.selectView didInvokeAction:@"markline.copy"];
    XCTAssertEqualObjects(UIPasteboard.generalPasteboard.string, copied);
    UIView *host = chrome.superview;
    XCTAssertNotNil(host.layer.mask);
    XCTAssertNil([host hitTest:CGPointMake(20, 45) withEvent:nil]);
    XCTAssertTrue([[host hitTest:CGPointMake(20, 20) withEvent:nil] isKindOfClass:UIButton.class]);
    window.hidden = YES;
}

- (void)testPlainTapDismissesActiveSelection {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"Select this text, then tap plain content.";
    param.maxWidth = 320.0;
    param.fontSize = 16.0;
    param.fontName = @"PingFangSC";
    param.align = MarklineAlignLeft;
    MarklineDocument *platformDocument = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(platformDocument);
    if (!platformDocument) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:platformDocument];
    view.frame = CGRectMake(0.0, 0.0, param.maxWidth, platformDocument.height);
    const auto command = std::find_if(platformDocument.document->renderPlan()->commands.begin(), platformDocument.document->renderPlan()->commands.end(), [](const md::FrameRenderCommand& candidate) {
        return candidate.type == md::FrameRenderCommandType::DrawText && candidate.payload.visibleRect.width > 0.0;
    });
    XCTAssertTrue(command != platformDocument.document->renderPlan()->commands.end());
    if (command == platformDocument.document->renderPlan()->commands.end()) return;

    const md::FrameRect rect = command->payload.visibleRect;
    const CGPoint point = CGPointMake(rect.x + rect.width * 0.25, rect.y + rect.height * 0.5);
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point" : @(point), @"viewPoint" : @(point)}];
    [view.selectView fireEvent:MarklineSelectEventFinishSelection info:@{@"point" : @(point), @"viewPoint" : @(point)}];
    XCTAssertTrue(view.selectView.hasSelection);
    XCTAssertGreaterThan(view.selectView.rects.count, (NSUInteger)0);

    XCTAssertTrue([view handleSingleTouchEvent:CGPointMake(319.0, point.y)]);
    XCTAssertFalse(view.selectView.hasSelection);
    XCTAssertEqual(view.selectView.rects.count, (NSUInteger)0);
}

- (void)testRejectedSelectionEventCancelsCoreAndPlatformState {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"Select this text, then reject the drag.";
    param.maxWidth = 320.0;
    param.fontSize = 16.0;
    param.fontName = @"PingFangSC";
    param.align = MarklineAlignLeft;
    MarklineDocument *platformDocument = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(platformDocument);
    if (!platformDocument) return;

    MarklineView *view = [[MarklineView alloc] initWithDocument:platformDocument];
    view.frame = CGRectMake(0.0, 0.0, param.maxWidth, platformDocument.height);
    MarklineRejectingSelectionDelegate *delegate = [[MarklineRejectingSelectionDelegate alloc] init];
    delegate.disposition = MarklineEventDispositionContinue;
    view.delegate = delegate;
    const auto command = std::find_if(platformDocument.document->renderPlan()->commands.begin(), platformDocument.document->renderPlan()->commands.end(), [](const md::FrameRenderCommand& candidate) {
        return candidate.type == md::FrameRenderCommandType::DrawText && candidate.payload.visibleRect.width > 0.0;
    });
    XCTAssertTrue(command != platformDocument.document->renderPlan()->commands.end());
    if (command == platformDocument.document->renderPlan()->commands.end()) return;

    const md::FrameRect rect = command->payload.visibleRect;
    const CGPoint start = CGPointMake(rect.x + 2.0, rect.y + rect.height * 0.5);
    const CGPoint focus = CGPointMake(rect.x + rect.width - 2.0, start.y);
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point" : @(start), @"viewPoint" : @(start)}];
    XCTAssertTrue(view.selectView.hasSelection);
    XCTAssertTrue(platformDocument.document->selectionUpdate().active());

    delegate.disposition = MarklineEventDispositionPreventDefault;
    [view.selectView fireEvent:MarklineSelectEventChangeSelection info:@{@"point" : @(focus), @"viewPoint" : @(focus)}];
    XCTAssertEqual(delegate.selectionEventCount, (NSUInteger)2);
    XCTAssertFalse(view.selectView.hasSelection);
    XCTAssertFalse(platformDocument.document->selectionUpdate().active());
    XCTAssertEqual(view.selectView.rects.count, (NSUInteger)0);
}

- (void)testSelectionPublishesDirectionAwareCaretPositions {
    struct DirectionCase {
        std::string text;
        md::TextDirection direction;
    };
    const std::vector<DirectionCase> cases = {{"Markline", md::TextDirection::LeftToRight}, {u8"مرحبا", md::TextDirection::RightToLeft}};

    for (const DirectionCase& testCase : cases) {
        const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(testCase.text, 320.0, 18.0);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;

        const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
        const auto item = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [&](const md::FrameRenderItem& candidate) {
            return candidate.retainedGlyphRun && candidate.retainedGlyphRun->direction == testCase.direction && !candidate.retainedGlyphRun->clusters.empty() && candidate.rect.width > 0.0;
        });
        XCTAssertTrue(item != tree->queryIndex().end());
        if (item == tree->queryIndex().end()) continue;

        const double x = item->rect.x + item->rect.width * 0.5;
        const double y = item->rect.y + item->rect.height * 0.5;
        const md::SelectionSnapshot selection = document->resolveSelection(x, y, x, y, md::SelectionGranularity::Word);
        XCTAssertTrue(selection.valid());
        XCTAssertTrue(selection.startPosition.valid());
        XCTAssertTrue(selection.endPosition.valid());
        XCTAssertEqual(selection.startPosition.rightToLeft, testCase.direction == md::TextDirection::RightToLeft);
        XCTAssertEqual(selection.endPosition.rightToLeft, testCase.direction == md::TextDirection::RightToLeft);
        if (!selection.startPosition.valid() || !selection.endPosition.valid()) continue;
        if (testCase.direction == md::TextDirection::RightToLeft) {
            XCTAssertGreaterThan(selection.startPosition.caretRect.x, selection.endPosition.caretRect.x);
        } else {
            XCTAssertLessThan(selection.startPosition.caretRect.x, selection.endPosition.caretRect.x);
        }
    }
}

- (void)testSelectionUsesRetainedArabicLigatureClusterGeometry {
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(u8"لا", 320.0, 24.0);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const auto item = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.retainedGlyphRun->direction == md::TextDirection::RightToLeft && !candidate.retainedGlyphRun->clusters.empty();
    });
    XCTAssertTrue(item != tree->queryIndex().end());
    if (item == tree->queryIndex().end()) return;

    const double x = item->rect.x + item->rect.width * 0.5;
    const double y = item->rect.y + item->rect.height * 0.5;
    const md::SelectionSnapshot selection = document->resolveSelection(x, y, x, y, md::SelectionGranularity::Grapheme);
    XCTAssertTrue(selection.valid());
    XCTAssertEqual(selection.sourceRange.start, item->retainedGlyphRun->clusters.front().sourceRange.start);
    XCTAssertEqual(selection.sourceRange.end, item->retainedGlyphRun->clusters.front().sourceRange.end);
    XCTAssertGreaterThan(selection.startPosition.caretRect.x, selection.endPosition.caretRect.x);
}

- (void)testSelectionAcrossMixedBidiRunsKeepsLogicalEndpointsAndBackwardState {
    const std::string content = u8"Test كيف يمكنني الحفاظ على علاقة صحية end";
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(content, 320.0, 18.0);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const auto ltr = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.retainedGlyphRun->direction == md::TextDirection::LeftToRight && candidate.sourceRange.start == 0 && candidate.sourceRange.end > 0;
    });
    const auto rtl = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.retainedGlyphRun->direction == md::TextDirection::RightToLeft && candidate.sourceRange.start >= 5;
    });
    XCTAssertTrue(ltr != tree->queryIndex().end());
    XCTAssertTrue(rtl != tree->queryIndex().end());
    if (ltr == tree->queryIndex().end() || rtl == tree->queryIndex().end()) return;

    XCTAssertFalse(ltr->retainedGlyphRun->glyphs.empty());
    if (ltr->retainedGlyphRun->glyphs.empty()) return;
    const auto& firstGlyph = ltr->retainedGlyphRun->glyphs.front();
    const double ltrX = firstGlyph.x + firstGlyph.xAdvance * 0.5;
    const double ltrY = ltr->rect.y + ltr->rect.height * 0.5;
    const double rtlX = rtl->rect.x + rtl->rect.width * 0.5;
    const double rtlY = rtl->rect.y + rtl->rect.height * 0.5;
    const md::SelectionSnapshot forward = document->resolveSelection(ltrX, ltrY, rtlX, rtlY, md::SelectionGranularity::Grapheme);
    const md::SelectionSnapshot backward = document->resolveSelection(rtlX, rtlY, ltrX, ltrY, md::SelectionGranularity::Grapheme);
    XCTAssertTrue(forward.valid());
    XCTAssertTrue(backward.valid());
    XCTAssertFalse(forward.backward);
    XCTAssertTrue(backward.backward);
    XCTAssertEqual(forward.sourceRange.start, backward.sourceRange.start);
    XCTAssertEqual(forward.sourceRange.end, backward.sourceRange.end);
    XCTAssertEqual(forward.selectedText, backward.selectedText);
    XCTAssertFalse(forward.startPosition.rightToLeft);
    XCTAssertTrue(forward.endPosition.rightToLeft);
}

- (void)testSelectionWordBoundarySurvivesNestedInlineStyles {
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument("before **[deeply styled link](https://example.com)** after", 320.0, 16.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const auto item = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.role == md::HitRegionRoleLink && candidate.textData().text.find("d") != std::string::npos;
    });
    XCTAssertTrue(item != tree->queryIndex().end());
    if (item == tree->queryIndex().end()) return;

    // A paint fragment may cover a whole run; keep the click on the first "d".
    XCTAssertFalse(item->retainedGlyphRun->glyphs.empty());
    if (item->retainedGlyphRun->glyphs.empty()) return;
    const auto& firstGlyph = item->retainedGlyphRun->glyphs.front();
    const double x = firstGlyph.x + firstGlyph.xAdvance * 0.5;
    const double y = item->rect.y + item->rect.height * 0.5;
    const md::SelectionSnapshot selection = document->resolveSelection(x, y, x, y, md::SelectionGranularity::Word);
    XCTAssertTrue(selection.valid());
    XCTAssertEqual(selection.selectedText, std::string("deeply"));
    XCTAssertTrue(selection.startPosition.valid());
    XCTAssertTrue(selection.endPosition.valid());
}

- (void)testSelectionAcrossMarkdownSyntaxUsesOriginalSourceCoordinates {
    const std::string content = "**alpha** *beta* [gamma](https://example.com)";
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(content, 320.0, 16.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const int alphaOffset = static_cast<int>(content.find("alpha") + 2);
    const int gammaOffset = static_cast<int>(content.find("gamma") + 2);
    const auto alpha = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [alphaOffset](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.sourceRange.start <= alphaOffset && candidate.sourceRange.end > alphaOffset;
    });
    const auto gamma = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [gammaOffset](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.sourceRange.start <= gammaOffset && candidate.sourceRange.end > gammaOffset;
    });
    XCTAssertTrue(alpha != tree->queryIndex().end());
    XCTAssertTrue(gamma != tree->queryIndex().end());
    if (alpha == tree->queryIndex().end() || gamma == tree->queryIndex().end()) return;

    const md::SelectionSnapshot selection = document->resolveSelection(alpha->rect.x + alpha->rect.width * 0.5, alpha->rect.y + alpha->rect.height * 0.5, gamma->rect.x + gamma->rect.width * 0.5, gamma->rect.y + gamma->rect.height * 0.5, md::SelectionGranularity::Word);
    XCTAssertTrue(selection.valid());
    XCTAssertEqual(selection.selectedText, std::string("alpha beta gamma"));
    XCTAssertEqual(document->getRawContent(), std::string("alpha beta gamma"));
}

- (void)testSelectionWordBoundaryStopsAtTableCell {
    const std::string content = "| Name | Platform | Parser | Layout | Event handling | Long description |\n"
        "| --- | --- | --- | --- | --- | --- |\n"
        "| Markline | iOS | md4c callbacks | RenderTree | click, selection, scroll | A long cell |\n";
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(content, 180.0, 14.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const int targetOffset = static_cast<int>(content.find("RenderTree") + 2);
    const auto item = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [targetOffset](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.sourceRange.start <= targetOffset && candidate.sourceRange.end > targetOffset && !candidate.blockContainerId.empty();
    });
    XCTAssertTrue(item != tree->queryIndex().end());
    if (item == tree->queryIndex().end()) return;

    const double x = item->rect.x + item->rect.width * 0.5;
    const double y = item->rect.y + item->rect.height * 0.5;
    const md::SelectionSnapshot selection = document->resolveSelection(x, y, x, y, md::SelectionGranularity::Word);
    XCTAssertTrue(selection.valid());
    XCTAssertEqualObjects([NSString stringWithUTF8String:selection.selectedText.c_str()], @"RenderTree");
}

- (void)testSelectionDraggingIntoLineEndWhitespaceClampsToVisualLine {
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(u8"第一行需要换行来形成多行文本，第二行继续提供足够多的汉字，第三行仍然存在。", 170.0, 16.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const auto item = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& candidate) {
        return candidate.retainedGlyphRun && candidate.lineIndex == 1 && candidate.rect.width > 0.0;
    });
    XCTAssertTrue(item != tree->queryIndex().end());
    if (item == tree->queryIndex().end()) return;

    const double anchorX = item->rect.x + item->rect.width * 0.5;
    const double y = item->rect.y + item->rect.height * 0.5;
    const md::SelectionSnapshot selection = document->resolveSelection(anchorX, y, 10000.0, y, md::SelectionGranularity::Grapheme);
    XCTAssertTrue(selection.valid());
    XCTAssertFalse(selection.fragments.empty());
    for (const md::SelectionFragment& fragment : selection.fragments) XCTAssertEqual(fragment.lineIndex, item->lineIndex);
}

- (void)testSelectionRemainsInsideEachAnchorBlockContainer {
    const std::vector<std::string> fixtures = {
        "```cpp\nconst std::string veryLongName = \"selection stays inside the code block container\";\n```\n\noutside text",
        "| Name | Description with enough text to require horizontal scrolling |\n| --- | --- |\n| Markline | selection stays inside the table block container |\n\noutside text"
    };
    for (const std::string& fixture : fixtures) {
        const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(fixture, 180.0, 14.0, MarklineAlignLeft);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;

        const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
        const auto item = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& candidate) {
            return (candidate.type == md::FrameTypeText || candidate.type == md::FrameTypeInline) && !candidate.textData().text.empty() && !candidate.blockContainerId.empty() && candidate.semantic != md::RenderSemantic::CodeLineNumber && candidate.rect.width > 0.0;
        });
        XCTAssertTrue(item != tree->queryIndex().end());
        if (item == tree->queryIndex().end()) continue;

        const double anchorX = item->rect.x + item->rect.width * 0.5;
        const double y = item->rect.y + item->rect.height * 0.5;
        const md::SelectionSnapshot selection = document->resolveSelection(anchorX, y, 10000.0, y, md::SelectionGranularity::Grapheme);
        XCTAssertTrue(selection.valid());
        XCTAssertEqual(selection.startPosition.blockContainerId, item->blockContainerId);
        XCTAssertEqual(selection.endPosition.blockContainerId, item->blockContainerId);
        for (const md::SelectionFragment& fragment : selection.fragments) XCTAssertEqual(fragment.blockContainerId, item->blockContainerId);
    }
}

- (void)testSelectionFragmentsDoNotFillTrailingLineWhitespace {
    const std::string content = u8"测试列表\n- **粗体**、*斜体*、***粗斜体*** 我的声音禁不住有些激动起来，真是受够了。面对国际团队成员，特别是 Adobe 的史蒂夫·齐尔⁠1那些执拗的提问\n- 这是一个很长的链接，需要换行，\"需要\"换行，需要换行，重要的事情说三遍：[www.baidu.com](www.baidu.com) test\n- [www.baidu.com](www.baidu.com)<sup>TM</sup>和下角标<sub>AT</sub>\n- emoji表情：😀😃😄😁\n- html实体：&minus;&alpha;&rArr;&beta;";
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(content, 390.0, 16.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    std::vector<const md::FrameRenderItem*> textItems;
    for (const md::FrameRenderItem& item : tree->queryIndex()) {
        if ((item.type == md::FrameTypeText || item.type == md::FrameTypeInline) && item.retainedGlyphRun && item.semantic != md::RenderSemantic::ListMarker && !item.textData().text.empty()) textItems.push_back(&item);
    }
    XCTAssertGreaterThan(textItems.size(), static_cast<size_t>(2));
    if (textItems.size() <= 2) return;

    const md::FrameRenderItem& first = *textItems[1];
    const md::FrameRenderItem& last = *textItems.back();
    const md::SelectionSnapshot selection = document->resolveSelection(first.rect.x + first.rect.width * 0.5, first.rect.y + first.rect.height * 0.5, last.rect.x + last.rect.width * 0.5, last.rect.y + last.rect.height * 0.5, md::SelectionGranularity::Grapheme);
    XCTAssertTrue(selection.valid());
    for (const md::SelectionFragment& fragment : selection.fragments) {
        XCTAssertLessThanOrEqual(fragment.rect.height, 24.0);
        double glyphLeft = std::numeric_limits<double>::max();
        double glyphRight = std::numeric_limits<double>::lowest();
        for (const md::FrameRenderItem* item : textItems) {
            if (item->blockContainerId != fragment.blockContainerId || !item->retainedGlyphRun || std::abs(item->baseline - fragment.baseline) > 0.5) continue;
            if (item->sourceRange.start >= selection.sourceRange.end || selection.sourceRange.start >= item->sourceRange.end) continue;
            for (const md::GlyphPaintSpan& glyph : item->retainedGlyphRun->glyphs) {
                glyphLeft = std::min(glyphLeft, std::min(glyph.x, glyph.x + glyph.xAdvance));
                glyphRight = std::max(glyphRight, std::max(glyph.x, glyph.x + glyph.xAdvance));
            }
        }
        if (std::isfinite(glyphLeft) && std::isfinite(glyphRight)) {
            XCTAssertGreaterThanOrEqual(fragment.rect.x, glyphLeft - 0.5);
            XCTAssertLessThanOrEqual(fragment.rect.x + fragment.rect.width, glyphRight + 0.5);
        }
    }
}

- (void)testEmojiUsesCoreTextUIFallbackFace {
    CTFontRef nativeEmoji = md::PlatformFontProvider::createFont("SystemEmoji", 0, 16);
    XCTAssertTrue(nativeEmoji != nullptr);
    if (nativeEmoji) {
        CFStringRef postScriptName = CTFontCopyPostScriptName(nativeEmoji);
        NSString *name = (__bridge NSString *)postScriptName;
        XCTAssertTrue([name containsString:@"AppleColorEmojiUI"]);
        if (postScriptName) CFRelease(postScriptName);
        CFRelease(nativeEmoji);
    }

    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(u8"emoji表情：😀😃😄😁", 390.0, 16.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document) return;

    const std::shared_ptr<const md::RenderTree> tree = document->getRenderTree();
    const auto emoji = std::find_if(tree->queryIndex().begin(), tree->queryIndex().end(), [](const md::FrameRenderItem& item) {
        return item.textData().containsColorGlyphs && item.retainedGlyphRun && !item.textData().text.empty();
    });
    XCTAssertTrue(emoji != tree->queryIndex().end());
    if (emoji == tree->queryIndex().end()) return;

    XCTAssertEqual(emoji->textData().fontName, std::string("SystemEmoji"));
}

- (void)testEmojiAdvancesAndSelectionMatchNativeFontMetrics {
    for (int size : {16, 20, 24}) {
        const auto document = buildIOSSelectionDocument(u8"😂🙏😁😭❤️😀👍🏽👨‍👩‍👧‍👦🇨🇳1️⃣", 390.0, size, MarklineAlignLeft);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;
        size_t count = 0;
        for (const auto& item : document->getRenderTree()->queryIndex()) {
            if (!item.textData().containsColorGlyphs || !item.retainedGlyphRun) continue;
            auto resolved = md::PlatformFontProvider::glyphFontResolver()(item.textData().stableFontId, size, item.textData().fontGeneration);
            XCTAssertTrue(resolved.font != nullptr);
            if (!resolved.font) continue;
            double width = 0;
            for (const auto& glyph : item.retainedGlyphRun->glyphs) {
                CGGlyph identifier = static_cast<CGGlyph>(glyph.glyphId);
                CGSize nativeAdvance = {};
                CTFontGetAdvancesForGlyphs(resolved.font, kCTFontOrientationHorizontal, &identifier, &nativeAdvance, 1);
                if (glyph.xAdvance > 0) XCTAssertEqualWithAccuracy(glyph.xAdvance, nativeAdvance.width, 0.05);
                width += glyph.xAdvance;
            }
            XCTAssertEqualWithAccuracy(item.rect.width, width, 0.05);
            CFRelease(resolved.font);
            ++count;
        }
        XCTAssertGreaterThan(count, 0u);
    }
}

- (void)testIOSAdapterPreservesTypedEventPayloads {
    const md::EventTarget target(7, 3, md::HitRegionRoleTask, {11, 16}, std::string(), "checked task", "x");
    const md::ActivateEvent activate(21, 9, md::EventOrigin::Accessibility, md::EventPoint(24.0, 32.0), target);
    MarklineActivateEvent *platformActivate = [MarklineEventAdapter activateEventFromCore:activate];
    XCTAssertEqual(platformActivate.type, MarklineEventTypeActivate);
    XCTAssertEqual(platformActivate.sequence, 21ULL);
    XCTAssertEqual(platformActivate.documentGeneration, 9ULL);
    XCTAssertEqual(platformActivate.origin, MarklineEventOriginAccessibility);
    XCTAssertEqual(platformActivate.target.identifier, 7);
    XCTAssertEqual(platformActivate.target.parentIdentifier, 3);
    XCTAssertEqual(platformActivate.target.role, MarklineEventTargetRoleTask);
    XCTAssertEqualObjects(platformActivate.target.taskMark, @"x");
    XCTAssertTrue(NSEqualRanges(platformActivate.target.sourceRange, NSMakeRange(11, 5)));

    const md::DefaultAction action(md::DefaultAction::kindForRole(target.role()), 9, 21, target);
    const md::DefaultActionDecision coreDecision(md::DefaultActionStatus::Ready, action);
    MarklineDefaultActionDecision *platformDecision = [MarklineEventAdapter decisionFromCore:coreDecision target:platformActivate.target];
    XCTAssertEqual(platformDecision.status, MarklineDefaultActionStatusReady);
    XCTAssertEqual(platformDecision.kind, MarklineDefaultActionKindToggleTask);
    XCTAssertTrue(platformDecision.shouldExecute);

    md::SelectionSnapshot snapshot;
    snapshot.sourceRange = {2, 8};
    snapshot.selectedText = "lected";
    snapshot.fragments.push_back({{4.0, 5.0, 10.0, 18.0}, {2, 8}, "table-1", 19.0, 3});
    snapshot.startPosition = {2, md::TextAffinity::Downstream, {4.0, 5.0, 2.0, 18.0}, "table-1", false};
    snapshot.endPosition = {8, md::TextAffinity::Upstream, {14.0, 5.0, 2.0, 18.0}, "table-1", false};
    snapshot.backward = true;
    const md::SelectionEvent selection(22, 9, md::EventOrigin::Touch, md::SelectionPhase::Change, md::EventPoint(4.0, 5.0), md::EventPoint(14.0, 5.0), snapshot);
    MarklineSelectionEvent *platformSelection = [MarklineEventAdapter selectionEventFromCore:selection];
    XCTAssertEqual(platformSelection.type, MarklineEventTypeSelection);
    XCTAssertEqual(platformSelection.phase, MarklineSelectionPhaseChange);
    XCTAssertTrue(NSEqualRanges(platformSelection.sourceRange, NSMakeRange(2, 6)));
    XCTAssertEqualObjects(platformSelection.snapshot.selectedText, @"lected");
    XCTAssertEqual(platformSelection.snapshot.fragments.count, 1U);
    XCTAssertEqualObjects(platformSelection.snapshot.fragments.firstObject.blockContainerIdentifier, @"table-1");
    XCTAssertTrue(CGRectEqualToRect(platformSelection.snapshot.fragments.firstObject.rect, CGRectMake(4.0, 5.0, 10.0, 18.0)));
    XCTAssertEqual(platformSelection.snapshot.startPosition.affinity, MarklineTextAffinityDownstream);
    XCTAssertEqual(platformSelection.snapshot.endPosition.affinity, MarklineTextAffinityUpstream);
    XCTAssertTrue(platformSelection.snapshot.isBackward);
}

- (void)testStreamRenderSessionPublishesOnlyLatestRevision {
    md::StreamRenderSession session;
    const md::StreamRenderRequest first = session.append("Hello ");
    const md::StreamRenderRequest second = session.append("**stream**");
    XCTAssertEqual(first.revision(), 1ULL);
    XCTAssertEqual(second.revision(), 2ULL);
    XCTAssertEqual(session.content(), std::string("Hello **stream**"));

    bool staleBuildCalled = false;
    const md::StreamRenderResult stale = session.render(first, [&staleBuildCalled](const std::string&, uint64_t) {
        staleBuildCalled = true;
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertEqual(stale.status(), md::StreamRenderStatus::Stale);
    XCTAssertFalse(staleBuildCalled);

    const std::shared_ptr<md::RenderDocument> expected = std::make_shared<md::RenderDocument>();
    const md::StreamRenderResult published = session.render(second, [expected](const std::string& content, uint64_t revision) {
        return content == "Hello **stream**" && revision == 2 ? expected : std::shared_ptr<md::RenderDocument>();
    });
    XCTAssertTrue(published.published());
    XCTAssertEqual(published.document(), expected);
    XCTAssertEqual(session.publishedDocument(), expected);
}

- (void)testStreamRenderSessionPublishesDuringAppendAndInvalidatesReplacement {
    md::StreamRenderSession session;
    auto request = session.append("prefix");
    const auto published = session.render(request, [&session](const std::string&, uint64_t revision) {
        session.append(" tail");
        XCTAssertTrue(session.canPublishRevision(revision));
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertTrue(published.published());
    XCTAssertTrue(session.isPublishedRevision(request.revision()));
    request = session.latestRequest(session.revision());
    const auto replaced = session.render(request, [&session](const std::string&, uint64_t) {
        session.replace("new document");
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertEqual(replaced.status(), md::StreamRenderStatus::Stale);
    XCTAssertFalse(session.isPublishedRevision(published.revision()));
    request = session.latestRequest(session.revision());
    const auto cancelled = session.render(request, [&session](const std::string&, uint64_t) {
        session.cancel();
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertEqual(cancelled.status(), md::StreamRenderStatus::Stale);
}

- (void)testStreamRenderSessionContainsBuildExceptionsAndCanRecover {
    md::StreamRenderSession session;
    const md::StreamRenderRequest failingRequest = session.append("first");

    const md::StreamRenderResult failed = session.render(failingRequest, [](const std::string&, uint64_t) -> std::shared_ptr<md::RenderDocument> {
        throw std::runtime_error("platform callback failed");
    });

    XCTAssertEqual(failed.status(), md::StreamRenderStatus::BuildFailed);
    XCTAssertFalse(failed.published());
    XCTAssertTrue(session.publishedDocument() == nullptr);

    const md::StreamRenderRequest recoveryRequest = session.append(" second");
    const std::shared_ptr<md::RenderDocument> expected = std::make_shared<md::RenderDocument>();
    const md::StreamRenderResult recovered = session.render(recoveryRequest, [expected](const std::string&, uint64_t) { return expected; });
    XCTAssertTrue(recovered.published());
    XCTAssertEqual(session.publishedDocument(), expected);
}

- (void)testBuilderRejectsReentrantParsingAndConfigurationAndRecovers {
#ifdef NDEBUG
    XCTSkip(@"Build access diagnostics are enabled in Debug builds.");
#else
    md::RenderDocumentBuilder builder;
    const std::string invalid(1, static_cast<char>(0xff));
    for (bool changeConfiguration : {false, true}) {
        builder.callback = [&](const std::string&) {
            if (changeConfiguration) builder.setLayoutStyle(md::MarkdownLayoutStyle());
            else builder.parse("nested");
        };
        bool rejected = false;
        try { builder.parse(invalid); }
        catch (const std::logic_error&) { rejected = true; }
        XCTAssertTrue(rejected);
        builder.callback = {};
        builder.parse("recovered");
        XCTAssertTrue(builder.parsedDocumentReady());
    }
#endif
}

- (void)testBuilderRejectsOverlappingOperationsButAllowsIndependentBuilders {
#ifdef NDEBUG
    XCTSkip(@"Build access diagnostics are enabled in Debug builds.");
#else
    md::RenderDocumentBuilder builder;
    std::mutex mutex;
    std::condition_variable condition;
    bool entered = false, released = false;
    std::exception_ptr workerError;
    builder.callback = [&](const std::string&) {
        std::unique_lock<std::mutex> lock(mutex);
        entered = true;
        condition.notify_one();
        condition.wait(lock, [&] { return released; });
    };
    std::thread worker([&] {
        try { builder.parse(std::string(1, static_cast<char>(0xff))); }
        catch (...) { workerError = std::current_exception(); }
    });
    bool running = false;
    {
        std::unique_lock<std::mutex> lock(mutex);
        running = condition.wait_for(lock, std::chrono::seconds(5), [&] { return entered; });
    }
    XCTAssertTrue(running);
    if (running) {
        int rejected = 0;
        try { builder.parse("concurrent"); } catch (const std::logic_error&) { ++rejected; }
        try { builder.buildParsed(); } catch (const std::logic_error&) { ++rejected; }
        try { builder.setLayoutStyle(md::MarkdownLayoutStyle()); } catch (const std::logic_error&) { ++rejected; }
        XCTAssertEqual(rejected, 3);
        md::RenderDocumentBuilder independent;
        independent.parse("independent");
        XCTAssertTrue(independent.parsedDocumentReady());
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        released = true;
    }
    condition.notify_one();
    worker.join();
    XCTAssertTrue(workerError == nullptr);
    builder.callback = {};
    builder.parse("after join");
    XCTAssertTrue(builder.parsedDocumentReady());
#endif
}

- (void)testBuildContextRejectsReentrantPrepareAndCommitAndRecoversAfterException {
#ifdef NDEBUG
    XCTSkip(@"Build access diagnostics are enabled in Debug builds.");
#else
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    const auto runtime = createIOSParagraphRuntime("System", 14);
    md::StreamRenderSession session;
    md::StreamDocumentBuildContext* active = nullptr;
    int rejected = 0;
    md::StreamDocumentBuildContext context(builder, runtime, {}, [&](const std::string&, const std::string&) {
        try { active->prepare("nested", session.revision(), session); }
        catch (const std::logic_error&) { ++rejected; }
        md::StreamPreparedDocument empty;
        try { active->commit(empty); }
        catch (const std::logic_error&) { ++rejected; }
        throw std::runtime_error("callback failure");
    });
    active = &context;
    const auto invalid = session.append(std::string(1, static_cast<char>(0xff)));
    bool failed = false;
    try { context.prepare(session.content(), invalid.revision(), session); }
    catch (const std::runtime_error&) { failed = true; }
    XCTAssertTrue(failed);
    XCTAssertEqual(rejected, 2);
    const auto request = session.replace("recovered");
    auto prepared = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(prepared.document != nullptr);
    context.commit(prepared);
    XCTAssertFalse(prepared.reusableBaseline);
#endif
}

- (void)testStreamDocumentSnapshotFindsStablePrefixAndMutableTail {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const std::string first = "# Heading\n\nStable paragraph.\n\nTail";
    builder.parse(first);
    const md::StreamDocumentSnapshot firstSnapshot = md::StreamDocumentSnapshot::capture(first, builder.parsedRootNode());
    const std::string second = first + " continues.";
    builder.parse(second);
    const md::StreamDocumentSnapshot secondSnapshot = md::StreamDocumentSnapshot::capture(second, builder.parsedRootNode());
    const md::StreamDocumentDifference difference = secondSnapshot.differenceFrom(firstSnapshot);
    XCTAssertEqual(firstSnapshot.blocks().size(), static_cast<size_t>(3));
    XCTAssertEqual(secondSnapshot.blocks().size(), static_cast<size_t>(3));
    XCTAssertEqual(difference.unchangedPrefixBlockCount, static_cast<size_t>(2));
    XCTAssertEqual(difference.firstChangedBlockIndex(), static_cast<size_t>(2));
}

- (void)testStreamFingerprintsDistinguishAttributeBoundariesAndSourceSemantics {
    auto root = std::make_shared<md::SyntaxNode>("doc");
    auto child = std::make_shared<md::SyntaxNode>("p", std::map<std::string, std::string>{{"a", "bc"}});
    child->setSourceRange({0, 1});
    auto leaf = std::make_shared<md::TextSyntaxNode>("x", std::map<std::string, std::string>{});
    leaf->setSourceRange({0, 1});
    child->addChild(leaf);
    root->addChild(child);
    root->finalizeSubtreeIdentity();
    const auto original = md::StreamDocumentSnapshot::capture("x", root);
    for (int change = 0; change < 3; ++change) {
        auto copy = root->clone();
        auto changed = copy->mChildren.front();
        if (change == 0) changed->mAttributes = {{"ab", "c"}};
        if (change == 1) changed->mChildren.front()->setTextSourceIsAtomic(true);
        if (change == 2) changed->mChildren.front()->setStableNodeId("different-child-identity");
        const auto snapshot = md::StreamDocumentSnapshot::capture("x", copy);
        XCTAssertNotEqual(snapshot.blocks().front().digest, original.blocks().front().digest);
        XCTAssertEqual(snapshot.differenceFrom(original).unchangedPrefixBlockCount, size_t(0));
    }
}

- (void)testStreamPrefixSourceDigestReuseStillChecksASTStructure {
    md::RenderDocumentBuilder builder;
    const std::string source = "# Stable\n\nA stable paragraph.\n\nTail";
    builder.parse(source);
    const auto baseline = md::StreamDocumentSnapshot::capture(source, builder.parsedRootNode());
    const std::string appended = source + " grows";
    builder.parse(appended);
    const auto root = builder.parsedRootNode();
    const auto full = md::StreamDocumentSnapshot::capture(appended, root);
    const auto reused = md::StreamDocumentSnapshot::capture(appended, root, &baseline, 2);
    XCTAssertEqual(reused.blocks().size(), full.blocks().size());
    XCTAssertEqual(reused.nodeCount(), full.nodeCount());
    XCTAssertTrue(reused.differenceFrom(full).unchanged());
    for (size_t index = 0; index < full.blocks().size(); ++index) {
        XCTAssertEqual(reused.blocks()[index].sourceDigest, full.blocks()[index].sourceDigest);
    }

    const auto changed = root->clone();
    changed->mChildren.front()->mAttributes["changed"] = "semantic state";
    const auto changedSnapshot = md::StreamDocumentSnapshot::capture(appended, changed, &baseline, 2);
    XCTAssertEqual(changedSnapshot.blocks().front().sourceDigest, baseline.blocks().front().sourceDigest);
    XCTAssertNotEqual(changedSnapshot.blocks().front().digest, baseline.blocks().front().digest);
    XCTAssertEqual(changedSnapshot.differenceFrom(baseline).unchangedPrefixBlockCount, size_t(0));

    changed->mChildren.front()->setSourceRange({1, 4});
    const auto shifted = md::StreamDocumentSnapshot::capture(appended, changed, &baseline, 2);
    const auto shiftedFull = md::StreamDocumentSnapshot::capture(appended, changed);
    XCTAssertTrue(shifted.differenceFrom(shiftedFull).unchanged());
}

- (void)testStreamSnapshotCountsNodesDuringFingerprintCapture {
    md::RenderDocumentBuilder builder;
    for (const std::string& source : std::vector<std::string>{"", "# Heading\n\n**Bold** and [link](https://example.com).", "- outer\n  - nested", "| A | B |\n| --- | --- |\n| x | y |", "```cpp\nint x = 1;\n```"}) {
        builder.parse(source);
        const auto root = builder.parsedRootNode();
        XCTAssertTrue(root != nullptr);
        if (!root) continue;
        const auto snapshot = md::StreamDocumentSnapshot::capture(source, root);
        XCTAssertEqual(snapshot.nodeCount(), root->subtreeNodeCount());
        XCTAssertEqual(snapshot.nodeCount() > builder.parserLimits().maxNodeCount, root->subtreeNodeCount() > builder.parserLimits().maxNodeCount);
        auto copy = snapshot;
        XCTAssertEqual(copy.nodeCount(), snapshot.nodeCount());
    }
    XCTAssertEqual(md::StreamDocumentSnapshot::capture("", {}).nodeCount(), size_t(0));
}

- (void)testIncrementalIdentityKeepsStableDescendantsWithoutRevisitingThem {
    class CountingNode final : public md::SyntaxNode {
    public:
        CountingNode(const std::string& name, int& visits) : md::SyntaxNode(name), visits_(visits) {}
        md::NodeCode getNodeCode() override { ++visits_; return md::NodeCode::Base; }
    private:
        int& visits_;
    };
    int stableVisits = 0, tailVisits = 0;
    auto root = std::make_shared<md::SyntaxNode>("doc");
    auto stable = std::make_shared<CountingNode>("stable", stableVisits);
    auto nested = std::make_shared<CountingNode>("nested", stableVisits);
    nested->setSourceRange({0, 6});
    stable->addChild(nested);
    root->addChild(stable);
    root->finalizeSubtreeIdentity();
    const auto stableId = stable->stableNodeId();
    const auto nestedId = nested->stableNodeId();
    stableVisits = 0;
    auto tail = std::make_shared<CountingNode>("tail", tailVisits);
    tail->setSourceRange({8, 16});
    root->addChild(tail);
    root->finalizeSubtreeIdentity("0", 1);
    XCTAssertEqual(stableVisits, 0);
    XCTAssertGreaterThan(tailVisits, 0);
    XCTAssertEqual(stable->stableNodeId(), stableId);
    XCTAssertEqual(nested->stableNodeId(), nestedId);
    XCTAssertEqual(stable->getParent().lock().get(), root.get());
    XCTAssertEqual(root->getSourceRange().start, 0);
    XCTAssertEqual(root->getSourceRange().end, 16);
    const auto rootId = root->stableNodeId();
    const auto tailId = tail->stableNodeId();
    root->finalizeSubtreeIdentity();
    XCTAssertEqual(root->stableNodeId(), rootId);
    XCTAssertEqual(tail->stableNodeId(), tailId);
    XCTAssertEqual(nested->stableNodeId(), nestedId);
}

- (void)testStreamMarkdownDocumentReusesStableAstAndParsesOnlyMutableTail {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument streamDocument;
    const std::string firstSource = "# Heading\n\nStable paragraph.\n\nMutable tail";
    const md::StreamParsedDocument first = streamDocument.prepare(firstSource, builder);
    XCTAssertTrue(first.ready());
    XCTAssertEqual(first.profile.mode, md::StreamParseMode::Full);
    XCTAssertEqual(first.profile.parsedBytes, firstSource.size());
    XCTAssertEqual(first.root->mChildren.size(), static_cast<size_t>(3));
    streamDocument.commit(first);

    const std::shared_ptr<md::SyntaxNode> heading = first.root->mChildren[0];
    const std::shared_ptr<md::SyntaxNode> stableParagraph = first.root->mChildren[1];
    const std::string secondSource = firstSource + " grows";
    const md::StreamParsedDocument second = streamDocument.prepare(secondSource, builder);
    XCTAssertTrue(second.ready());
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(second.profile.reusedAstBlockCount, static_cast<size_t>(2));
    XCTAssertLessThan(second.profile.parsedBytes, second.profile.inputBytes);
    XCTAssertNotEqual(second.root->mChildren[0].get(), heading.get());
    XCTAssertNotEqual(second.root->mChildren[1].get(), stableParagraph.get());
    XCTAssertTrue(second.root->mChildren[0]->stableNodeId() == heading->stableNodeId());
    XCTAssertTrue(second.root->mChildren[1]->stableNodeId() == stableParagraph->stableNodeId());
    XCTAssertTrue(heading->getParent().lock() == first.root);
    XCTAssertTrue(stableParagraph->getParent().lock() == first.root);
    XCTAssertTrue(second.root->mChildren[0]->getParent().lock() == second.root);
    XCTAssertNotEqual(second.root->mChildren[2].get(), first.root->mChildren[2].get());
    XCTAssertEqual(second.root->mChildren[2]->getSourceRange().end, static_cast<int>(secondSource.size()));
}

- (void)testStreamingTableBuildAcceptsIncompleteAndMultilingualIntermediateStates {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument streamDocument;
    std::string content;
    const std::vector<std::string> chunks = {"# Streaming table\n\nStable introduction before the mutable table.\n\n",
        "| Name | Status | Notes |\n",
        "| :--- | :---: | ---: |\n",
        "| **Alpha** | active | 中文、emoji 😀 and escaped A \\| B |\n",
        "| [Beta](https://example.com) | pend",
        "ing | العربية مرحبا |\n",
        "| Gamma | done | `inline code` and ~~removed~~ |\n"};

    for (size_t index = 0; index < chunks.size(); ++index) {
        content += chunks[index];
        const md::StreamParsedDocument document = streamDocument.prepare(content, builder);
        XCTAssertTrue(document.ready(), @"stream revision %lu was not parseable", (unsigned long)index);
        if (!document.ready()) continue;
        const std::shared_ptr<md::SpecNode> element = document.root->buildSpecNode();
        const std::unique_ptr<md::RenderNode> renderObject = element ? element->buildRenderNode() : nullptr;
        XCTAssertTrue(renderObject != nullptr, @"stream revision %lu did not build a RenderNode", (unsigned long)index);

        const std::shared_ptr<md::SyntaxNode> table = firstNodeNamed(document.root, "table");
        if (index == 2) {
            XCTAssertNotEqual(table, nullptr);
            if (table) XCTAssertEqual(table->mChildren.size(), static_cast<size_t>(1));
            XCTAssertEqual(document.profile.mode, md::StreamParseMode::Incremental);
            XCTAssertGreaterThan(document.profile.reusedAstBlockCount, static_cast<size_t>(0));
        }
        streamDocument.commit(document);
    }

    const std::shared_ptr<md::SyntaxNode> table = firstNodeNamed(builder.parsedRootNode(), "table");
    XCTAssertNotEqual(table, nullptr);
    if (!table) return;
    XCTAssertEqual(table->mChildren.size(), static_cast<size_t>(2));
    XCTAssertEqual(nodesNamed(table, "th").size(), static_cast<size_t>(3));
    XCTAssertEqual(nodesNamed(table, "tr").size(), static_cast<size_t>(4));
    XCTAssertEqual(nodesNamed(table, "td").size(), static_cast<size_t>(9));
}

- (void)testGrowingTableKeepsBlockContainerIdentityStable {
    const std::shared_ptr<md::RenderDocument> headerOnly = buildIOSSelectionDocument("| Name | Value |\n| --- | --- |\n", 240.0, 14.0);
    const std::shared_ptr<md::RenderDocument> withBody = buildIOSSelectionDocument("| Name | Value |\n| --- | --- |\n| Alpha | 1 |\n| Beta | 2 |\n", 240.0, 14.0);
    XCTAssertTrue(headerOnly && withBody);
    if (!headerOnly || !withBody) return;

    const auto firstBlockContainers = headerOnly->getBlockContainerRenderPlanSplit();
    const auto secondBlockContainers = withBody->getBlockContainerRenderPlanSplit();
    XCTAssertTrue(firstBlockContainers && secondBlockContainers);
    if (!firstBlockContainers || !secondBlockContainers) return;
    XCTAssertEqual(firstBlockContainers->containers.size(), static_cast<size_t>(1));
    XCTAssertEqual(secondBlockContainers->containers.size(), static_cast<size_t>(1));
    if (firstBlockContainers->containers.empty() || secondBlockContainers->containers.empty()) return;
    XCTAssertEqual(firstBlockContainers->containers.front().spec.identifier, secondBlockContainers->containers.front().spec.identifier);
}

- (void)testMixedDirectionBlocksResolveDirectionIndependently {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    param->align = md::Align::Natural;
    param->enableRTL = false;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.parse("> العربية تختبر اتجاه النص من اليمين إلى اليسار。\n\n- 中文列表保持从左到右\n- English list stays left to right\n");

    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree && tree->layoutRoot());
    if (!tree || !tree->layoutRoot()) return;

    const md::QuoteRenderNode *quote = nullptr;
    const md::ListRenderNode *list = nullptr;
    std::function<void(const md::RenderNode&)> collect = [&](const md::RenderNode& object) {
        if (object.kind() == md::RenderNodeKind::Quote) quote = static_cast<const md::QuoteRenderNode *>(&object);
        if (object.kind() == md::RenderNodeKind::List) list = static_cast<const md::ListRenderNode *>(&object);
        for (const auto& child : object.children()) if (child) collect(*child);
    };
    collect(*tree->layoutRoot());

    XCTAssertTrue(quote && quote->isRightToLeft());
    XCTAssertTrue(list && !list->isRightToLeft());
}

- (void)testStreamMarkdownDocumentFallsBackForCrossBlockReferenceDefinitions {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument streamDocument;
    const md::StreamParsedDocument first = streamDocument.prepare("[Markline][engine]\n\nTail", builder);
    XCTAssertTrue(first.ready());
    streamDocument.commit(first);

    const std::string resolved = "[Markline][engine]\n\nTail\n\n[engine]: https://example.com";
    const md::StreamParsedDocument second = streamDocument.prepare(resolved, builder);
    XCTAssertTrue(second.ready());
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::FullFallback);
    XCTAssertEqual(second.profile.fallbackReason, std::string("cross-block-reference-definition"));
    XCTAssertEqual(second.profile.parsedBytes, resolved.size());
}

- (void)testStreamDefinitionsInsideContainersInvalidateEarlierReferences {
    for (const std::string& definition : {std::string("> [id]: /target\n>\n> Definition note\n"), std::string("- [id]: /target\n\n  Definition note\n")}) {
        auto param = std::make_shared<md::MLBuildParam>();
        md::RenderDocumentBuilder builder(param);
        md::StreamMarkdownDocument stream;
        const std::string initial = "[go][id]\n\nTail";
        auto first = stream.prepare(initial, builder);
        XCTAssertTrue(stream.commit(first));
        const std::string source = initial + "\n\n" + definition;
        auto next = stream.prepare(source, builder);
        XCTAssertTrue(next.ready());
        XCTAssertEqual(next.profile.mode, md::StreamParseMode::FullFallback);
        md::RenderDocumentBuilder full(param);
        full.parse(source);
        const auto expected = md::StreamDocumentSnapshot::capture(source, full.parsedRootNode());
        XCTAssertEqual(next.snapshot.differenceFrom(expected).unchangedPrefixBlockCount, expected.blocks().size());
    }
}

- (void)testStreamTailPreservesCRLFAndBareCRBoundaries {
    for (const std::string& newline : {std::string("\n"), std::string("\r\n"), std::string("\r")}) {
        auto param = std::make_shared<md::MLBuildParam>();
        md::RenderDocumentBuilder builder(param);
        md::StreamMarkdownDocument stream;
        const std::string initial = "A" + newline + newline + "B";
        auto first = stream.prepare(initial, builder);
        XCTAssertTrue(stream.commit(first));
        auto next = stream.prepare(initial + "x", builder);
        XCTAssertTrue(next.ready());
        XCTAssertEqual(next.root->mChildren.size(), size_t(2));
        if (next.root->mChildren.size() != 2) continue;
        XCTAssertEqual(next.root->mChildren.front()->getRawContent(), std::string("A"));
        XCTAssertEqual(next.root->mChildren.back()->getRawContent(), std::string("Bx"));
    }
}

- (void)testStreamGrowingPlainTailPublishesWithoutMutatingPreviousSnapshot {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320; param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    configureIOSBuilder(*builder, param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System",16));
    md::StreamRenderSession session;
    const std::string initial = "Visible.\n\nPending";
    auto request = session.append(initial);
    auto first = context.prepare(initial, request.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    if (!first.document) return;
    const auto retainedPlan = first.document->renderPlan();
    XCTAssertFalse(first.document->findText("Pending").empty());
    XCTAssertTrue(context.commit(first));
    request = session.append(" grows");
    auto next = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(next.document != nullptr);
    if (!next.document) return;
    XCTAssertNotEqual(next.document->renderPlan(), retainedPlan);
    XCTAssertFalse(next.document->findText("Pending grows").empty());
    XCTAssertTrue(first.document->findText("grows").empty());
    XCTAssertEqual(first.document->getSourceContent(), initial);
    XCTAssertEqual(first.document->renderPlan(), retainedPlan);
    md::RenderDocumentBuilder fullBuilder(param);
    configureIOSBuilder(fullBuilder, param);
    const auto full = fullBuilder.build(initial + " grows");
    XCTAssertNoThrow(requireSameDocument(next.document, full));
}

- (void)testStreamUnchangedVisiblePrefixSharesAnImmutablePublication {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320;
    param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    configureIOSBuilder(*builder, param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;
    const std::string initial = "Visible.\n\n[Pending](https://example.com";
    auto request = session.append(initial);
    auto first = context.prepare(initial, request.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    if (!first.document) return;
    const auto retainedPlan = first.document->renderPlan();
    XCTAssertEqual(first.document->getRawContent(), std::string("Visible."));
    XCTAssertTrue(context.commit(first));
    request = session.append("/path");
    auto next = context.prepare(initial + "/path", request.revision(), session);
    XCTAssertTrue(next.document != nullptr);
    if (!next.document) return;
    XCTAssertNotEqual(first.document, next.document);
    XCTAssertEqual(first.document->renderPlan(), next.document->renderPlan());
    XCTAssertEqual(first.document->getSourceContent(), initial);
    XCTAssertEqual(next.document->getSourceContent(), initial + "/path");
    XCTAssertEqual(next.document->findText("Pending").size(), size_t(0));
    XCTAssertEqual(first.document->renderPlan(), retainedPlan);
    XCTAssertEqual(first.document->getRawContent(), std::string("Visible."));
    XCTAssertTrue(context.commit(next));
    request = session.finish();
    auto final = context.prepare(initial + "/path", request.revision(), session);
    XCTAssertTrue(final.document != nullptr);
    if (final.document) {
        XCTAssertFalse(final.document->findText("Pending").empty());
        md::RenderDocumentBuilder fullBuilder(param);
        configureIOSBuilder(fullBuilder, param);
        const auto full = fullBuilder.build(initial + "/path");
        XCTAssertNoThrow(requireSameDocument(final.document, full));
    }
}

- (void)testStreamMarkdownDocumentPreservesTopLevelBlockSyntaxAtTailBoundary {
    struct SyntaxCase final {
        std::string source;
        std::string expectedNodeName;
    };
    const std::vector<SyntaxCase> cases = {{"Stable paragraph.\n\n# Heading", "h1"},
        {"Stable paragraph.\n\n> Quote", "ref"},
        {"Stable paragraph.\n\n- List item", "ul"}};
    for (const SyntaxCase& syntaxCase : cases) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 320.0;
        param->fontSize = 16.0;
        md::RenderDocumentBuilder builder(param);
        configureIOSBuilder(builder, param);
        md::StreamMarkdownDocument streamDocument;
        const md::StreamParsedDocument first = streamDocument.prepare(syntaxCase.source, builder);
        XCTAssertTrue(first.ready());
        streamDocument.commit(first);

        const std::string appended = syntaxCase.source + "\n\nTrailing paragraph.";
        const md::StreamParsedDocument second = streamDocument.prepare(appended, builder);
        XCTAssertTrue(second.ready());
        XCTAssertEqual(second.profile.mode, md::StreamParseMode::Incremental);
        XCTAssertEqual(second.profile.reusedAstBlockCount, static_cast<size_t>(1));
        XCTAssertEqual(second.root->mChildren.size(), static_cast<size_t>(3));
        if (second.root->mChildren.size() >= 2) XCTAssertEqual(second.root->mChildren[1]->getName(), syntaxCase.expectedNodeName);
    }
}

- (void)testStreamTaskListRangesRemainInsidePublishedContent {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument streamDocument;
    const std::string source = "# Stable heading\n\nStable paragraph.\n\n### Tasks\n\n- [x] first completed task\n- [x] second completed task\n- [ ] growing pending task\n\n## Following block\n\nTrailing paragraph.";
    md::StreamParsedDocument finalDocument;
    for (size_t end = 12; end <= source.size(); end = std::min(source.size(), end + 12)) {
        const std::string content = source.substr(0, end);
        const md::StreamParsedDocument prepared = streamDocument.prepare(content, builder);
        XCTAssertTrue(prepared.ready());
        if (!prepared.ready()) break;
        streamDocument.commit(prepared);
        finalDocument = prepared;
        if (end == source.size()) break;
    }
    XCTAssertTrue(finalDocument.ready());
    XCTAssertNotEqual(finalDocument.profile.mode, md::StreamParseMode::FullFallback);
    for (const auto& child : finalDocument.root->mChildren) {
        const md::SourceRange range = child->getSourceRange();
        XCTAssertTrue(range.isValid());
        XCTAssertLessThanOrEqual(static_cast<size_t>(range.end), source.size(), @"%s range %d:%d exceeds %zu bytes", child->getName().c_str(), range.start, range.end, source.size());
    }
}

- (void)testStreamingDemoSourceUsesSafeFallbackAndMatchesFullParse {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 370.0;
    param->fontSize = 16.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    auto streamDocument = std::make_shared<md::StreamMarkdownDocument>();
    NSString *source = [[[MLPerformanceViewController alloc] init] streamingSource];
    NSMutableString *content = [NSMutableString string];
    __block NSMutableString *chunk = [NSMutableString string];
    __block md::StreamParsedDocument finalDocument;
    __block NSUInteger incrementalRevisions = 0;
    [source enumerateSubstringsInRange:NSMakeRange(0, source.length) options:NSStringEnumerationByComposedCharacterSequences usingBlock:^(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
        (void)substringRange;
        (void)enclosingRange;
        (void)stop;
        [chunk appendString:substring];
        if (chunk.length < 12) return;
        [content appendString:chunk];
        [chunk setString:@""];
        const std::string bytes = content.UTF8String;
        const md::StreamParsedDocument prepared = streamDocument->prepare(bytes, *builder);
        XCTAssertTrue(prepared.ready());
        if (!prepared.ready()) return;
        if (prepared.profile.mode == md::StreamParseMode::Incremental) ++incrementalRevisions;
        if (prepared.profile.mode == md::StreamParseMode::FullFallback) {
            XCTAssertFalse(prepared.profile.fallbackReason.empty());
            XCTAssertEqual(prepared.profile.parsedBytes, bytes.size());
        }
        streamDocument->commit(prepared);
        finalDocument = prepared;
    }];
    if (chunk.length > 0) {
        [content appendString:chunk];
        const std::string bytes = content.UTF8String;
        finalDocument = streamDocument->prepare(bytes, *builder);
        if (finalDocument.ready()) streamDocument->commit(finalDocument);
    }
    XCTAssertTrue(finalDocument.ready());
    XCTAssertGreaterThan(incrementalRevisions, NSUInteger(0));
    if (!finalDocument.ready()) return;
    if (finalDocument.profile.mode == md::StreamParseMode::FullFallback) {
        XCTAssertEqual(finalDocument.profile.fallbackReason, std::string("cross-block-math-delimiter"));
        XCTAssertEqual(finalDocument.profile.parsedBytes, finalDocument.content.size());
    }
    md::RenderDocumentBuilder fullBuilder(param);
    fullBuilder.parse(finalDocument.content);
    const auto fullRoot = fullBuilder.parsedRootNode();
    XCTAssertTrue(fullRoot != nullptr);
    if (!fullRoot) return;
    const auto fullSnapshot = md::StreamDocumentSnapshot::capture(finalDocument.content, fullRoot);
    XCTAssertTrue(finalDocument.snapshot.blocks() == fullSnapshot.blocks());
    XCTAssertEqual(finalDocument.snapshot.nodeCount(), fullSnapshot.nodeCount());
    XCTAssertEqual(finalDocument.root->getRawContent(), fullRoot->getRawContent());
    for (const auto& child : finalDocument.root->mChildren) {
        const md::SourceRange range = child->getSourceRange();
        XCTAssertTrue(range.isValid(), @"%s has no range", child->getName().c_str());
        if (range.isValid()) XCTAssertLessThanOrEqual(static_cast<size_t>(range.end), static_cast<size_t>([source lengthOfBytesUsingEncoding:NSUTF8StringEncoding]), @"%s range %d:%d exceeds source", child->getName().c_str(), range.start, range.end);
    }
}

- (void)testStreamPresentationPublishesCodeTailAndKeepsCompleteTableRows {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"Before **nested *text", "Before **nested *text"},
        {"Before **nested *text***.\n", "Before **nested *text***.\n"},
        {"Before **nested *text***.\n\n", "Before **nested *text***.\n\n"},
        {"Paragraph\nwith another line\n", "Paragraph\nwith another line\n"},
        {"Paragraph\n---", "Paragraph\n---"},
        {"Paragraph\n---\n", "Paragraph\n---\n"},
        {"# Heading &am", "# Heading &am"},
        {"# Heading &amp; `code`\n", "# Heading &amp; `code`\n"},
        {"# Stable\n\nBefore ![photo](https://example.com/a", "# Stable\n\n"},
        {"# Stable\n\nBefore ![photo](https://example.com/a(b).png \"caption )\")\n\n", "# Stable\n\nBefore ![photo](https://example.com/a(b).png \"caption )\")\n\n"},
        {"- [", ""},
        {"- [x] Done\n- [", "- [x] Done\n"},
        {"| A | B |\n| --- | ---", ""},
        {"| A | B |\n| --- | --- |\n| unfinished", "| A | B |\n| --- | --- |\n"},
        {"# Stable\n\n| A | B |\n| --- | --- |\n| [name](https://", "# Stable\n\n| A | B |\n| --- | --- |\n"},
        {"```cpp", ""},
        {"```cpp\nint a;\nint b", "```cpp\nint a;\nint b"},
        {"```cpp\nint a;\n``", "```cpp\nint a;\n"},
        {"```md\n![photo](https://example.com/a\n", "```md\n![photo](https://example.com/a\n"},
        {"    ![photo](https://example.com/a\n", "    ![photo](https://example.com/a\n"},
        {"Before \\!\\[photo\\](https://example.com/a\n\n", "Before \\!\\[photo\\](https://example.com/a\n\n"},
        {"`![photo](https://example.com/a`\n\n", "`![photo](https://example.com/a`\n\n"},
        {"> Before <sup>2</sup> and ~~deleted~~\n\n", "> Before <sup>2</sup> and ~~deleted~~\n\n"},
        {"# Stable\r\n\r\nPartial &am", "# Stable\r\n\r\nPartial &am"},
        {"# Stable\r\n\r\nComplete.\r\n\r\n", "# Stable\r\n\r\nComplete.\r\n\r\n"}
    };
    for (const auto& item : cases) {
        md::MarkdownParser parser;
        parser.parse(item.first);
        const auto boundary = md::StreamPresentation::analyze(item.first, parser.rootNode());
        XCTAssertEqual(item.first.substr(0, boundary.sourceEnd), item.second, @"%s", item.first.c_str());
        XCTAssertEqual(boundary.pending(), item.second.size() < item.first.size());
    }
}

- (void)testStreamPresentationKeepsOriginalASTAndSourceOffsets {
    const std::string source = "正文 &amp; prefix\n\n![photo](https://example.com/a";
    md::MarkdownParser parser;
    parser.parse(source);
    const auto root = parser.rootNode();
    const std::string originalText = root->getRawContent();
    const size_t pending = md::StreamPresentation::analyze(source, root).sourceEnd;
    XCTAssertEqual(pending, source.find("!["));
    const auto prefix = md::StreamPresentation::prefixRoot(root, pending, nullptr, source);
    XCTAssertTrue(prefix != nullptr);
    if (prefix) {
        XCTAssertEqual(prefix->getRawContent(), std::string("正文 & prefix"));
        XCTAssertEqual(prefix->getSourceRange().end, static_cast<int>(pending));
    }
    XCTAssertEqual(root->getRawContent(), originalText);
    XCTAssertEqual(root->getSourceRange().end, static_cast<int>(source.size()));
}

- (void)testStreamPresentationReferencesDoNotBlockFollowingContent {
    const std::vector<std::string> cases = {
        "# Stable\n\n[label]\n\nAfter.\n\n",
        "# Stable\n\n[label]\n\n[label]: https://example.com\n",
        "# Stable\n\n![photo][image]\n\n[image]: https://example.com/a.png\n",
        "# Stable\n\n[**bold** label][target]\n\n[target]: https://example.com\n"
    };
    for (const auto& source : cases) {
        md::MarkdownParser parser;
        parser.parse(source);
        const auto boundary = md::StreamPresentation::analyze(source, parser.rootNode());
        XCTAssertFalse(boundary.pending());
        XCTAssertEqual(boundary.sourceEnd, source.size());
    }
}

- (void)testStreamPresentationBoundarySurvivesEveryByteSplit {
    const std::string source = "# Header\n\n正文 &amp; **bold *nested*** [link](https://example.com).\n\nSetext\n---\n\n- [x] task\n- [ ] next\n\n| A | B |\n| --- | --- |\n| `a` | **b** |\n\n```cpp\n// ![literal](url)\nint value = 42;\n```\n\n> quote H<sub>2</sub>O and 😀.\n\n";
    for (size_t end = 1; end <= source.size(); ++end) {
        const auto partial = source.substr(0, end);
        md::MarkdownParser parser;
        parser.parse(partial);
        const auto boundary = md::StreamPresentation::analyze(partial, parser.rootNode());
        XCTAssertLessThanOrEqual(boundary.sourceEnd, partial.size());
        if (boundary.pending()) {
            XCTAssertTrue(boundary.sourceEnd == 0 || partial[boundary.sourceEnd - 1] == '\n' || partial[boundary.sourceEnd - 1] == '\r');
        }
        const auto prefix = md::StreamPresentation::prefixRoot(parser.rootNode(), boundary.sourceEnd, nullptr, partial);
        if (!prefix) continue; // Synthetic parser ranges intentionally use the normal-parser fallback.
        const std::function<void(const std::shared_ptr<md::SyntaxNode>&)> inspect = [&](const std::shared_ptr<md::SyntaxNode>& node) {
            if (!node) return;
            const auto range = node->getSourceRange();
            if (range.isValid()) XCTAssertLessThanOrEqual(static_cast<size_t>(range.end), boundary.sourceEnd);
            for (const auto& child : node->mChildren) inspect(child);
        };
        inspect(prefix);
    }
}

- (void)testStreamPresentationFinishMatchesFullBuildAcrossChunkSizesAndReuseModes {
    const std::vector<std::string> cases = {
        "# Header\n\n**bold *nested*** ~~strike~~ [link](https://example.com) &amp; `code`.\n\nTitle\n---\n\n- [x] task\n- [ ] next\n\n| A | B |\n| --- | --- |\n| 1 | 2 |\n\n```cpp\nint a = 1;\n```\n\n> quote H<sub>2</sub>O.\n\n[future]\n\n[future]: https://example.com\n\nTail ![unfinished](https://example.com/a",
        "# Header\n\nLiteral **unclosed and `unclosed &am <sup",
        "# Header\n\n正文 😀 &amp; \\*literal\\* and `![not image](url)`\n\n"
    };
    for (bool reuse : {false, true}) for (size_t chunkSize : {size_t(7), size_t(31)}) for (const auto& source : cases) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 320;
        param->fontSize = 16;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        std::string failure;
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), {}, [&](const std::string&, const std::string& message) { failure = message; }, reuse);
        md::StreamRenderSession session;
        for (size_t offset = 0; offset < source.size();) {
            size_t end = std::min(source.size(), offset + chunkSize);
            while (end < source.size() && (static_cast<unsigned char>(source[end]) & 0xC0) == 0x80) ++end;
            const auto request = session.append(source.substr(offset, end - offset));
            auto prepared = context.prepare(session.content(), request.revision(), session);
            XCTAssertTrue(prepared.document != nullptr, @"chunk %zu reuse %d offset %zu: %s", chunkSize, reuse, offset, failure.c_str());
            if (!prepared.document) break;
            XCTAssertEqual(prepared.document->getSourceContent(), session.content());
            XCTAssertTrue(prepared.document->renderPlan()->validate().ready());
            context.commit(prepared);
            offset = end;
        }
        const auto request = session.finish();
        const auto final = context.prepare(source, request.revision(), session);
        md::RenderDocumentBuilder fullBuilder(param);
        fullBuilder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
        const auto full = fullBuilder.build(source);
        XCTAssertTrue(final.document && full);
        if (!final.document || !full) continue;
        XCTAssertFalse(final.presentation.pending());
        XCTAssertEqual(final.document->getPresentationSourceEnd(), int64_t(-1));
        XCTAssertEqual(final.document->getSourceContent(), full->getSourceContent());
        XCTAssertEqual(final.document->getRawContent(), full->getRawContent());
        XCTAssertTrue(sameDocumentPaint(*final.document->renderPlan(), *full->renderPlan()));
    }
}

- (void)testStreamPresentationRebuildKeepsPendingTextOutOfSearchAndSelection {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime());
    md::StreamRenderSession session;
    const std::string source = "# Visible\n\nPending ![image](https://example.com/a";
    const auto request = session.append(source);
    auto prepared = context.prepare(source, request.revision(), session);
    XCTAssertTrue(prepared.document != nullptr);
    if (!prepared.document) return;
    const auto end = prepared.document->getPresentationSourceEnd();
    XCTAssertGreaterThanOrEqual(end, int64_t(0));
    const auto original = prepared.document->publicationSnapshot();
    auto nextParam = std::make_shared<md::MLBuildParam>(*param);
    nextParam->maxWidth = 220;
    md::RenderDocumentBuilder rebuilt(nextParam);
    rebuilt.setParagraphLayoutRuntime(createIOSParagraphRuntime());
    const auto next = rebuilt.build(source, static_cast<size_t>(end));
    XCTAssertTrue(next != nullptr);
    if (!next) return;
    XCTAssertEqual(next->getSourceContent(), source);
    XCTAssertEqual(next->getPresentationSourceEnd(), end);
    XCTAssertEqual(next->getRawContent(), prepared.document->getRawContent());
    XCTAssertTrue(next->findText("Pending").empty());
    XCTAssertTrue(next->findText("https://").empty());
    const auto selection = next->createSelectAllEvent();
    XCTAssertTrue(selection != nullptr);
    if (selection) XCTAssertTrue(selection->selectedText().find("Pending") == std::string::npos);
    XCTAssertEqual(prepared.document->publicationSnapshot(), original);
}

- (void)testStreamImageDoesNotPublishURLPrefixesAndRevealsCompletedImage {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320;
    param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;
    std::string source = "Stable paragraph.\n\nBefore ";
    auto request = session.append(source);
    auto initial = context.prepare(source, request.revision(), session);
    XCTAssertTrue(initial.document != nullptr);
    if (!initial.document) return;
    XCTAssertTrue(context.commit(initial));
    const std::string image = "![photo](https://example.com/a(b).png \"caption\")\n\n";
    for (size_t index = 0; index < image.size(); ++index) {
        source.push_back(image[index]);
        request = session.append(image.substr(index, 1));
        auto prepared = context.prepare(source, request.revision(), session);
        XCTAssertTrue(prepared.document != nullptr, @"image byte %zu", index);
        if (!prepared.document) return;
        XCTAssertEqual(prepared.document->getSourceContent(), source);
        XCTAssertEqual(prepared.parsedDocument.content, source);
        XCTAssertTrue(prepared.document->getRawContent().find("https://") == std::string::npos);
        const bool imageParsed = prepared.parsedDocument.root->getRawContent().find("https://") == std::string::npos && index >= image.find(")\n");
        if (index > 0 && !imageParsed) {
            XCTAssertTrue(prepared.presentation.pending());
            XCTAssertTrue(prepared.document->getRawContent().find("![") == std::string::npos);
        } else if (imageParsed) {
            XCTAssertFalse(prepared.presentation.pending());
            const auto& fragments = prepared.document->getRenderTree()->queryIndex();
            XCTAssertTrue(std::any_of(fragments.begin(), fragments.end(), [](const md::FrameRenderItem& item) { return item.role == md::HitRegionRoleImage; }));
        }
        XCTAssertTrue(context.commit(prepared));
    }
}

- (void)testStreamHTMLImageDoesNotExposeAttributeURLAtAnyChunkBoundary {
    const std::vector<std::string> images = {
        "<img src=\"https://example.com/mountain.jpg\" alt=\"photo\" width=\"240\" height=\"160\" />",
        "<IMG alt='a > b'\nsrc='https://example.com/mountain.jpg' width='240' height='160'>"
    };
    for (const auto& image : images) {
        auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320; param->fontSize = 16;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        configureIOSBuilder(*builder, param);
        installIOSImageProvider(*builder);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
        md::StreamRenderSession session;
        std::string source = "# Stable\n\nBefore image.\n\n";
        for (size_t index = 0; index < image.size(); ++index) {
            const std::string chunk = index == 0 ? source + image.substr(0, 1) : image.substr(index, 1);
            source += image[index];
            const auto request = session.append(chunk);
            auto prepared = context.prepare(source, request.revision(), session);
            XCTAssertTrue(prepared.document != nullptr, @"HTML image byte %zu", index);
            if (!prepared.document) return;
            const auto raw = prepared.document->getRawContent();
            XCTAssertTrue(raw.find("https://") == std::string::npos, @"byte %zu leaked: %s", index, raw.c_str());
            XCTAssertTrue(raw.find("<img") == std::string::npos && raw.find("<IMG") == std::string::npos, @"byte %zu exposed unfinished HTML: %s", index, raw.c_str());
            XCTAssertTrue(context.commit(prepared));
        }
        const auto full = builder->build(source);
        XCTAssertTrue(full != nullptr);
        if (!full) return;
        const auto& fragments = full->getRenderTree()->queryIndex();
        XCTAssertTrue(std::any_of(fragments.begin(), fragments.end(), [](const md::FrameRenderItem& item) { return item.role == md::HitRegionRoleImage; }), @"image: %s; raw: %s", image.c_str(), full->getRawContent().c_str());
    }
}

- (void)testStreamHTMLImageProtectionPreservesLiteralTextAndFinishFallback {
    const std::vector<std::string> literal = {
        "`<img src=\"https://example.com/a\">`",
        "```html\n<img src=\"https://example.com/a\">\n",
        "\\<img src=\"https://example.com/a\">",
        "&lt;img src=\"https://example.com/a\">",
        "<image-example src=\"https://example.com/a"
    };
    for (const auto& source : literal) {
        auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime()); md::StreamRenderSession session;
        const auto request = session.append(source);
        const auto prepared = context.prepare(source, request.revision(), session);
        const auto full = builder->build(source);
        XCTAssertTrue(prepared.document && full);
        if (prepared.document && full) XCTAssertEqual(prepared.document->getRawContent(), full->getRawContent());
    }
    auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime()); md::StreamRenderSession session;
    const std::string source = "Before\n\n<img src=\"https://example.com/a";
    auto request = session.append(source);
    auto pending = context.prepare(source, request.revision(), session);
    XCTAssertTrue(pending.document && pending.presentation.pending());
    XCTAssertTrue(context.commit(pending));
    request = session.finish();
    const auto finished = context.prepare(source, request.revision(), session);
    const auto full = builder->build(source);
    XCTAssertTrue(finished.document && full);
    if (finished.document && full) XCTAssertEqual(finished.document->getRawContent(), full->getRawContent());
}

- (void)testIOSStreamPresentationParamCopyRetainsBoundaryForEngineRebuild {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 320;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *done = [self expectationWithDescription:@"stable presentation rebuild"];
    [stream appendChunk:@"# Visible\n\nPending ![image](https://example.com/a" completion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        if (!update.document) { [done fulfill]; return; }
        MarklineView *view = [[MarklineView alloc] initWithDocument:update.document];
        XCTAssertTrue([view bindDocument:update.document]);
        XCTAssertEqual(update.document.param.presentationSourceEnd, update.document.document->getPresentationSourceEnd());
        MarklineParam *next = [update.document.param copy];
        XCTAssertGreaterThanOrEqual(next.presentationSourceEnd, NSInteger(0));
        next.maxWidth = 220;
        MarklineDocument *rebuilt = [MarklineEngine buildDocumentWithParam:next];
        XCTAssertNotNil(rebuilt);
        XCTAssertEqualObjects(rebuilt.rawContent, update.document.rawContent);
        if (rebuilt) XCTAssertEqual(rebuilt.document->getPresentationSourceEnd(), update.document.document->getPresentationSourceEnd());
        XCTAssertEqual([rebuilt findText:@"Pending" caseSensitive:YES limit:10].count, NSUInteger(0));
        [done fulfill];
    }];
    [self waitForExpectations:@[done] timeout:20];
    [stream cancel];
}

- (void)testConcurrentStreamSubmissionsStillPublishFinishAndCompleteEveryRequest {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 320;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *callbacks = [self expectationWithDescription:@"all concurrent callbacks"];
    callbacks.expectedFulfillmentCount = 33;
    dispatch_apply(32, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^(size_t index) {
        [stream appendChunk:[NSString stringWithFormat:@"Part %zu\n\n", index] completion:^(MarklineStreamUpdate *) { [callbacks fulfill]; }];
    });
    NSString *expected = stream.content;
    [stream finishWithCompletion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        XCTAssertTrue(update.isFinal);
        XCTAssertEqualObjects(update.document.param.content, expected);
        [callbacks fulfill];
    }];
    [self waitForExpectations:@[callbacks] timeout:20];
    [stream cancel];
}

- (void)testFinishingStreamRestoresIncompleteImageEvenWhenSourceIsUnchanged {
    for (bool reuse : {false, true}) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 320;
        param->fontSize = 16;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), {}, {}, reuse);
        md::StreamRenderSession session;
        const std::string source = "Stable paragraph.\n\nBefore ![photo](https://example.com/a";
        auto request = session.append(source);
        auto pending = context.prepare(source, request.revision(), session);
        XCTAssertTrue(pending.document != nullptr);
        if (!pending.document) continue;
        XCTAssertTrue(pending.document->getRawContent().find("https://") == std::string::npos);
        XCTAssertTrue(context.commit(pending));
        request = session.finish();
        const auto final = context.prepare(source, request.revision(), session);
        XCTAssertTrue(final.document != nullptr);
        if (!final.document) continue;
        XCTAssertFalse(final.presentation.pending());
        XCTAssertEqual(final.document->getSourceContent(), source);
        XCTAssertTrue(final.document->getRawContent().find("https://example.com/a") != std::string::npos);
    }
}

- (void)testStreamingDemoSourceBuildsEveryIntermediateRevision {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 370.0;
    param->fontSize = 16.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    auto context = std::make_shared<md::StreamDocumentBuildContext>(builder, createIOSParagraphRuntime("System", 16));
    auto session = std::make_shared<md::StreamRenderSession>();
    NSString *source = [[[MLPerformanceViewController alloc] init] streamingSource];
    NSMutableString *content = [NSMutableString string];
    __block NSMutableString *chunk = [NSMutableString string];
    [source enumerateSubstringsInRange:NSMakeRange(0, source.length) options:NSStringEnumerationByComposedCharacterSequences usingBlock:^(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
        (void)substringRange;
        (void)enclosingRange;
        (void)stop;
        [chunk appendString:substring];
        if (chunk.length < 12) return;
        [content appendString:chunk];
        [chunk setString:@""];
        const md::StreamRenderRequest request = session->replace(content.UTF8String);
        const std::string revisionContent = session->content();
        md::StreamPreparedDocument prepared = context->prepare(revisionContent, request.revision(), *session);
        std::string failureReason;
        if (!prepared.document) {
            md::RenderDocumentBuilder diagnosticBuilder(param);
            diagnosticBuilder.callback = [&](const std::string& reason) { failureReason = reason; };
            diagnosticBuilder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
            diagnosticBuilder.parse(revisionContent);
            const std::shared_ptr<md::RenderDocument> publication = diagnosticBuilder.buildParsed();
            const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
            if (failureReason.empty()) failureReason = tree ? tree->buildRenderPlan().validate().machineReason : "missing-render-tree";
            if (tree && tree->layoutRoot()) {
                std::function<void(const md::RenderNode&)> inspect = [&](const md::RenderNode& object) {
                    if (object.kind() == md::RenderNodeKind::Paragraph) {
                        const auto& paragraph = static_cast<const md::ParagraphRenderNode&>(object);
                        const auto& transaction = paragraph.transactionResult();
                        if (paragraph.requiresTransactionLayout() && (!transaction || !transaction->ready())) {
                            failureReason += " paragraph=" + object.stableNodeId();
                            for (const auto& item : paragraph.inlineItems()) {
                                failureReason += " item='" + item.text + "'@" + std::to_string(item.sourceRange.start) + ":" + std::to_string(item.sourceRange.end);
                            }
                            if (transaction) {
                                for (const auto& issue : transaction->issues) failureReason += " issue=" + issue.message;
                            }
                        }
                    }
                    for (const auto& child : object.children()) if (child) inspect(*child);
                };
                inspect(*tree->layoutRoot());
            }
        }
        XCTAssertTrue(prepared.document != nullptr, @"revision %llu failed after %lu UTF-16 units: %s", request.revision(), (unsigned long)content.length, failureReason.c_str());
        if (prepared.document) context->commit(prepared);
    }];
}

- (void)testStreamingCodePublishesWhileOnlyIndentationHasArrived {
    for (bool wraps : {false, true}) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 370;
        param->fontSize = 16;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        md::MarkdownLayoutStyle style;
        style.wrapsCodeBlockLines = wraps;
        builder->setLayoutStyle(style);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
        md::StreamRenderSession session;
        const std::string prefix = "Stable paragraph.\n\n```cpp\nint value = 1;\n";
        for (size_t spaces = 0; spaces <= 20; ++spaces) {
            const std::string source = prefix + std::string(spaces, ' ');
            const auto request = session.replace(source);
            auto prepared = context.prepare(source, request.revision(), session);
            XCTAssertTrue(prepared.document != nullptr, @"%zu trailing spaces, wraps=%d", spaces, wraps);
            if (prepared.document) {
                XCTAssertTrue(prepared.document->renderPlan()->validate().ready());
                context.commit(prepared);
            }
        }
        const std::string completed = prefix + "    return value;\n```";
        const auto request = session.replace(completed);
        const auto prepared = context.prepare(completed, request.revision(), session);
        XCTAssertTrue(prepared.document != nullptr);
        XCTAssertTrue(prepared.document && prepared.document->renderPlan()->validate().ready());
    }
}

- (void)testStreamMarkdownDocumentContinuesIncrementallyAfterClosedFence {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument streamDocument;
    const std::string firstSource = "Stable paragraph.\n\n```cpp\nint value = 1;\n```";
    const md::StreamParsedDocument first = streamDocument.prepare(firstSource, builder);
    XCTAssertTrue(first.ready());
    streamDocument.commit(first);

    const std::string appended = firstSource + "\n\nTrailing paragraph.";
    const md::StreamParsedDocument second = streamDocument.prepare(appended, builder);
    XCTAssertTrue(second.ready());
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::Incremental);
    XCTAssertTrue(second.profile.fallbackReason.empty());
    XCTAssertLessThan(second.profile.parsedBytes, appended.size());
    XCTAssertEqual(second.root->mChildren.size(), static_cast<size_t>(3));
    if (second.root->mChildren.size() >= 2) XCTAssertEqual(second.root->mChildren[1]->getName(), std::string("fence_code"));
}

- (void)testParagraphLayoutCacheSurvivesDocumentPublicationGeneration {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    const std::shared_ptr<md::ParagraphLayoutRuntime> runtime = createIOSParagraphRuntime("System", 16);
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    const std::string source = "Stable paragraph for streaming cache reuse.";
    const auto buildTransaction = [&](const std::shared_ptr<md::ParagraphLayoutRuntime>& documentRuntime) {
        builder.setParagraphLayoutRuntime(documentRuntime);
        builder.parse(source);
        const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
        const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
        const md::ParagraphRenderNode* paragraph = nullptr;
        std::function<void(const md::RenderNode&)> findParagraph = [&](const md::RenderNode& object) {
            if (!paragraph && object.kind() == md::RenderNodeKind::Paragraph) paragraph = static_cast<const md::ParagraphRenderNode*>(&object);
            for (const auto& child : object.children()) if (child) findParagraph(*child);
        };
        if (tree && tree->layoutRoot()) findParagraph(*tree->layoutRoot());
        return paragraph ? paragraph->transactionResult() : std::shared_ptr<const md::ParagraphLayoutTransactionResult>();
    };
    const auto first = buildTransaction(runtime->forkForNextDocument());
    const auto second = buildTransaction(runtime->forkForNextDocument());
    XCTAssertTrue(first && first->ready());
    XCTAssertTrue(second && second->ready());
    if (!first || !second) return;
    XCTAssertNotEqual(first->request.generation, second->request.generation);
    XCTAssertFalse(first->cacheHit);
    XCTAssertTrue(second->cacheHit);
    XCTAssertEqual(second->finalState, md::ParagraphLayoutTransactionState::Reused);
}

- (void)testDecodedEntitiesRemainWholeWhenSelected {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"a&fjlig;b", "afjb"}, {"&fjlig;&fjlig;", "fjfj"},
        {"a&amp;b", "a&b"}, {"&NotEqualTilde;", "\xE2\x89\x82\xCC\xB8"},
        {"&acE;", "\xE2\x88\xBE\xCC\xB3"}
    };
    for (const auto& fixture : cases) {
        const auto document = buildIOSSelectionDocument(fixture.first, 320.0, 16.0, MarklineAlignNatural);
        XCTAssertTrue(document != nullptr);
        if (!document) continue;
        const double y = document->getRenderTree()->layoutRoot()->baseline() * 0.5;
        const auto selection = document->resolveSelection(0.0, y, 10000.0, y, md::SelectionGranularity::Grapheme);
        XCTAssertTrue(selection.valid());
        XCTAssertTrue(selection.selectedText == fixture.second, @"source=%s selected=%s", fixture.first.c_str(), selection.selectedText.c_str());
        XCTAssertEqual(selection.sourceRange.start, 0);
        XCTAssertEqual(selection.sourceRange.end, static_cast<int>(fixture.first.size()));
    }
}

- (void)testStreamSwitchingBuildersInvalidatesParserConfiguration {
    md::RenderDocumentBuilder github;
    md::RenderDocumentBuilder commonmark;
    github.setExtensionOptions(md::MarkdownExtensionOptions());
    md::MarkdownExtensionOptions options;
    options.preset = md::MarkdownExtensionPreset::CommonMark;
    commonmark.setExtensionOptions(options);
    md::StreamMarkdownDocument document;
    const std::string source = "~~removed~~\n\nTail";
    const auto first = document.prepare(source, github);
    XCTAssertTrue(document.commit(first));
    const auto second = document.prepare(source, commonmark);
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::FullFallback);
    XCTAssertTrue(second.profile.fallbackReason == "parser-configuration-changed");
    if (!second.root || second.root->mChildren.empty()) return;
    for (const auto& item : md::buildInlineItems(*second.root->mChildren.front())) XCTAssertFalse(item.style.strikethrough);
}

- (void)testStreamParserConfigurationChangeInvalidatesSemanticReuse {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument document;
    const std::string source = "~~removed~~\n\nTail";
    const auto first = document.prepare(source, builder);
    XCTAssertTrue(first.ready());
    XCTAssertTrue(document.commit(first));
    md::MarkdownExtensionOptions options;
    options.preset = md::MarkdownExtensionPreset::CommonMark;
    builder.setExtensionOptions(options);
    const auto second = document.prepare(source + " grows", builder);
    XCTAssertTrue(second.ready());
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::FullFallback);
    XCTAssertEqual(second.profile.reusedAstBlockCount, static_cast<size_t>(0));
    if (!second.root || second.root->mChildren.empty()) return;
    const auto items = md::buildInlineItems(*second.root->mChildren.front());
    XCTAssertFalse(items.empty());
    for (const auto& item : items) XCTAssertFalse(item.style.strikethrough);
}

- (void)testStreamBuildInvalidatesGeometryWhenLayoutInputsChange {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    auto runtime = createIOSParagraphRuntime("System", 16);
    md::StreamDocumentBuildContext context(builder, runtime);
    md::StreamRenderSession session;
    const auto build = [&](const md::StreamRenderRequest& request, size_t expectedReuse) {
        auto prepared = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(prepared.document != nullptr);
        XCTAssertEqual(prepared.profile.reusedRenderObjectBlockCount, expectedReuse, @"revision %llu", (unsigned long long)request.revision());
        if (prepared.document) {
            md::RenderDocumentBuilder reference(param);
            reference.setParagraphLayoutRuntime(runtime->forkForNextDocument());
            const auto fresh = reference.build(session.content(), prepared.presentation.pending() ? prepared.presentation.sourceEnd : std::string::npos);
            XCTAssertTrue(fresh != nullptr);
            if (fresh) {
                XCTAssertEqual(prepared.document->getDocumentWidth(), fresh->getDocumentWidth());
                XCTAssertEqual(prepared.document->getDocumentHeight(), fresh->getDocumentHeight());
                const auto& actual = prepared.document->renderPlan()->commands;
                const auto& reference = fresh->renderPlan()->commands;
                XCTAssertEqual(actual.size(), reference.size());
                for (size_t index = 0; index < std::min(actual.size(), reference.size()); ++index) {
                    const auto& a = actual[index];
                    const auto& b = reference[index];
                    XCTAssertEqual(a.type, b.type);
                    XCTAssertEqual(a.payload.textData().text, b.payload.textData().text);
                    XCTAssertEqual(a.payload.textData().fontName, b.payload.textData().fontName);
                    XCTAssertEqual(a.payload.textData().fontSize, b.payload.textData().fontSize);
                    XCTAssertEqualWithAccuracy(a.payload.rect.x, b.payload.rect.x, 0.00001);
                    XCTAssertEqualWithAccuracy(a.payload.rect.y, b.payload.rect.y, 0.00001);
                    XCTAssertEqualWithAccuracy(a.payload.rect.width, b.payload.rect.width, 0.00001);
                    XCTAssertEqualWithAccuracy(a.payload.rect.height, b.payload.rect.height, 0.00001);
                    XCTAssertEqual(bool(a.payload.retainedGlyphRun), bool(b.payload.retainedGlyphRun));
                    if (!a.payload.retainedGlyphRun || !b.payload.retainedGlyphRun) continue;
                    XCTAssertEqual(a.payload.retainedGlyphRun->sourceRange.start, b.payload.retainedGlyphRun->sourceRange.start);
                    XCTAssertEqual(a.payload.retainedGlyphRun->sourceRange.end, b.payload.retainedGlyphRun->sourceRange.end);
                    const auto& left = a.payload.retainedGlyphRun->glyphs;
                    const auto& right = b.payload.retainedGlyphRun->glyphs;
                    XCTAssertEqual(left.size(), right.size());
                    for (size_t glyph = 0; glyph < std::min(left.size(), right.size()); ++glyph) {
                        XCTAssertEqual(left[glyph].glyphId, right[glyph].glyphId);
                        XCTAssertEqual(left[glyph].sourceRange.start, right[glyph].sourceRange.start);
                        XCTAssertEqual(left[glyph].sourceRange.end, right[glyph].sourceRange.end);
                        XCTAssertEqualWithAccuracy(left[glyph].x, right[glyph].x, 0.00001);
                        XCTAssertEqualWithAccuracy(left[glyph].y, right[glyph].y, 0.00001);
                    }
                }
            }
        }
        context.commit(prepared);
        return prepared;
    };
    build(session.replace("A stable paragraph with enough words to wrap when the document becomes narrow.\n\nTail"), 0);
    build(session.append(" one"), 1);
    param->maxWidth = 96.0;
    build(session.append(" two"), 0);
    param->fontSize = 22.0;
    build(session.append(" three"), 0);
    param->lineHeightMultiple = 0.8;
    build(session.append(" four"), 0);
    param->align = md::Align::Center;
    build(session.append(" five"), 0);
    param->enableRTL = true;
    build(session.append(" six"), 0);
    auto& config = md::MLLayoutConfig::Instance();
    const double padding = config.getListLeftPadding();
    config.setListLeftPadding(padding + 3.0);
    build(session.append(" seven"), 0);
    config.setListLeftPadding(padding);
    build(session.append(" eight"), 0);
    md::ResourceSizeRegistry::shared().publish("architecture-layout-invalidation", {31.0, 17.0});
    build(session.append(" nine"), 1);
    build(session.append(" ten"), 1);
}

- (void)testPaintChangesRefreshColorsAndRetainParagraphLayoutCache {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    auto style = md::MLLayoutConfig::Instance().snapshot();
    auto factory = md::FactoryProvider::getInstance()->getGraphicsFactory();
    const auto oldColor = factory->createColor(10, 30, 50);
    const auto newColor = factory->createColor(170, 90, 20);
    const auto applyColor = [&](const std::shared_ptr<md::Color>& color) {
        style.linkForegroundColor = style.underlineColor = style.strikeThroughColor = color;
        style.quoteRuleColor = style.quoteForegroundColor = style.tableBorderColor = style.codeBackgroundColor = color;
        builder->setLayoutStyle(style);
    };
    applyColor(oldColor);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime());
    md::StreamRenderSession session;
    auto request = session.replace("[link](https://example.com) <u>under</u> ~~strike~~ `code`\n\n> quote\n\n| A |\n| --- |\n| B |\n\n```cpp\nint x = 1;\n```\n\nTail");
    auto first = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    if (!first.document) return;
    context.commit(first);
    const auto oldTree = first.document->getRenderTree();
    applyColor(newColor);
    request = session.replace(session.content());
    auto second = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(second.document != nullptr);
    if (!second.document) return;
    XCTAssertEqual(second.profile.reusedRenderObjectBlockCount, size_t(0));
    const auto tree = second.document->getRenderTree();
    std::function<void(const md::RenderNode&)> checkCache = [&](const md::RenderNode& node) {
        if (node.kind() == md::RenderNodeKind::Paragraph) {
            const auto& transaction = static_cast<const md::ParagraphRenderNode&>(node).transactionResult();
            XCTAssertTrue(transaction && transaction->ready() && transaction->cacheHit);
        }
        for (const auto* child : node.children()) if (child) checkCache(*child);
    };
    checkCache(*tree->layoutRoot());
    const auto& before = oldTree->queryIndex();
    const auto& after = tree->queryIndex();
    XCTAssertEqual(before.size(), after.size());
    size_t changedPaint = 0;
    for (size_t index = 0; index < std::min(before.size(), after.size()); ++index) {
        XCTAssertEqualWithAccuracy(before[index].rect.x, after[index].rect.x, 0.001);
        XCTAssertEqualWithAccuracy(before[index].rect.y, after[index].rect.y, 0.001);
        XCTAssertEqualWithAccuracy(before[index].rect.width, after[index].rect.width, 0.001);
        XCTAssertEqualWithAccuracy(before[index].rect.height, after[index].rect.height, 0.001);
        if (before[index].foregroundColor == oldColor) {
            XCTAssertTrue(after[index].foregroundColor == newColor);
            ++changedPaint;
        }
        if (before[index].backgroundColor == oldColor) {
            XCTAssertTrue(after[index].backgroundColor == newColor);
            ++changedPaint;
        }
        if (before[index].borderColor == oldColor) {
            XCTAssertTrue(after[index].borderColor == newColor);
            ++changedPaint;
        }
    }
    XCTAssertGreaterThan(changedPaint, size_t(5));
    XCTAssertTrue(first.document->renderPlan()->validate().ready());
    XCTAssertTrue(second.document->renderPlan()->validate().ready());
}

- (void)testResourceUpdatesDoNotInvalidateUnrelatedTextBlocks {
    auto& registry = md::ResourceSizeRegistry::shared();
    registry.clear();
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 200.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    installIOSImageProvider(*builder);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime());
    md::StreamRenderSession session;
    auto request = session.replace("Stable text.\n\n![image](https://example.com/cache-scope.png)\n\nTail");
    auto first = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    if (!first.document) return;
    context.commit(first);
    registry.publish("unrelated-image", {100.0, 100.0, 0.0});
    request = session.append(" grows");
    auto second = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(second.document != nullptr);
    XCTAssertEqual(second.profile.reusedRenderObjectBlockCount, size_t(1));
    context.commit(second);
    registry.publish("https://example.com/cache-scope.png", {400.0, 100.0, 0.0});
    request = session.append(" again");
    auto third = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(third.document != nullptr);
    XCTAssertEqual(third.profile.reusedRenderObjectBlockCount, size_t(1));
    const auto imageHeight = [](const md::RenderDocument& document) {
        for (const auto& item : document.getRenderTree()->queryIndex()) if (item.role == md::HitRegionRoleImage) return item.rect.height;
        return 0.0;
    };
    if (first.document && second.document && third.document) {
        XCTAssertEqualWithAccuracy(imageHeight(*first.document), 112.5, 0.001);
        XCTAssertEqualWithAccuracy(imageHeight(*second.document), 112.5, 0.001);
        XCTAssertEqualWithAccuracy(imageHeight(*third.document), 50.0, 0.001);
        XCTAssertTrue(third.document->getRenderTree()->layoutRoot()->children().front()->reusesCommittedLayout());
    }
    md::LeafRenderNode resource({24.0, 24.0, 12.0}, md::RenderNodeKind::CustomView);
    XCTAssertFalse(resource.supportsStructuralReuse());
    registry.clear();
}

- (void)testDocumentLayoutStyleIsIndependentOfGlobalDefaults {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder local(param);
    md::RenderDocumentBuilder defaults(param);
    auto runtime = createIOSParagraphRuntime("System", 16);
    local.setParagraphLayoutRuntime(runtime->forkForNextDocument());
    defaults.setParagraphLayoutRuntime(runtime->forkForNextDocument());
    auto style = md::MLLayoutConfig::Instance().snapshot();
    style.typography.headingFontScales[0] = 3.0;
    local.setLayoutStyle(style);
    style.typography.headingFontScales[0] = 0.1;
    const auto customized = local.build("# Heading");
    const auto standard = defaults.build("# Heading");
    XCTAssertTrue(customized && standard);
    if (!customized || !standard) return;
    XCTAssertGreaterThan(customized->getDocumentHeight(), standard->getDocumentHeight());
    local.resetLayoutStyle();
    const auto reset = local.build("# Heading");
    XCTAssertTrue(reset != nullptr);
    if (reset) XCTAssertEqual(reset->getDocumentHeight(), standard->getDocumentHeight());
}

- (void)testFullBlockReuseRejectsExpiredFontGeneration {
    uint64_t generation = md::PlatformFontProvider::currentGeneration();
    md::ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeOptions.platform = md::PlatformFontBridgeKind::IOSCoreText;
    options.textRuntimeOptions.allowFallbackShaper = true;
    options.textRuntimeOptions.fallbackOptions.primaryFont.familyName = "System";
    options.textRuntimeOptions.fallbackOptions.fallbackFont.familyName = "SystemFallback";
    options.textRuntimeOptions.fallbackOptions.emojiFont.familyName = "SystemEmoji";
    options.currentFontGeneration = [&] { return generation; };
    auto executor = std::make_shared<md::ParagraphLayoutTransactionExecutor>(md::PlatformFontProvider::sharedFallbackRuntime());
    auto runtime = std::make_shared<md::ParagraphLayoutRuntime>(executor, options, md::ParagraphLayoutRuntime::nextDocumentGeneration(), generation);
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    md::RenderDocumentBuilder builder(param);
    builder.setParagraphLayoutRuntime(runtime);
    const auto first = builder.build("Stable paragraph.");
    XCTAssertTrue(first != nullptr);
    if (!first) return;
    ++generation;
    XCTAssertTrue(builder.buildParsed({first->getRenderTree()->layoutRoot(), 1}) == nullptr);
    XCTAssertEqual(builder.reusedBlockRenderObjectCount(), static_cast<size_t>(0));
    XCTAssertTrue(first->renderPlan()->validate().ready());
}

- (void)testFontRolloverDuringBuildRejectsNonTextPublication {
    uint64_t checks = 0;
    md::ParagraphLayoutTransactionExecutionOptions options;
    options.currentFontGeneration = [&] { return ++checks == 1 ? uint64_t(1) : uint64_t(2); };
    auto runtime = std::make_shared<md::ParagraphLayoutRuntime>(nullptr, options, md::ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
    md::RenderDocumentBuilder builder;
    builder.setParagraphLayoutRuntime(runtime);
    std::string failureReason;
    builder.callback = [&](const std::string& reason) { failureReason = reason; };
    XCTAssertTrue(builder.build("---") == nullptr);
    XCTAssertGreaterThanOrEqual(checks, uint64_t(2));
    XCTAssertEqual(failureReason, std::string("publish: font-generation-changed"));
}

- (void)testNonTextPublicationDoesNotRequireMeasurementRuntime {
    auto runtime = std::make_shared<md::ParagraphLayoutRuntime>(nullptr, md::ParagraphLayoutTransactionExecutionOptions(), md::ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
    md::RenderDocumentBuilder builder;
    builder.setParagraphLayoutRuntime(runtime);
    const auto document = builder.build("---");
    XCTAssertTrue(document != nullptr);
    XCTAssertTrue(document && document->renderPlan()->validate().ready());
}

- (void)testRenderReuseRejectsDifferentRuntimeWithSameFontGeneration {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240.0;
    md::RenderDocumentBuilder builder(param);
    auto firstRuntime = createIOSParagraphRuntime();
    builder.setParagraphLayoutRuntime(firstRuntime);
    const auto first = builder.build("Stable paragraph.\n\nTail");
    XCTAssertTrue(first != nullptr);
    if (!first) return;
    auto otherRuntime = createIOSParagraphRuntime();
    XCTAssertEqual(firstRuntime->fontGeneration(), otherRuntime->fontGeneration());
    builder.setParagraphLayoutRuntime(otherRuntime);
    const auto second = builder.buildParsed({first->getRenderTree()->layoutRoot(), 1});
    XCTAssertTrue(second != nullptr);
    XCTAssertEqual(builder.reusedBlockRenderObjectCount(), static_cast<size_t>(0));
}

- (void)testStreamProfileBridgePreservesRuntimeFieldsAndReleaseDefaults {
    md::StreamBuildProfile value;
    value.parse.mode = md::StreamParseMode::FullFallback;
    value.parse.inputBytes = 512; value.parse.parsedBytes = 200; value.parse.blockCount = 3;
    value.parse.fallbackReason = "reference-definition";
    value.prepareNanoseconds = 20000000; value.baselineCommitNanoseconds = 5000000; value.totalNanoseconds = 25000000;
#if defined(DEBUG) && DEBUG
    value.cloneNanoseconds = 1000000; value.metrics.commandCount = 17;
#endif
    MarklineStreamProfile *profile = MLMakeStreamProfile(value);
    XCTAssertEqual(profile.parseMode, MarklineStreamParseModeFullFallback);
    XCTAssertEqual(profile.inputBytes, NSUInteger(512)); XCTAssertEqual(profile.blockCount, NSUInteger(3));
    XCTAssertEqualObjects(profile.fallbackReason, @"reference-definition");
    XCTAssertEqualWithAccuracy(profile.prepareDuration, 0.020, 0.000001);
    XCTAssertEqualWithAccuracy(profile.baselineCommitDuration, 0.005, 0.000001);
    XCTAssertEqualWithAccuracy(profile.totalDuration, 0.025, 0.000001);
#if defined(DEBUG) && DEBUG
    XCTAssertEqualWithAccuracy(profile.cloneDuration, 0.001, 0.000001);
    XCTAssertEqualObjects(profile.buildMetrics[@"commandCount"], @17);
#else
    XCTAssertEqual(profile.cloneDuration, NSTimeInterval(0));
    XCTAssertEqualObjects(profile.buildMetrics, @{});
    XCTAssertEqual(profile.buildMetrics, MLMakeStreamProfile(value).buildMetrics);
#endif
}

- (void)testStreamProfileIncludesBaselineCommitExactlyOnce {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime());
    md::StreamRenderSession session;
    auto request = session.replace("Stable **paragraph**.\n\nTail");
    auto prepared = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(prepared.document != nullptr);
    XCTAssertEqual(prepared.profile.totalNanoseconds, prepared.profile.prepareNanoseconds);
    XCTAssertEqual(prepared.profile.baselineCommitNanoseconds, uint64_t(0));
#if defined(DEBUG) && DEBUG
    XCTAssertGreaterThan(prepared.profile.parse.parserNanoseconds, uint64_t(0));
#endif
#if defined(DEBUG) && DEBUG
    XCTAssertGreaterThan(prepared.profile.parse.snapshotNanoseconds, uint64_t(0));
#endif
    context.commit(prepared);
    XCTAssertGreaterThan(prepared.profile.baselineCommitNanoseconds, uint64_t(0));
    XCTAssertEqual(prepared.profile.totalNanoseconds, prepared.profile.prepareNanoseconds + prepared.profile.baselineCommitNanoseconds);
    const auto committed = prepared.profile;
    context.commit(prepared);
    XCTAssertEqual(prepared.profile.totalNanoseconds, committed.totalNanoseconds);
    XCTAssertEqual(prepared.profile.baselineCommitNanoseconds, committed.baselineCommitNanoseconds);

    request = session.replace(session.content());
    prepared = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(prepared.document != nullptr);
    XCTAssertEqual(prepared.profile.parse.mode, md::StreamParseMode::Reused);
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(prepared.profile.parse.parserNanoseconds, uint64_t(0));
#endif
#if defined(DEBUG) && DEBUG
    XCTAssertGreaterThan(prepared.profile.parse.astCloneNanoseconds, uint64_t(0));
#endif
    const auto& parse = prepared.profile.parse;
#if defined(DEBUG) && DEBUG
    XCTAssertGreaterThanOrEqual(parse.parseNanoseconds, parse.parserNanoseconds + parse.astCloneNanoseconds + parse.snapshotNanoseconds);
#endif
}

- (void)testStreamCadenceIncludesBaselineCostButIgnoresOldRevisionMeasurements {
    md::StreamRenderSession session;
    auto request = session.replace("first");
    auto build = [](const std::string&, uint64_t) { return std::make_shared<md::RenderDocument>(); };
    XCTAssertTrue(session.render(request, build).published());
    session.recordBuildDuration(request.revision(), 120000000);
    XCTAssertEqual(session.recommendedCoalescingDelayMilliseconds(), 32u);
    const auto oldRevision = request.revision();
    request = session.replace("second");
    XCTAssertTrue(session.render(request, build).published());
    const auto delay = session.recommendedCoalescingDelayMilliseconds();
    session.recordBuildDuration(oldRevision, 200000000);
    XCTAssertEqual(session.recommendedCoalescingDelayMilliseconds(), delay);
    session.recordBuildDuration(0, 200000000);
    XCTAssertEqual(session.recommendedCoalescingDelayMilliseconds(), delay);
}

- (void)testParseBaselineOwnsItsFingerprintSnapshot {
    md::RenderDocumentBuilder builder;
    md::StreamMarkdownDocument document;
    auto prepared = document.prepare("Stable paragraph.\n\nTail", builder);
    const auto expected = prepared.snapshot;
    XCTAssertTrue(document.commit(prepared));
    XCTAssertTrue(document.baselineSnapshot().differenceFrom(expected).unchanged());
    prepared.snapshot = md::StreamDocumentSnapshot();
    XCTAssertEqual(document.baselineSnapshot().blocks().size(), size_t(2));
    document.reset();
    XCTAssertTrue(document.baselineSnapshot().empty());
}

- (void)testRejectedBaselineCommitResetsParseAndRenderReuseTogether {
    class UnsupportedCloneNode : public md::SyntaxNode {
    public:
        using md::SyntaxNode::SyntaxNode;
    };
    for (bool unsupportedClone : {false, true}) {
        auto param = std::make_shared<md::MLBuildParam>();
        param->maxWidth = 320.0;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime());
        md::StreamRenderSession session;
        const std::string original = "Stable paragraph.\n\nTail";
        auto request = session.replace(original);
        auto first = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(first.document != nullptr);
        if (!first.document) continue;
        context.commit(first);

        request = session.append(" changes");
        auto rejected = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(rejected.document != nullptr);
        if (!rejected.document) continue;
        if (unsupportedClone) rejected.parsedDocument.root->mChildren.front()->addChild(std::make_shared<UnsupportedCloneNode>("custom"));
        else rejected.parsedDocument.root.reset();
        context.commit(rejected);
        XCTAssertFalse(rejected.reusableBaseline);
        XCTAssertTrue(rejected.document->renderPlan()->validate().ready());
        XCTAssertTrue(first.document->renderPlan()->validate().ready());

        request = session.replace(original + " grows");
        auto next = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(next.document != nullptr);
        XCTAssertEqual(next.profile.parse.mode, md::StreamParseMode::Full);
        XCTAssertEqual(next.profile.parse.reusedAstBlockCount, size_t(0));
        XCTAssertEqual(next.difference.previousBlockCount, size_t(0));
        XCTAssertEqual(next.profile.reusedRenderObjectBlockCount, size_t(0));
    }
}

- (void)testBaselineCommitExceptionKeepsPreviousParseAndRenderPair {
    class AllocationFailureNode : public md::SyntaxNode {
    public:
        using md::SyntaxNode::SyntaxNode;
        std::shared_ptr<md::SyntaxNode> cloneShallow() const override { throw std::bad_alloc(); }
    };
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime());
    md::StreamRenderSession session;
    const std::string original = "Stable paragraph.\n\nTail";
    auto request = session.replace(original);
    auto first = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    if (!first.document) return;
    context.commit(first);

    request = session.replace("Changed paragraph.\n\nDifferent tail");
    auto failed = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(failed.document != nullptr);
    if (!failed.document) return;
    failed.parsedDocument.root->mChildren.front()->addChild(std::make_shared<AllocationFailureNode>("custom"));
    XCTAssertFalse(context.commit(failed));
    XCTAssertGreaterThan(failed.profile.baselineCommitNanoseconds, uint64_t(0));
    XCTAssertFalse(failed.reusableBaseline);

    request = session.replace(original + " grows\n\n");
    auto recovered = context.prepare(session.content(), request.revision(), session);
    XCTAssertTrue(recovered.document != nullptr);
    XCTAssertEqual(recovered.profile.parse.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(recovered.profile.parse.reusedAstBlockCount, size_t(1));
    XCTAssertEqual(recovered.difference.previousBlockCount, size_t(2));
    XCTAssertEqual(recovered.profile.reusedRenderObjectBlockCount, size_t(0));
    XCTAssertTrue(first.document->renderPlan()->validate().ready());
}

- (void)testStreamBuildContextReusesOnlyStableBlockPrefix {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;
    const md::StreamRenderRequest firstRequest = session.replace("Stable paragraph.\n\nSecond stable paragraph.\n\nTail");
    md::StreamPreparedDocument first = context.prepare(session.content(), firstRequest.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    context.commit(first);

    const md::StreamRenderRequest secondRequest = session.append(" grows\n\n");
    md::StreamPreparedDocument second = context.prepare(session.content(), secondRequest.revision(), session);
    XCTAssertTrue(second.document != nullptr);
    XCTAssertEqual(second.difference.unchangedPrefixBlockCount, static_cast<size_t>(2));
    XCTAssertEqual(second.profile.parse.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(second.profile.parse.reusedAstBlockCount, static_cast<size_t>(2));
    XCTAssertGreaterThan(second.profile.reusedRenderObjectBlockCount, size_t(0));
    XCTAssertLessThanOrEqual(second.profile.reusedRenderObjectBlockCount, second.difference.unchangedPrefixBlockCount);
    XCTAssertTrue(first.document->renderPlan() != nullptr);
    XCTAssertTrue(second.document && second.document->renderPlan() != nullptr);
    if (second.document && first.document->renderPlan() && second.document->renderPlan()) {
        XCTAssertNotEqual(first.document->renderPlan()->documentGeneration, second.document->renderPlan()->documentGeneration);
    }
    if (!second.document || !second.document->getRenderTree()) return;
    const auto& reusedBlocks = second.document->getRenderTree()->layoutRoot()->children();
    XCTAssertFalse(reusedBlocks.empty());
    if (!reusedBlocks.empty()) XCTAssertTrue(reusedBlocks.front()->reusesCommittedLayout());
    XCTAssertGreaterThanOrEqual(reusedBlocks.size(), size_t(2));
    if (reusedBlocks.size() > 1) {
        const auto* stableParagraph = dynamic_cast<const md::ParagraphRenderNode*>(reusedBlocks[1]);
        XCTAssertTrue(stableParagraph && stableParagraph->hasParagraphSpacing());
    }
    size_t reusedCount = 0;
    const auto& previousBlocks = first.document->getRenderTree()->layoutRoot()->children();
    for (size_t index = 0; index < reusedBlocks.size(); ++index) {
        if (!reusedBlocks[index]->reusesCommittedLayout()) continue;
        ++reusedCount;
        XCTAssertLessThan(index, second.difference.unchangedPrefixBlockCount);
        XCTAssertLessThan(index, previousBlocks.size());
        if (index < previousBlocks.size()) XCTAssertEqual(reusedBlocks[index]->paragraphTransaction(), previousBlocks[index]->paragraphTransaction());
    }
    XCTAssertEqual(reusedCount, second.profile.reusedRenderObjectBlockCount);
    XCTAssertFalse(reusedBlocks.back()->reusesCommittedLayout());
    std::vector<std::shared_ptr<const md::ParagraphLayoutTransactionResult>> transactions;
    std::function<void(const md::RenderNode&)> collect = [&](const md::RenderNode& object) {
        if (object.kind() == md::RenderNodeKind::Paragraph) {
            const auto& transaction = static_cast<const md::ParagraphRenderNode&>(object).transactionResult();
            if (transaction) transactions.push_back(transaction);
        }
        for (const auto& child : object.children()) if (child) collect(*child);
    };
    collect(*second.document->getRenderTree()->layoutRoot());
    XCTAssertGreaterThanOrEqual(transactions.size(), static_cast<size_t>(2));
    if (transactions.size() < 2) return;
    XCTAssertLessThan(transactions.front()->request.generation, transactions.back()->request.generation);
    XCTAssertFalse(transactions.back()->cacheHit);

    const std::shared_ptr<md::RenderDocument> rebuilt = builder->buildParsed();
    XCTAssertTrue(rebuilt != nullptr);
    XCTAssertEqual(builder->reusedBlockRenderObjectCount(), static_cast<size_t>(0));
    if (rebuilt) XCTAssertNoThrow(requireSameDocument(second.document, rebuilt));
    if (rebuilt && rebuilt->getRenderTree()) {
        for (const auto& block : rebuilt->getRenderTree()->layoutRoot()->children()) {
            XCTAssertFalse(block->reusesCommittedLayout());
        }
    }
}

- (void)testRenderObjectReuseSwitchPreservesParsingAndPublishedGeometry {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    std::shared_ptr<md::RenderDocument> documents[2];
    md::StreamBuildProfile profiles[2];
    for (size_t index = 0; index < 2; ++index) {
        const bool enabled = index != 0;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), md::StreamDocumentBuildContext::RuntimeFactory(), md::StreamDocumentBuildContext::ParseErrorHandler(), enabled);
        md::StreamRenderSession session;
        const auto firstRequest = session.replace("# Stable\n\nStable **bold** paragraph.\n\nTail");
        auto first = context.prepare(session.content(), firstRequest.revision(), session);
        XCTAssertTrue(first.document != nullptr);
        context.commit(first);
        const auto secondRequest = session.append(" grows with `code` and [link](https://example.com).\n\n");
        auto second = context.prepare(session.content(), secondRequest.revision(), session);
        XCTAssertTrue(second.document != nullptr);
        XCTAssertEqual(second.profile.renderObjectReuseEnabled, enabled);
        XCTAssertEqual(second.profile.parse.mode, md::StreamParseMode::Incremental);
        XCTAssertEqual(second.profile.parse.reusedAstBlockCount, static_cast<size_t>(2));
        if (enabled) {
            XCTAssertEqual(second.profile.reusedRenderObjectBlockCount, static_cast<size_t>(2));
        } else {
            XCTAssertEqual(second.profile.reusedRenderObjectBlockCount, static_cast<size_t>(0));
#if defined(DEBUG) && DEBUG
            XCTAssertGreaterThan(second.profile.reuseCheckNanoseconds, uint64_t(0));
            XCTAssertLessThanOrEqual(second.profile.reuseCheckNanoseconds, second.profile.prepareNanoseconds);
#endif
#if defined(DEBUG) && DEBUG
            XCTAssertEqual(second.profile.cloneNanoseconds, static_cast<uint64_t>(0));
#endif
            if (second.document && second.document->getRenderTree()) {
                const auto& blocks = second.document->getRenderTree()->layoutRoot()->children();
                XCTAssertEqual(blocks.size(), static_cast<size_t>(3));
                if (blocks.size() > 1) {
                    const auto* paragraph = dynamic_cast<const md::ParagraphRenderNode*>(blocks[1]);
                    XCTAssertTrue(paragraph && paragraph->transactionResult() && paragraph->transactionResult()->ready());
                }
            }
        }
        profiles[index] = second.profile;
        documents[index] = second.document;
        XCTAssertTrue(context.commit(second));
        const auto thirdRequest = session.append("Another paragraph.");
        const auto third = context.prepare(session.content(), thirdRequest.revision(), session);
        XCTAssertTrue(third.document != nullptr);
        if (!enabled && third.document && third.document->getRenderTree()) {
            const auto& blocks = third.document->getRenderTree()->layoutRoot()->children();
            XCTAssertGreaterThan(blocks.size(), size_t(1));
            if (blocks.size() > 1) {
                const auto* paragraph = dynamic_cast<const md::ParagraphRenderNode*>(blocks[1]);
                // The first eligible layout populates the cache; the next build
                // must hit it even while render-object cloning stays disabled.
                XCTAssertTrue(paragraph && paragraph->transactionResult() && paragraph->transactionResult()->cacheHit);
            }
        }
    }
    XCTAssertEqual(profiles[0].parse.parsedBytes, profiles[1].parse.parsedBytes);
    if (!documents[0] || !documents[1]) return;
    const auto& withoutReuse = documents[0]->renderPlan()->commands;
    const auto& withReuse = documents[1]->renderPlan()->commands;
    XCTAssertEqual(withoutReuse.size(), withReuse.size());
    if (withoutReuse.size() != withReuse.size()) return;
    for (size_t index = 0; index < withReuse.size(); ++index) {
        XCTAssertEqual(withoutReuse[index].type, withReuse[index].type);
        XCTAssertEqual(withoutReuse[index].payload.textData().text, withReuse[index].payload.textData().text);
#if defined(DEBUG) && DEBUG
        XCTAssertEqual(withoutReuse[index].payload.styleToken, withReuse[index].payload.styleToken);
#endif
        XCTAssertEqualWithAccuracy(withoutReuse[index].payload.rect.x, withReuse[index].payload.rect.x, 0.01);
        XCTAssertEqualWithAccuracy(withoutReuse[index].payload.rect.y, withReuse[index].payload.rect.y, 0.01);
        XCTAssertEqualWithAccuracy(withoutReuse[index].payload.rect.width, withReuse[index].payload.rect.width, 0.01);
        XCTAssertEqualWithAccuracy(withoutReuse[index].payload.rect.height, withReuse[index].payload.rect.height, 0.01);
    }
}

- (void)testStreamBuildContextCanPublishAnEmptyReplacement {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;

    const md::StreamRenderRequest initialRequest = session.replace("Visible content");
    md::StreamPreparedDocument initial = context.prepare(session.content(), initialRequest.revision(), session);
    XCTAssertTrue(initial.document != nullptr);
    context.commit(initial);

    const md::StreamRenderRequest emptyRequest = session.replace("");
    md::StreamPreparedDocument empty = context.prepare(session.content(), emptyRequest.revision(), session);
    XCTAssertTrue(empty.parsedDocument.ready());
    XCTAssertEqual(empty.profile.parse.blockCount, static_cast<size_t>(0));
    XCTAssertTrue(empty.document != nullptr);
    XCTAssertEqual(empty.difference.previousBlockCount, static_cast<size_t>(1));
    XCTAssertEqual(empty.difference.currentBlockCount, static_cast<size_t>(0));
    if (empty.document) {
        XCTAssertTrue(empty.document->getSourceContent().empty());
        XCTAssertEqual(empty.document->getDocumentHeight(), 0);
    }
    context.commit(empty);
}

- (void)testOpenFencedCodeTailReparsesFromOpeningFence {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    md::StreamMarkdownDocument document;
    const std::string firstSource = "# Stable\n\n```cpp\nconst int first = 1;";
    const md::StreamParsedDocument first = document.prepare(firstSource, builder);
    XCTAssertTrue(first.ready());
    XCTAssertTrue(document.commit(first));

    const std::string secondSource = firstSource + "\nconst int second = 2;";
    const md::StreamParsedDocument second = document.prepare(secondSource, builder);
    XCTAssertTrue(second.ready());
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(second.profile.reusedAstBlockCount, static_cast<size_t>(1));
    XCTAssertTrue(document.commit(second));

    const std::string finalSource = secondSource + "\n```\n\nTrailing paragraph.";
    const md::StreamParsedDocument finalDocument = document.prepare(finalSource, builder);
    XCTAssertTrue(finalDocument.ready());
    XCTAssertEqual(finalDocument.profile.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(finalDocument.root->mChildren.back()->getName(), std::string("p"));
}

- (void)testParseBaselineDoesNotAdvanceWithoutPublishedRenderResult {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;

    const md::StreamRenderRequest firstRequest = session.replace("# Initial\n\nVisible tail");
    md::StreamPreparedDocument first = context.prepare(session.content(), firstRequest.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    context.commit(first);

    const md::StreamRenderRequest replacedRequest = session.replace("# Replaced\n\nNew tail");
    const md::StreamPreparedDocument replaced = context.prepare(session.content(), replacedRequest.revision(), session);
    XCTAssertTrue(replaced.document != nullptr);
    XCTAssertEqual(replaced.profile.parse.mode, md::StreamParseMode::FullFallback);

    const md::StreamRenderRequest appendedRequest = session.append(" grows");
    const md::StreamPreparedDocument appended = context.prepare(session.content(), appendedRequest.revision(), session);
    XCTAssertTrue(appended.document != nullptr);
    XCTAssertEqual(appended.profile.parse.mode, md::StreamParseMode::FullFallback);
    XCTAssertEqual(appended.profile.parse.fallbackReason, std::string("non-append-update"));
}

- (void)testIncrementalStreamRenderPlanMatchesFullBuild {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    auto streamBuilder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(streamBuilder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;
    const md::StreamRenderRequest firstRequest = session.replace("# Stream\n\nStable **bold** paragraph.\n\nTail");
    md::StreamPreparedDocument first = context.prepare(session.content(), firstRequest.revision(), session);
    XCTAssertTrue(first.document != nullptr);
    context.commit(first);
    const md::StreamRenderRequest secondRequest = session.append(" grows with `code`.\n\n");
    const md::StreamPreparedDocument incremental = context.prepare(session.content(), secondRequest.revision(), session);
    XCTAssertTrue(incremental.document != nullptr);
    XCTAssertEqual(incremental.profile.parse.mode, md::StreamParseMode::Incremental);

    md::RenderDocumentBuilder fullBuilder(param);
    fullBuilder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
    fullBuilder.parse(session.content());
    const std::shared_ptr<md::RenderDocument> full = fullBuilder.buildParsed();
    XCTAssertTrue(full != nullptr);
    if (!incremental.document || !full || !incremental.document->renderPlan() || !full->renderPlan()) return;
    const auto& incrementalCommands = incremental.document->renderPlan()->commands;
    const auto& fullCommands = full->renderPlan()->commands;
    XCTAssertEqual(incrementalCommands.size(), fullCommands.size());
    if (incrementalCommands.size() != fullCommands.size()) return;
    for (size_t index = 0; index < fullCommands.size(); ++index) {
        const md::FrameRenderCommand& left = incrementalCommands[index];
        const md::FrameRenderCommand& right = fullCommands[index];
        XCTAssertEqual(left.type, right.type);
        XCTAssertEqual(left.frameType, right.frameType);
        XCTAssertEqual(left.payload.textData().text, right.payload.textData().text);
#if defined(DEBUG) && DEBUG
        XCTAssertEqual(left.payload.styleToken, right.payload.styleToken);
#endif
        XCTAssertEqualWithAccuracy(left.payload.rect.x, right.payload.rect.x, 0.01);
        XCTAssertEqualWithAccuracy(left.payload.rect.y, right.payload.rect.y, 0.01);
        XCTAssertEqualWithAccuracy(left.payload.rect.width, right.payload.rect.width, 0.01);
        XCTAssertEqualWithAccuracy(left.payload.rect.height, right.payload.rect.height, 0.01);
    }
}

- (void)testLongRunningStreamReusesStableBlocksAndMatchesFullBuild {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320.0;
    param->fontSize = 16.0;
    auto streamBuilder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(streamBuilder, createIOSParagraphRuntime("System", 16));
    md::StreamRenderSession session;
    std::string content = "# Streaming document";
    md::StreamRenderRequest request = session.replace(content);
    md::StreamPreparedDocument prepared = context.prepare(content, request.revision(), session);
    XCTAssertTrue(prepared.document != nullptr);
    context.commit(prepared);

    for (size_t index = 0; index < 40; ++index) {
        const std::string chunk = "\n\nParagraph " + std::to_string(index) + " contains **bold**, `code`, العربية, and emoji 😀.";
        content += chunk;
        request = session.append(chunk);
        prepared = context.prepare(content, request.revision(), session);
        XCTAssertTrue(prepared.document != nullptr);
        if (index == 0) {
            XCTAssertEqual(prepared.profile.parse.mode, md::StreamParseMode::FullFallback);
            XCTAssertEqual(prepared.profile.parse.fallbackReason, std::string("no-stable-block-prefix"));
        } else {
            XCTAssertEqual(prepared.profile.parse.mode, md::StreamParseMode::Incremental);
        }
        XCTAssertGreaterThanOrEqual(prepared.profile.parse.reusedAstBlockCount, index);
        // The initial full fallback can retain the unchanged heading too.
        // Later terminal paragraphs still rebuild when trailing spacing changes.
        XCTAssertEqual(prepared.profile.reusedRenderObjectBlockCount, std::max(size_t(1), index));
        if (index > 0) XCTAssertLessThan(prepared.profile.parse.parsedBytes, prepared.profile.parse.inputBytes);
        context.commit(prepared);
    }

    const auto finalRequest = session.finish();
    prepared = context.prepare(content, finalRequest.revision(), session);
    md::RenderDocumentBuilder fullBuilder(param);
    fullBuilder.setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
    const std::shared_ptr<md::RenderDocument> full = fullBuilder.build(content);
    XCTAssertTrue(prepared.document && prepared.document->renderPlan());
    XCTAssertTrue(full && full->renderPlan());
    if (!prepared.document || !prepared.document->renderPlan() || !full || !full->renderPlan()) return;
    const auto& incrementalCommands = prepared.document->renderPlan()->commands;
    const auto& fullCommands = full->renderPlan()->commands;
    XCTAssertEqual(incrementalCommands.size(), fullCommands.size());
    if (incrementalCommands.size() != fullCommands.size()) return;
    for (size_t index = 0; index < fullCommands.size(); ++index) {
        XCTAssertEqual(incrementalCommands[index].type, fullCommands[index].type);
        XCTAssertEqual(incrementalCommands[index].frameType, fullCommands[index].frameType);
        XCTAssertEqual(incrementalCommands[index].payload.textData().text, fullCommands[index].payload.textData().text);
        XCTAssertEqualWithAccuracy(incrementalCommands[index].payload.rect.x, fullCommands[index].payload.rect.x, 0.01);
        XCTAssertEqualWithAccuracy(incrementalCommands[index].payload.rect.y, fullCommands[index].payload.rect.y, 0.01);
        XCTAssertEqualWithAccuracy(incrementalCommands[index].payload.rect.width, fullCommands[index].payload.rect.width, 0.01);
        XCTAssertEqualWithAccuracy(incrementalCommands[index].payload.rect.height, fullCommands[index].payload.rect.height, 0.01);
    }
}

- (void)testStreamRenderSessionClassifiesBuildSupersededDuringParseAsStale {
    md::StreamRenderSession session;
    const md::StreamRenderRequest request = session.append("old");
    const md::StreamRenderResult result = session.render(request, [&session](const std::string&, uint64_t) {
        session.append(" new");
        return std::shared_ptr<md::RenderDocument>();
    });
    XCTAssertEqual(result.status(), md::StreamRenderStatus::Stale);
}

- (void)testStreamRenderSessionFinishAndCancelFenceInFlightBuilds {
    md::StreamRenderSession session;
    session.replace("first");
    const md::StreamRenderRequest finalRequest = session.finish();
    XCTAssertTrue(finalRequest.finalUpdate());
    XCTAssertTrue(session.closed());
    const md::StreamRenderRequest rejected = session.append("ignored");
    XCTAssertFalse(rejected.valid());
    const md::StreamRenderResult closed = session.render(rejected, [](const std::string&, uint64_t) {
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertEqual(closed.status(), md::StreamRenderStatus::Closed);

    session.cancel();
    const md::StreamRenderResult cancelled = session.render(finalRequest, [](const std::string&, uint64_t) {
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertEqual(cancelled.status(), md::StreamRenderStatus::Stale);
    XCTAssertTrue(session.publishedDocument() == nullptr);
}

- (void)testIOSStreamBuildsAccumulatedMarkdownAndFinalSnapshot {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 320.0;
    param.fontSize = 16.0;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *publishedExpectation = [self expectationWithDescription:@"stream snapshot published"];
    __block uint64_t expectedRevision = 0;
    expectedRevision = [stream appendChunk:@"# Stream\n\nHello **world**" completion:^(MarklineStreamUpdate *update) {
        if (update.status == MarklineStreamRenderStatusPublished) {
            XCTAssertEqual(update.revision, expectedRevision);
            XCTAssertNotNil(update.profile);
            XCTAssertEqual(update.profile.parseMode, MarklineStreamParseModeFull);
            XCTAssertEqual(update.profile.parsedBytes, update.profile.inputBytes);
            XCTAssertGreaterThan(update.profile.parserDuration, 0.0);
            XCTAssertGreaterThan(update.profile.snapshotDuration, 0.0);
            XCTAssertGreaterThan(update.profile.baselineCommitDuration, 0.0);
            XCTAssertEqualWithAccuracy(update.profile.totalDuration, update.profile.prepareDuration + update.profile.baselineCommitDuration, 0.000000001);
            const std::string rawContent = update.document.document->getRawContent();
            XCTAssertEqualObjects(stream.content, @"# Stream\n\nHello **world**");
            XCTAssertEqualObjects([NSString stringWithUTF8String:rawContent.c_str()], @"StreamHello world");
            XCTAssertFalse(update.document.document->findText("Hello world").empty());
            MarklineParam *fullParam = [param copy];
            fullParam.content = stream.content;
            MarklineDocument *full = [MarklineEngine buildDocumentWithParam:fullParam];
            XCTAssertNoThrow(requireSameDocument(update.document.document, full.document));
            [publishedExpectation fulfill];
        }
    }];
    [self waitForExpectations:@[publishedExpectation] timeout:20.0];

    XCTestExpectation *finishedExpectation = [self expectationWithDescription:@"stream finalized"];
    [stream finishWithCompletion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isFinal);
        XCTAssertTrue(update.isPublished);
        XCTAssertEqual(update.profile.parseMode, MarklineStreamParseModeReused);
        XCTAssertEqual(update.profile.parsedBytes, (NSUInteger)0);
        XCTAssertEqual(update.profile.parserDuration, 0.0);
        XCTAssertGreaterThan(update.profile.astCloneDuration, 0.0);
        [finishedExpectation fulfill];
    }];
    [self waitForExpectations:@[finishedExpectation] timeout:20.0];
    XCTAssertTrue(stream.isClosed);

    XCTestExpectation *closedExpectation = [self expectationWithDescription:@"closed stream rejects updates"];
    XCTAssertEqual([stream appendChunk:@"ignored" completion:^(MarklineStreamUpdate *update) {
        XCTAssertEqual(update.status, MarklineStreamRenderStatusClosed);
        [closedExpectation fulfill];
    }], 0ULL);
    [self waitForExpectations:@[closedExpectation] timeout:2.0];
}

- (void)testIOSStreamCoalescesPendingUpdatesAndCompletesEachRequestOnce {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 320.0;
    param.fontSize = 16.0;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *completed = [self expectationWithDescription:@"all stream completions"];
    completed.expectedFulfillmentCount = 40;
    __block NSUInteger publishedCount = 0;
    __block NSUInteger staleCount = 0;
    __block uint64_t latestRevision = 0;
    for (NSUInteger index = 0; index < 40; ++index) {
        NSString *chunk = [NSString stringWithFormat:@"chunk-%lu ", (unsigned long)index];
        latestRevision = [stream appendChunk:chunk completion:^(MarklineStreamUpdate *update) {
            if (update.status == MarklineStreamRenderStatusPublished) {
                publishedCount += 1;
                XCTAssertEqual(update.revision, latestRevision);
            } else if (update.status == MarklineStreamRenderStatusStale) {
                staleCount += 1;
            }
            [completed fulfill];
        }];
    }
    [self waitForExpectations:@[completed] timeout:10.0];
    XCTAssertEqual(publishedCount, static_cast<NSUInteger>(1));
    XCTAssertEqual(staleCount, static_cast<NSUInteger>(39));
    [stream cancel];
}

- (void)testPublishedStreamUpdateReplacesViewSnapshot {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"old selectable content";
    param.maxWidth = 320.0;
    param.fontSize = 16.0;
    MarklineDocument *initialDocument = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:initialDocument];

    XCTestExpectation *published = [self expectationWithDescription:@"stream view snapshot published"];
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    [stream replaceContent:@"# New snapshot\n\nstreamed content" completion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        XCTAssertTrue([view applyStreamUpdate:update]);
        XCTAssertEqualWithAccuracy(view.intrinsicContentSize.height, update.document.document->getDocumentHeight(), 0.01);
        [published fulfill];
    }];
    [self waitForExpectations:@[published] timeout:20.0];
}

- (void)testBasicGrammarLongDocumentPublishesEveryParagraphTransaction {
    NSString *plistPath = [[NSBundle mainBundle] pathForResource:@"markline_basic_grammar" ofType:@"plist"];
    if (!plistPath) plistPath = [[NSBundle bundleForClass:[self class]] pathForResource:@"markline_basic_grammar" ofType:@"plist"];
    NSArray<NSString *> *fixtures = [NSArray arrayWithContentsOfFile:plistPath];
    XCTAssertGreaterThan(fixtures.count, (NSUInteger)21);

    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 390.0;
    param->fontSize = 16.0;
    param->lineHeightMultiple = 1.2;
    param->screenScale = 1.0;
    param->type = 0;
    param->style = 0;
    param->align = md::Align::Left;
    param->enableRTL = true;

    md::PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    md::RenderDocumentBuilder builder(param);
    configureIOSBuilder(builder, param);
    builder.setParagraphLayoutRuntime(createIOSParagraphRuntime("PingFangSC", 16));
    builder.parse([fixtures[21] UTF8String]);
    const std::shared_ptr<md::RenderDocument> publication = builder.buildParsed();
    const std::shared_ptr<const md::RenderTree> tree = publication ? publication->getRenderTree() : nullptr;
    XCTAssertTrue(tree && tree->layoutRoot());

    size_t paragraphCount = 0;
    std::function<void(const md::RenderNode&)> verifyParagraphs = [&](const md::RenderNode& object) {
        if (object.kind() == md::RenderNodeKind::Paragraph) {
            ++paragraphCount;
            const auto& transaction = static_cast<const md::ParagraphRenderNode&>(object).transactionResult();
            XCTAssertTrue(transaction != nullptr, @"paragraph %s has no transaction", object.stableNodeId().c_str());
            if (transaction) {
                const md::ParagraphFragmentProjection projection = md::ParagraphFragmentBuilder::build(*transaction, object.resolvedEnvironment());
                NSMutableArray<NSString *> *issues = [NSMutableArray array];
                for (const md::ParagraphFragmentIssue& issue : projection.issues) {
                    [issues addObject:[NSString stringWithFormat:@"%s[%d,%d]", issue.machineReason.c_str(), issue.sourceRange.start, issue.sourceRange.end]];
                }
                XCTAssertTrue(projection.ready(), @"paragraph %s projection failed: %@", object.stableNodeId().c_str(), [issues componentsJoinedByString:@", "]);
            }
        }
        for (const auto& child : object.children()) {
            if (child) verifyParagraphs(*child);
        }
    };
    verifyParagraphs(*tree->layoutRoot());
    XCTAssertGreaterThan(paragraphCount, static_cast<size_t>(5));
}

- (void)testImageIntrinsicSizeRegistryReplacesPlaceholderAspectRatio {
    md::ResourceSizeRegistry::shared().clear();
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"![wide](https://example.com/intrinsic.png)";
    param.maxWidth = 200.0;
    param.fontSize = 16.0;
    MarklineDocument *placeholder = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(placeholder);
    XCTAssertTrue(placeholder.document->usesResource("https://example.com/intrinsic.png"));
    const auto placeholderPlan = placeholder.document->renderPlan();
    const auto placeholderCommand = std::find_if(placeholderPlan->commands.begin(), placeholderPlan->commands.end(), [](const md::FrameRenderCommand& command) {
        return command.payload.resourceSizing && command.payload.resourceSizing->url == "https://example.com/intrinsic.png";
    });
    XCTAssertTrue(placeholderCommand != placeholderPlan->commands.end());
    if (placeholderCommand == placeholderPlan->commands.end()) return;
    XCTAssertEqualWithAccuracy(placeholderCommand->payload.rect.height, 112.5, 0.5);

    XCTAssertTrue(md::ResourceSizeRegistry::shared().publish("https://example.com/intrinsic.png", {400.0, 200.0, 0.0}));
    MarklineDocument *resolved = [MarklineEngine buildDocumentWithParam:param];
    const auto resolvedPlan = resolved.document->renderPlan();
    const auto resolvedCommand = std::find_if(resolvedPlan->commands.begin(), resolvedPlan->commands.end(), [](const md::FrameRenderCommand& command) {
        return command.payload.resourceSizing && command.payload.resourceSizing->url == "https://example.com/intrinsic.png";
    });
    XCTAssertTrue(resolvedCommand != resolvedPlan->commands.end());
    if (resolvedCommand != resolvedPlan->commands.end()) {
        XCTAssertEqualWithAccuracy(resolvedCommand->payload.rect.width, 200.0, 0.5);
        XCTAssertEqualWithAccuracy(resolvedCommand->payload.rect.height, 100.0, 0.5);
    }
    XCTAssertFalse(md::ResourceSizeRegistry::shared().publish("https://example.com/intrinsic.png", {400.0, 200.0, 0.0}));
    md::ResourceSizeRegistry::shared().clear();
}

- (void)testSelectionCanCrossBlockContainerBoundaryInSourceOrder {
    const std::string content = "Before paragraph.\n\n| Name | Description with enough text to scroll horizontally |\n| --- | --- |\n| Markline | selectable table content that is deliberately wide |\n\nAfter paragraph target.";
    const std::shared_ptr<md::RenderDocument> document = buildIOSSelectionDocument(content, 180.0, 14.0, MarklineAlignLeft);
    XCTAssertTrue(document != nullptr);
    if (!document || !document->getRenderTree()) return;
    const auto& items = document->getRenderTree()->queryIndex();
    const auto tableItem = std::find_if(items.begin(), items.end(), [](const md::FrameRenderItem& item) {
        return !item.blockContainerId.empty() && !item.textData().text.empty() && item.semantic != md::RenderSemantic::ListMarker;
    });
    const int afterOffset = static_cast<int>(content.find("After paragraph target."));
    const auto outsideItem = std::find_if(items.begin(), items.end(), [afterOffset](const md::FrameRenderItem& item) {
        return item.blockContainerId.empty() && item.retainedGlyphRun && item.sourceRange.isValid() &&
            item.sourceRange.start <= afterOffset && item.sourceRange.end > afterOffset;
    });
    XCTAssertTrue(tableItem != items.end());
    XCTAssertTrue(outsideItem != items.end());
    if (tableItem == items.end() || outsideItem == items.end()) return;
    const md::SelectionSnapshot selection = document->resolveSelection(
        tableItem->rect.x + tableItem->rect.width * 0.5, tableItem->rect.y + tableItem->rect.height * 0.5,
        outsideItem->rect.x + outsideItem->rect.width * 0.5, outsideItem->rect.y + outsideItem->rect.height * 0.5, md::SelectionGranularity::Grapheme);
    XCTAssertTrue(selection.valid());
    XCTAssertFalse(selection.startPosition.blockContainerId.empty());
    XCTAssertTrue(selection.endPosition.blockContainerId.empty());
    XCTAssertTrue(std::any_of(selection.fragments.begin(), selection.fragments.end(), [](const md::SelectionFragment& fragment) { return fragment.blockContainerId.empty(); }));
    XCTAssertTrue(std::any_of(selection.fragments.begin(), selection.fragments.end(), [](const md::SelectionFragment& fragment) { return !fragment.blockContainerId.empty(); }));
}

- (void)testStreamCadenceAdaptsAfterExpensiveBuild {
    md::StreamRenderSession session;
    const md::StreamRenderRequest request = session.replace("expensive");
    const md::StreamRenderResult result = session.render(request, [](const std::string&, uint64_t) {
        std::this_thread::sleep_for(std::chrono::milliseconds(45));
        return std::make_shared<md::RenderDocument>();
    });
    XCTAssertEqual(result.status(), md::StreamRenderStatus::Published);
    XCTAssertGreaterThanOrEqual(session.recommendedCoalescingDelayMilliseconds(), 24u);
}

@end

#import <XCTest/XCTest.h>
#include "RenderDocument.h"
#include "RenderPlan.h"
#include "BlockRenderNode.h"
#include "ParagraphRenderNode.h"
#include "BlockContainerMountSpec.h"
#include <memory>

namespace {

std::shared_ptr<const md::RenderTree> publicationTestTree(double height = 20.0) {
    auto root = std::make_unique<md::BlockRenderNode>(md::RenderNodeKind::Document);
    root->setRect({0.0, 0.0, 100.0, height});
    return md::RenderTree::build(std::move(root));
}

class MeasuredPublicationChild final : public md::BlockRenderNode {
public:
    MeasuredPublicationChild() : BlockRenderNode(md::RenderNodeKind::CustomView) {}
    int measures = 0;
    int layouts = 0;
    md::IntrinsicSize measure(const md::MeasureContext&) override {
        ++measures;
        intrinsicSize_ = {12.0, 24.0, 30.0, 22.0, 8.0};
        return intrinsicSize_;
    }
    void layout(const md::LayoutContext&) override {
        ++layouts;
        rect_ = {0.0, 0.0, intrinsicSize_.maxContentWidth, intrinsicSize_.height};
        baseline_ = intrinsicSize_.ascent;
    }
};
}

@interface MarklineRenderPublicationContractXCTest : XCTestCase
@end

@implementation MarklineRenderPublicationContractXCTest
- (void)testCommitReturnsFailureReasonWithoutReplacingPublishedResults {
    md::RenderDocument document;
    auto tree = publicationTestTree();
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    std::string reason = "previous failure";
    XCTAssertTrue(document.commitRenderDocument(plan, tree, nullptr, &reason));
    XCTAssertTrue(reason.empty());
    const auto retained = document.publicationSnapshot();

    plan->publicationReceipt.documentGeneration = plan->documentGeneration + 1;
    const auto expected = plan->validate();
    XCTAssertFalse(expected.ready());
    XCTAssertFalse(document.commitRenderDocument(plan, tree, nullptr, &reason));
    XCTAssertEqual(reason, expected.machineReason);
    XCTAssertTrue(document.publicationSnapshot() == retained);

    plan->publicationReceipt.documentGeneration = plan->documentGeneration;
    auto foreign = publicationTestTree(40.0);
    XCTAssertFalse(document.commitRenderDocument(plan, foreign, nullptr, &reason));
    XCTAssertEqual(reason, std::string("render-tree-plan-mismatch"));
    XCTAssertTrue(document.publicationSnapshot() == retained);
    XCTAssertFalse(document.commitRenderDocument(nullptr, tree, nullptr, &reason));
    XCTAssertEqual(reason, std::string("render-plan-missing"));
    XCTAssertTrue(document.commitRenderDocument(plan, tree, nullptr, &reason));
    XCTAssertTrue(reason.empty());
}

- (void)testForeignTreePlanIsRejectedWithoutReplacingPublication {
    md::RenderDocument document;
    auto first = publicationTestTree();
    auto foreign = publicationTestTree(40.0);
    auto plan = std::make_shared<md::RenderPlan>(first->buildRenderPlan());
    XCTAssertTrue(plan->validate().ready());
    XCTAssertTrue(document.commitRenderDocument(plan, first));
    const auto published = document.renderPlan();
    const auto blockContainers = document.getBlockContainerRenderPlanSplit();
    auto foreignPlan = std::make_shared<md::RenderPlan>(foreign->buildRenderPlan());
    XCTAssertTrue(foreignPlan->validate().ready());
    XCTAssertFalse(document.commitRenderDocument(foreignPlan, first));
    XCTAssertFalse(document.commitRenderDocument(foreignPlan));
    XCTAssertTrue(document.renderPlan() == published);
    XCTAssertTrue(document.getBlockContainerRenderPlanSplit() == blockContainers);
    XCTAssertTrue(document.getRenderTree() == first);
    XCTAssertEqual(document.getDocumentHeight(), 20);
}

- (void)testPlanWithoutTreeProvenanceCannotBePublished {
    md::RenderDocument document;
    auto tree = publicationTestTree();
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    plan->sourceRenderSnapshot.reset();
    XCTAssertTrue(plan->validate().ready());
    XCTAssertFalse(document.commitRenderDocument(plan, tree));
    XCTAssertTrue(document.renderPlan() == nullptr);
}

- (void)testPublicationCopiesPlanAndAllowsSameTreeGenerationUpdate {
    md::RenderDocument document;
    auto tree = publicationTestTree();
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    XCTAssertFalse(document.commitRenderDocument(plan));
    XCTAssertTrue(document.commitRenderDocument(plan, tree));
    auto published = document.renderPlan();
    XCTAssertTrue(published.get() != plan.get());
    plan->commands.clear();
    plan->documentGeneration = 999;
    XCTAssertEqual(published->commands.size(), size_t(1));
    XCTAssertEqual(published->documentGeneration, uint64_t(0));
    XCTAssertTrue(published->validate().ready());
    auto next = std::make_shared<md::RenderPlan>(*published);
    next->documentGeneration = 1;
    next->publicationReceipt.documentGeneration = 1;
    XCTAssertTrue(document.commitRenderDocument(next));
    XCTAssertEqual(document.renderPlan()->documentGeneration, uint64_t(1));
    XCTAssertEqual(document.getMainRenderPlan()->documentGeneration, uint64_t(1));
}

- (void)testReceiptGenerationMustMatchPlan {
    auto tree = publicationTestTree();
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    plan->documentGeneration = 4;
    plan->publicationReceipt.documentGeneration = 3;
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::PublicationReceiptMismatch);
    md::RenderDocument document;
    XCTAssertFalse(document.commitRenderDocument(plan, tree));
    plan->publicationReceipt.documentGeneration = 4;
    XCTAssertTrue(document.commitRenderDocument(plan, tree));
}

- (void)testMixedContentWithoutRuntimeKeepsTransactionPublicationGate {
    for (auto type : {md::InlineItemType::InlineImage, md::InlineItemType::InlineCustomView}) {
        for (bool spacing : {false, true}) {
            md::ParagraphRenderNode paragraph(spacing);
            md::InlineItem text;
            text.text = "mixed";
            md::InlineItem attachment;
            attachment.type = type;
            paragraph.setInlineItems({text, attachment});
            auto child = std::make_unique<MeasuredPublicationChild>();
            auto* probe = child.get();
            paragraph.appendChild(std::move(child));
            md::MeasureContext context;
            context.constraints.maxWidth = 100.0;
            XCTAssertTrue(paragraph.requiresTransactionLayout());
            const auto measured = paragraph.measure(context);
            XCTAssertEqual(probe->measures, 0);
            XCTAssertEqualWithAccuracy(measured.height, 0.0, 0.0001);
            XCTAssertFalse(paragraph.usesTransactionLayout());
            paragraph.layout(context);
            XCTAssertEqual(probe->layouts, 0);
            XCTAssertEqualWithAccuracy(paragraph.rect().height, measured.height, 0.0001);
            XCTAssertEqualWithAccuracy(paragraph.baseline(), measured.ascent, 0.0001);
            XCTAssertEqualWithAccuracy(paragraph.rect().width, 100.0, 0.0001);
            const auto again = paragraph.measure(context);
            paragraph.layout(context);
            XCTAssertEqualWithAccuracy(again.height, measured.height, 0.0001);
            XCTAssertEqualWithAccuracy(paragraph.rect().height, measured.height, 0.0001);
        }
    }
}

- (void)testTextOnlyWithoutRuntimeKeepsTransactionPublicationGate {
    auto paragraph = std::make_unique<md::ParagraphRenderNode>();
    md::InlineItem text;
    text.text = "transaction required";
    paragraph->setInlineItems({text});
    md::MeasureContext context;
    context.constraints.maxWidth = 100.0;
    XCTAssertTrue(paragraph->requiresTransactionLayout());
    XCTAssertEqual(paragraph->measure(context).height, 0.0);
    paragraph->layout(context);
    auto tree = md::RenderTree::build(std::move(paragraph));
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    XCTAssertFalse(plan->validate().ready());
    md::RenderDocument document;
    XCTAssertFalse(document.commitRenderDocument(plan, tree));
}
@end

#import <XCTest/XCTest.h>
#include "StreamMarkdownDocument.h"
#include "RenderDocumentBuilder.h"
#include "ImageSyntaxNode.h"
#include "LiSyntaxNode.h"
#include "OlSyntaxNode.h"
#include "TextSyntaxNode.h"
#include "CustomElementSyntaxNode.h"
#include "View_iOS.h"
#include "ImageSyntaxNode.h"
#include "CustomElementView.h"
#include "View_iOS.h"
#include <functional>
#include <new>
#include <typeinfo>

@interface MarklineStreamAstIsolationTests : XCTestCase
@end

@implementation MarklineStreamAstIsolationTests

- (void)testSameContentCreatesIndependentSemanticSnapshot {
    auto param = std::make_shared<md::MLBuildParam>();
    md::RenderDocumentBuilder builder(param);
    md::StreamMarkdownDocument stream;
    const std::string content = "# Heading\n\n3) first\n4) second\n\nTail";
    const auto first = stream.prepare(content, builder);
    XCTAssertTrue(stream.commit(first));
    const auto second = stream.prepare(content, builder);
    XCTAssertEqual(second.profile.mode, md::StreamParseMode::Reused);
    XCTAssertEqual(second.profile.parsedBytes, size_t(0));
    std::function<void(const std::shared_ptr<md::SyntaxNode>&, const std::shared_ptr<md::SyntaxNode>&)> check;
    check = [&](const auto& previous, const auto& current) {
        XCTAssertNotEqual(previous.get(), current.get());
        const auto* previousNode = previous.get();
        const auto* currentNode = current.get();
        XCTAssertTrue(typeid(*previousNode) == typeid(*currentNode));
        XCTAssertEqual(previous->stableNodeId(), current->stableNodeId());
        XCTAssertTrue(previous->mAttributes == current->mAttributes);
        XCTAssertEqual(previous->getSourceRange().start, current->getSourceRange().start);
        XCTAssertEqual(previous->getSourceRange().end, current->getSourceRange().end);
        XCTAssertEqual(previous->mChildren.size(), current->mChildren.size());
        for (size_t index = 0; index < previous->mChildren.size(); ++index) {
            XCTAssertEqual(previous->mChildren[index]->getParent().lock().get(), previous.get());
            XCTAssertEqual(current->mChildren[index]->getParent().lock().get(), current.get());
            check(previous->mChildren[index], current->mChildren[index]);
        }
    };
    check(first.root, second.root);
    const auto oldHeadingId = first.root->mChildren[0]->stableNodeId();
    second.root->buildSpecNode();
    second.root->mChildren[0]->setName("changed");
    second.root->finalizeSubtreeIdentity();
    XCTAssertEqual(first.root->mChildren[0]->getName(), std::string("h1"));
    XCTAssertEqual(first.root->mChildren[0]->stableNodeId(), oldHeadingId);
}

- (void)testCommitBaselineSurvivesCallerAndBuilderMutation {
    md::RenderDocumentBuilder builder(std::make_shared<md::MLBuildParam>());
    md::StreamMarkdownDocument stream;
    const std::string content = "# Heading\n\nStable paragraph\n\nTail";
    auto first = stream.prepare(content, builder);
    const auto originalHeadingId = first.root->mChildren[0]->stableNodeId();
    XCTAssertTrue(stream.commit(first));
    first.root->mChildren[0]->setName("caller mutation");
    builder.parsedRootNode()->replaceChildren({});
    const auto same = stream.prepare(content, builder);
    XCTAssertEqual(same.profile.mode, md::StreamParseMode::Reused);
    XCTAssertEqual(same.root->mChildren.size(), size_t(3));
    XCTAssertEqual(same.root->mChildren[0]->getName(), std::string("h1"));
    XCTAssertEqual(same.root->mChildren[0]->stableNodeId(), originalHeadingId);
    const auto grown = stream.prepare(content + " grows", builder);
    XCTAssertEqual(grown.profile.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(grown.profile.reusedAstBlockCount, size_t(2));
    XCTAssertLessThan(grown.profile.parsedBytes, grown.profile.inputBytes);
    XCTAssertEqual(grown.root->mChildren[0]->getName(), std::string("h1"));
}

- (void)testParameterSnapshotsRefreshWithoutReparsingStableImages {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320;
    param->fontSize = 16;
    md::RenderDocumentBuilder builder(param);
    md::StreamMarkdownDocument stream;
    const std::string content = "![alt](https://example.com/image.png)\n\nStable\n\nTail";
    const auto findImage = [](const std::shared_ptr<md::SyntaxNode>& root) {
        std::function<std::shared_ptr<md::ImageSyntaxNode>(const std::shared_ptr<md::SyntaxNode>&)> find;
        find = [&](const auto& node) -> std::shared_ptr<md::ImageSyntaxNode> {
            if (auto image = std::dynamic_pointer_cast<md::ImageSyntaxNode>(node)) return image;
            for (const auto& child : node->mChildren) if (auto image = find(child)) return image;
            return nullptr;
        };
        return find(root);
    };
    const auto first = stream.prepare(content, builder);
    XCTAssertTrue(stream.commit(first));
    const auto oldImage = findImage(first.root);
    XCTAssertTrue(oldImage != nullptr);
    if (!oldImage) return;
    param->maxWidth = 180;
    param->fontSize = 22;
    const auto same = stream.prepare(content, builder);
    XCTAssertEqual(same.profile.mode, md::StreamParseMode::Reused);
    const auto sameImage = findImage(same.root);
    XCTAssertNotEqual(oldImage->mBuildParam.get(), sameImage->mBuildParam.get());
    XCTAssertEqual(sameImage->mBuildParam->maxWidth, 180.0);
    XCTAssertEqual(sameImage->mBuildParam->fontSize, 22.0);
    const auto grown = stream.prepare(content + " grows", builder);
    XCTAssertEqual(grown.profile.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(findImage(grown.root)->mBuildParam->maxWidth, 180.0);
    XCTAssertEqual(oldImage->mBuildParam->maxWidth, 320.0);
    XCTAssertEqual(oldImage->mBuildParam->fontSize, 16.0);
}

- (void)testImageWithoutInitialConfigurationReceivesIsolatedBuildSnapshot {
    auto image = std::make_shared<md::ImageSyntaxNode>("img", std::map<std::string, std::string>{{"src", "https://example.com/image.png"}});
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 180.0;
    auto copy = std::dynamic_pointer_cast<md::ImageSyntaxNode>(image->cloneWithBuildParam(param));
    XCTAssertTrue(copy != nullptr);
    XCTAssertTrue(image->mBuildParam == nullptr);
    XCTAssertTrue(copy->mBuildParam != nullptr);
    if (!copy || !copy->mBuildParam) return;
    XCTAssertNotEqual(copy->mBuildParam.get(), param.get());
    param->maxWidth = 320.0;
    XCTAssertEqual(copy->mBuildParam->maxWidth, 180.0);
    auto another = std::dynamic_pointer_cast<md::ImageSyntaxNode>(copy->clone());
    XCTAssertNotEqual(copy->mBuildParam.get(), another->mBuildParam.get());
    XCTAssertEqual(another->mBuildParam->maxWidth, 180.0);
}

- (void)testParserGenerationInvalidatesSameContentAndAppendReuse {
    auto param = std::make_shared<md::MLBuildParam>();
    md::RenderDocumentBuilder builder(param);
    md::StreamMarkdownDocument stream;
    std::string content = "Stable\n\nTail";
    const std::vector<std::function<void()>> setters = {
        [&] { builder.setBuildParam(param); },
        [&] { builder.setCustomNodeFactory({}); },
        [&] { builder.setCustomHtmlTagPredicate({}); },
        [&] { builder.setExtensionOptions(md::MarkdownExtensionOptions{}); }
    };
    for (const auto& setter : setters) {
        const auto first = stream.prepare(content, builder);
        XCTAssertTrue(stream.commit(first));
        setter();
        const auto changed = stream.prepare(content, builder);
        XCTAssertEqual(changed.profile.mode, md::StreamParseMode::FullFallback);
        XCTAssertEqual(changed.profile.fallbackReason, std::string("parser-configuration-changed"));
        XCTAssertNotEqual(changed.parserGeneration, first.parserGeneration);
        XCTAssertTrue(stream.commit(changed));
        setter();
        content += " grows";
        const auto appended = stream.prepare(content, builder);
        XCTAssertEqual(appended.profile.mode, md::StreamParseMode::FullFallback);
        XCTAssertEqual(appended.profile.fallbackReason, std::string("parser-configuration-changed"));
    }
}

- (void)testListSpecConstructionDoesNotRewriteSemanticListState {
    auto list = std::make_shared<md::OlSyntaxNode>("ol", std::map<std::string, std::string>{{"start", "7"}, {"delimiter", ")"}});
    auto item = std::make_shared<md::LiSyntaxNode>("li", std::map<std::string, std::string>{});
    item->index = 42;
    item->orderDelimiter = ":";
    item->addChild(std::make_shared<md::TextSyntaxNode>("item", std::map<std::string, std::string>{}));
    list->addChild(item);
    list->finalizeSubtreeIdentity();
    const auto attributes = item->mAttributes;
    const auto identity = item->stableNodeId();
    XCTAssertTrue(list->buildSpecNode() != nullptr);
    XCTAssertTrue(list->buildSpecNode() != nullptr);
    XCTAssertEqual(item->index, 42);
    XCTAssertEqual(item->orderDelimiter, std::string(":"));
    XCTAssertTrue(item->mAttributes == attributes);
    XCTAssertEqual(item->stableNodeId(), identity);
}

- (void)testIOSClonesKeepConcreteTypeAndOwnConfiguration {
    auto image = std::make_shared<md::ImageSyntaxNode>("img", std::map<std::string, std::string>{}, std::make_shared<md::MLBuildParam>());
    image->mBuildParam->maxWidth = 100.0;
    const auto clonedImage = std::dynamic_pointer_cast<md::ImageSyntaxNode>(image->clone());
    XCTAssertTrue(clonedImage != nullptr);
    XCTAssertNotEqual(clonedImage->mBuildParam.get(), image->mBuildParam.get());
    clonedImage->mBuildParam->maxWidth = 12.0;
    XCTAssertEqual(image->mBuildParam->maxWidth, 100.0);
    md::CustomElementRequest request; request.key = md::CustomElementKey::customTag("custom");
    md::CustomElementRegistry registry;
    auto custom = std::make_shared<md::CustomElementSyntaxNode>(registry.snapshot(), request);
    custom->mAttributes["key"] = "before";
    const auto copiedCustom = std::dynamic_pointer_cast<md::CustomElementSyntaxNode>(custom->clone());
    XCTAssertTrue(copiedCustom != nullptr);
    copiedCustom->mAttributes["key"] = "after";
    XCTAssertEqual(custom->mAttributes["key"], std::string("before"));
}

- (void)testCustomAttachmentBuildKeepsMeasurementsOutOfSemanticNodes {
    class Provider final : public md::CustomElementProvider {
    public:
        std::function<md::CustomElementPreparation(const md::CustomElementRequest&)> prepareBlock;
        md::CustomElementPreparation prepare(const md::CustomElementRequest& request, const md::CustomElementLayoutContext&) const override { return prepareBlock(request); }
    };
    auto provider = std::make_shared<Provider>();
    NSUInteger layouts = 0, mounts = 0;
    auto *mountCount = &mounts;
    NSMutableArray<NSDictionary *> *layoutInfo = [NSMutableArray array];
    provider->prepareBlock = [&](const md::CustomElementRequest& request) {
        ++layouts;
        NSDictionary *info = @{@"id": @"first", @"content": [NSString stringWithUTF8String:request.body.c_str()]};
        [layoutInfo addObject:info];
        ViewRenderBlock factory = ^UIView *(NSDictionary *attributes, double width, double height, double depth) {
            XCTAssertEqualObjects(attributes[@"content"], @"body");
            ++(*mountCount);
            return [[UIView alloc] initWithFrame:CGRectMake(0, 0, width, height + depth)];
        };
        auto product = std::make_shared<md::PreparedCustomElement>();
        product->size = {24, 12, 3};
        product->hostedView = std::make_shared<md::View_iOS>(24, 12, 3, factory, info);
        return md::CustomElementPreparation{md::CustomElementStatus::Ready, product};
    };
    md::CustomElementRegistry registry;
    registry.registerProvider(md::CustomElementKey::customTag("custom"), provider);
    md::CustomElementRequest request; request.key = md::CustomElementKey::customTag("custom"); request.attributes = {{"id", "first"}};
    auto custom = std::make_shared<md::CustomElementSyntaxNode>(registry.snapshot(), request);
    custom->addChild(std::make_shared<md::TextSyntaxNode>("body", std::map<std::string, std::string>{}));
    custom->finalizeSubtreeIdentity();
    const auto identity = custom->stableNodeId();
    const auto attributes = custom->mAttributes;
    const auto before = md::buildInlineItems(*custom);
    auto first = custom->buildSpecNode()->buildRenderNode();
    auto second = custom->buildSpecNode()->buildRenderNode();
    XCTAssertEqual(layouts, 0u);
    md::MeasureContext context; context.constraints.maxWidth = 240;
    first->measure(context); second->measure(context);
    XCTAssertEqual(layouts, 2u);
    XCTAssertEqual(mounts, 0u);
    XCTAssertTrue(custom->mAttributes == attributes);
    XCTAssertEqual(custom->stableNodeId(), identity);
    XCTAssertNotEqual(layoutInfo[0], layoutInfo[1]);
    for (const auto* node : {first.get(), second.get()}) {
        XCTAssertEqualWithAccuracy(node->intrinsicSize().maxContentWidth, 24, 0.001);
        XCTAssertEqualWithAccuracy(node->intrinsicSize().height, 15, 0.001);
        XCTAssertEqualWithAccuracy(node->intrinsicSize().descent, 3, 0.001);
    }
    const auto after = md::buildInlineItems(*custom);
    XCTAssertEqual(before.size(), size_t(1));
    XCTAssertEqual(after.size(), before.size());
    if (!before.empty() && !after.empty()) {
        XCTAssertEqual(after[0].width, before[0].width);
        XCTAssertEqual(after[0].height, before[0].height);
        XCTAssertEqual(after[0].depth, before[0].depth);
    }
    custom.reset();
    XCTAssertTrue(first->platformView()->getNativeView() != nullptr);
    XCTAssertTrue(second->platformView()->getNativeView() != nullptr);
    XCTAssertEqual(mounts, 2u);
}

@end

#import <XCTest/XCTest.h>
#include "RenderDocument.h"
#include "RenderPlan.h"
#include "BlockRenderNode.h"

@interface MarklineMissingPublicationReceiptXCTest : XCTestCase
@end

@implementation MarklineMissingPublicationReceiptXCTest
- (void)testNonzeroPlanGenerationRejectsZeroReceiptGeneration {
    auto root = std::make_unique<md::BlockRenderNode>(md::RenderNodeKind::Document);
    root->setRect({0.0, 0.0, 100.0, 20.0});
    auto tree = md::RenderTree::build(std::move(root));
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    XCTAssertEqual(plan->documentGeneration, uint64_t(0));
    XCTAssertFalse(plan->publicationReceipt.hasProvenance());
    XCTAssertTrue(plan->validate().ready());
    md::RenderDocument document;
    XCTAssertTrue(document.commitRenderDocument(plan, tree));
    const auto published = document.publicationSnapshot();

    plan->documentGeneration = 4;
    XCTAssertFalse(plan->publicationReceipt.hasProvenance());
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::PublicationReceiptMismatch);
    XCTAssertFalse(document.commitRenderDocument(plan, tree));
    XCTAssertTrue(document.publicationSnapshot() == published);

    plan->publicationReceipt.documentGeneration = 4;
    XCTAssertTrue(plan->validate().ready());
    XCTAssertTrue(document.commitRenderDocument(plan, tree));

    plan->documentGeneration = 0;
    XCTAssertEqual(plan->validate().status, md::RenderPlanValidationStatus::MissingDocumentGeneration);
}
@end
#import <XCTest/XCTest.h>
#include "RenderDocument.h"
#include "RenderPlan.h"
#include "BlockRenderNode.h"
#include "BlockContainerMountSpec.h"
#include <atomic>
#include <thread>
#include <type_traits>
#include <utility>

static_assert(std::is_same<decltype(std::declval<const md::RenderDocument&>().publicationSnapshot()),
    std::shared_ptr<const md::RenderDocument::PublishedRenderDocument>>::value,
    "Publication must be exposed through a const shared snapshot");
static_assert(std::is_same<decltype(std::declval<md::RenderDocument&>().getRenderTree()), std::shared_ptr<const md::RenderTree>>::value,
    "Published trees must remain const even on a mutable document");
static_assert(std::is_same<decltype(std::declval<const md::RenderNode&>().children().front()), const md::RenderNode*>::value,
    "Const tree traversal must not expose mutable descendants");
static_assert(std::is_same<decltype(std::declval<const md::RenderNode&>().children()[0]->children().front()), const md::RenderNode*>::value,
    "Nested const traversal must preserve constness");

namespace {

std::shared_ptr<const md::RenderTree> atomicPublicationTestTree(double width, double height) {
    auto root = std::make_unique<md::BlockRenderNode>(md::RenderNodeKind::Document);
    root->setRect({0.0, 0.0, width, height});
    return md::RenderTree::build(std::move(root));
}

std::shared_ptr<md::RenderPlan> atomicPublicationTestPlan(const std::shared_ptr<const md::RenderTree>& tree, uint64_t generation) {
    auto plan = std::make_shared<md::RenderPlan>(tree->buildRenderPlan());
    plan->documentGeneration = generation;
    plan->publicationReceipt.documentGeneration = generation;
    return plan;
}
}

@interface MarklinePublicationSnapshotXCTest : XCTestCase
@end

@implementation MarklinePublicationSnapshotXCTest
- (void)testStagedTextTransfersOwnedStorageAndKeepsPublishedSnapshotsIndependent {
    const auto tree = atomicPublicationTestTree(100, 20);
    md::RenderDocument document;
    std::string raw(4096, 'r');
    std::string source = "**" + raw + "**" + u8"😀";
    const auto expectedRaw = raw;
    const auto expectedSource = source;
    const size_t firstBoundary = source.size() - std::string(u8"😀").size();
    document.setRawContent(raw);
    document.setSourceContent(source, firstBoundary);
    raw.assign("caller changed raw"); source.assign("caller changed source");
    XCTAssertTrue(document.commitRenderDocument(atomicPublicationTestPlan(tree, 1), tree));
    const auto first = document.publicationSnapshot();
    XCTAssertEqual(first->rawContent, expectedRaw);
    XCTAssertEqual(first->sourceContent, expectedSource);
    XCTAssertEqual(first->presentationSourceEnd, firstBoundary);

    std::string ownedRaw(8192, 'v'); ownedRaw.append("\0tail", 5);
    std::string ownedSource = "# " + ownedRaw + "![waiting";
    const auto movedRawText = ownedRaw;
    const auto movedSourceText = ownedSource;
    const auto* rawBytes = ownedRaw.data();
    const auto* sourceBytes = ownedSource.data();
    const size_t secondBoundary = ownedSource.size() - 9;
    document.setRawContent(std::move(ownedRaw));
    document.setSourceContent(std::move(ownedSource), secondBoundary);
    ownedRaw.assign("moved caller changed raw"); ownedSource.assign("moved caller changed source");
    XCTAssertTrue(document.commitRenderDocument(atomicPublicationTestPlan(tree, 2), tree));
    const auto second = document.publicationSnapshot();
    XCTAssertEqual(second->rawContent.data(), rawBytes);
    XCTAssertEqual(second->sourceContent.data(), sourceBytes);
    XCTAssertEqual(second->rawContent, movedRawText);
    XCTAssertEqual(second->sourceContent, movedSourceText);
    XCTAssertEqual(second->presentationSourceEnd, secondBoundary);
    XCTAssertEqual(document.getPresentationSourceEnd(), static_cast<int64_t>(secondBoundary));
    XCTAssertEqual(first->rawContent, expectedRaw);
    XCTAssertEqual(first->sourceContent, expectedSource);

    document.setSourceContent({}, 0);
    XCTAssertTrue(document.commitRenderDocument(atomicPublicationTestPlan(tree, 3), tree));
    XCTAssertTrue(document.getSourceContent().empty());
    XCTAssertEqual(document.getPresentationSourceEnd(), int64_t(-1));
    XCTAssertEqual(second->sourceContent, movedSourceText);
}

- (void)testPlainMainPlanSharesOnlyTheIsolatedPublicationAndSurvivesReplacement {
    auto first = atomicPublicationTestTree(100, 20);
    auto caller = atomicPublicationTestPlan(first, 1);
    md::RenderDocument document;
    md::RenderBuildMetrics metrics;
    XCTAssertTrue(document.commitRenderDocument(caller, first, &metrics));
    auto main = document.getMainRenderPlan();
    auto retained = document.publicationSnapshot();
    XCTAssertEqual(main, retained->plan);
    XCTAssertNotEqual(main.get(), caller.get());
    XCTAssertTrue(document.getBlockContainerRenderPlanSplit() == nullptr);
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(metrics.copiedCommandCount, caller->commands.size());
#endif
    caller->commands.clear(); caller->documentGeneration = 99;
    XCTAssertFalse(main->commands.empty());
    XCTAssertEqual(main->documentGeneration, 1u);
    auto next = atomicPublicationTestTree(200, 40);
    XCTAssertTrue(document.commitRenderDocument(atomicPublicationTestPlan(next, 2), next));
    XCTAssertNotEqual(main, document.getMainRenderPlan());
    XCTAssertEqual(main->documentGeneration, 1u);
    XCTAssertEqual(main->sourceRenderSnapshot, first->renderSnapshot());
}

- (void)testExclusivelyOwnedPlanMovesIntoPublicationWithoutCommandCopy {
    const auto tree = atomicPublicationTestTree(200, 40);
    md::RenderPlan plan = *atomicPublicationTestPlan(tree, 1);
    const auto* commands = plan.commands.data();
    const size_t count = plan.commands.size();
    md::RenderBuildMetrics metrics;
    md::RenderDocument document;
    XCTAssertTrue(document.commitRenderDocument(std::move(plan), tree, &metrics));
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(metrics.copiedCommandCount, uint64_t(0));
#endif
    const auto retained = document.renderPlan();
    XCTAssertEqual(retained->commands.data(), commands);
    XCTAssertEqual(retained->commands.size(), count);
    XCTAssertEqual(retained->sourceRenderSnapshot, tree->renderSnapshot());
    plan.commands.clear();
    XCTAssertEqual(retained->commands.size(), count);

    auto otherTree = atomicPublicationTestTree(300, 60);
    auto mismatched = *atomicPublicationTestPlan(otherTree, 2);
    XCTAssertFalse(document.commitRenderDocument(std::move(mismatched), tree));
    XCTAssertEqual(document.renderPlan(), retained);
}

- (void)testPublicationSwitchesBetweenBlockContainerAndDirectMainPlans {
    auto plain = buildIOSSelectionDocument("plain", 200, 16, MarklineAlignNatural);
    auto code = buildIOSSelectionDocument("```cpp\nint first = 123456789; // long long long code\n```", 200, 16, MarklineAlignNatural);
    XCTAssertTrue(plain && code);
    if (!plain || !code) return;
    md::RenderDocument document;
    for (auto source : {plain, code, plain}) {
        XCTAssertTrue(document.commitRenderDocument(source->renderPlan(), source->getRenderTree()));
        auto publication = document.publicationSnapshot();
        if (source == plain) {
            XCTAssertTrue(publication->blockContainers == nullptr);
            XCTAssertEqual(document.getMainRenderPlan(), publication->plan);
        } else {
            XCTAssertTrue(publication->blockContainers != nullptr);
            if (publication->blockContainers) {
                XCTAssertFalse(publication->blockContainers->containers.empty());
                XCTAssertTrue(document.getMainRenderPlan().get() == &publication->blockContainers->mainPlan);
            }
        }
        CapturingBlockContainerTarget target;
        document.mountBlockContainers(target);
        XCTAssertEqual(target.containers.size(), source == plain ? 0u : 1u);
    }
}

- (void)testStagedSourceCannotChangePublishedSelection {
    const auto document = buildIOSSelectionDocument("alpha beta", 320.0, 16.0, MarklineAlignNatural);
    const auto next = buildIOSSelectionDocument("gamma delta", 320.0, 16.0, MarklineAlignNatural);
    XCTAssertTrue(document && next);
    if (!document || !next) return;
    const auto retained = document->publicationSnapshot();
    const auto selectAll = [](const md::RenderDocument& value) {
        const double y = value.getRenderTree()->layoutRoot()->baseline() * 0.5;
        return value.resolveSelection(0.0, y, 10000.0, y, md::SelectionGranularity::Grapheme).selectedText;
    };
    XCTAssertTrue(retained->sourceContent == "alpha beta");
    document->setSourceContent("gamma delta");
    document->setRawContent("next raw content");
    XCTAssertTrue(document->publicationSnapshot() == retained);
    XCTAssertTrue(document->getSourceContent() == "alpha beta");
    XCTAssertTrue(document->getRawContent() == retained->rawContent);
    XCTAssertTrue(selectAll(*document) == "alpha beta");
    XCTAssertFalse(document->commitRenderDocument(next->renderPlan(), retained->tree));
    XCTAssertTrue(document->publicationSnapshot() == retained);
    XCTAssertTrue(document->getSourceContent() == "alpha beta");
    XCTAssertTrue(document->commitRenderDocument(next->renderPlan(), next->getRenderTree()));
    XCTAssertTrue(document->getSourceContent() == "gamma delta");
    XCTAssertTrue(document->getRawContent() == "next raw content");
    XCTAssertTrue(selectAll(*document) == "gamma delta");
    XCTAssertTrue(retained->sourceContent == "alpha beta");
    const auto current = document->publicationSnapshot();
    document->setSourceContent("");
    document->setRawContent("");
    XCTAssertTrue(document->getSourceContent() == "gamma delta");
    XCTAssertTrue(document->commitRenderDocument(current->plan));
    XCTAssertTrue(document->getSourceContent().empty());
    XCTAssertTrue(document->getRawContent().empty());
    XCTAssertTrue(current->sourceContent == "gamma delta");
}

- (void)testPublicationSnapshotRetainsOnePublicationAcrossReplacementAndDestruction {
    std::shared_ptr<const md::RenderDocument::PublishedRenderDocument> retained;
    auto first = atomicPublicationTestTree(100.0, 20.0);
    {
        md::RenderDocument document;
        const md::RenderDocument& readOnly = document;
        XCTAssertTrue(readOnly.publicationSnapshot() == nullptr);
        XCTAssertTrue(document.getRenderTree() == nullptr);
        XCTAssertTrue(readOnly.getRenderTree() == nullptr);
        XCTAssertTrue(document.renderPlan() == nullptr);
        XCTAssertTrue(document.getMainRenderPlan() == nullptr);
        XCTAssertTrue(document.getBlockContainerRenderPlanSplit() == nullptr);
        XCTAssertEqual(document.getDocumentWidth(), 0);
        XCTAssertEqual(document.getDocumentHeight(), 0);
        XCTAssertTrue(document.commitRenderDocument(atomicPublicationTestPlan(first, 1), first));
        retained = readOnly.publicationSnapshot();
        XCTAssertTrue(retained != nullptr);
        if (!retained) return;
        XCTAssertTrue(readOnly.publicationSnapshot() == retained);
        XCTAssertTrue(document.getRenderTree() == retained->tree);
        XCTAssertTrue(readOnly.getRenderTree() == retained->tree);
        XCTAssertTrue(document.renderPlan() == retained->plan);
        XCTAssertTrue(document.getBlockContainerRenderPlanSplit() == retained->blockContainers);
        XCTAssertTrue(retained->blockContainers == nullptr);
        XCTAssertTrue(document.getMainRenderPlan() == retained->plan);
        auto second = atomicPublicationTestTree(200.0, 40.0);
        auto nextPlan = atomicPublicationTestPlan(second, 2);
        XCTAssertFalse(document.commitRenderDocument(nextPlan, first));
        XCTAssertTrue(document.publicationSnapshot() == retained);
        XCTAssertTrue(document.commitRenderDocument(nextPlan, second));
        XCTAssertTrue(document.publicationSnapshot() != retained);
        XCTAssertEqual(document.getDocumentWidth(), 200);
        XCTAssertEqual(document.getDocumentHeight(), 40);
    }
    XCTAssertTrue(retained->tree == first);
    XCTAssertTrue(retained->plan->sourceRenderSnapshot == first->renderSnapshot());
    XCTAssertEqual(retained->plan->documentGeneration, uint64_t(1));
    XCTAssertTrue(retained->blockContainers == nullptr);
    XCTAssertEqual(retained->tree->layoutRoot()->rect().height, 20.0);
}

- (void)testPublicationSnapshotKeepsTreePlanAndBlockContainersCoherentDuringConcurrentCommits {
    md::RenderDocument document;
    auto first = atomicPublicationTestTree(100.0, 20.0);
    auto second = atomicPublicationTestTree(200.0, 40.0);
    auto firstPlan = atomicPublicationTestPlan(first, 1);
    auto secondPlan = atomicPublicationTestPlan(second, 2);
    document.setSourceContent("first source");
    document.setRawContent("first raw");
    XCTAssertTrue(document.commitRenderDocument(firstPlan, first));
    std::atomic<bool> start{false};
    std::atomic<bool> writesSucceeded{true};
    std::thread writer([&] {
        while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
        for (int index = 0; index < 1000; ++index) {
            const bool useFirst = index % 2 == 0;
            document.setSourceContent(useFirst ? "first source" : "second source");
            document.setRawContent(useFirst ? "first raw" : "second raw");
            if (!document.commitRenderDocument(useFirst ? firstPlan : secondPlan, useFirst ? first : second)) {
                writesSucceeded.store(false);
            }
        }
    });
    bool coherent = true;
    start.store(true, std::memory_order_release);
    for (int index = 0; index < 2000; ++index) {
        const auto snapshot = document.publicationSnapshot();
        if (!snapshot || !snapshot->tree || !snapshot->plan) {
            coherent = false;
            continue;
        }
        const bool isFirst = snapshot->tree == first;
        const uint64_t generation = isFirst ? 1 : 2;
        coherent = coherent && (isFirst || snapshot->tree == second) &&
            snapshot->plan->sourceRenderSnapshot == snapshot->tree->renderSnapshot() &&
            snapshot->blockContainers == nullptr &&
            snapshot->plan->documentGeneration == generation &&
            snapshot->sourceContent == (isFirst ? "first source" : "second source") &&
            snapshot->rawContent == (isFirst ? "first raw" : "second raw") &&
            snapshot->plan->layoutWidth == (isFirst ? 100.0 : 200.0);
        const int width = document.getDocumentWidth();
        const int height = document.getDocumentHeight();
        coherent = coherent && (width == 100 || width == 200) && (height == 20 || height == 40);
    }
    writer.join();
    XCTAssertTrue(writesSucceeded.load());
    XCTAssertTrue(coherent);
}
@end

#include "ParagraphLayoutRuntime.h"

#import <XCTest/XCTest.h>

using namespace md;

static ParagraphLayoutTransactionRequest cacheRequest() {
    ParagraphLayoutTransactionRequest request;
    request.transactionId = "options-isolation";
    request.items = {InlineItem::textRun("abcdef", {0, 6})};
    request.fontFamily = "fixture";
    request.fontSize = 10;
    request.fontGeneration = 1;
    request.generation = 1;
    request.maxWidth = 2;
    request.lineHeight = 18;
    return request;
}

static auto cacheProvider(double advance, bool committed, int& calls) {
    return [advance, committed, &calls](const InlineItem& item, const FontFallbackRuntimeOptions& options) {
        ++calls;
        FontFallbackRuntimeResult result;
        result.ready = true;
        result.bidiSourceMapReady = true;
        result.fontFallbackCommitReady = true;
        result.fontIdentityReady = true;
        result.committedShapingTransactionCount = committed ? 1 : 0;
        result.abortedShapingTransactionCount = committed ? 0 : 1;
        FontFallbackRuntimeRun run;
        run.textEnd = item.text.size();
        run.sourceRange = item.sourceRange;

        auto shaping = std::make_shared<HarfBuzzAdapterResult>();
        shaping->retainedFont.cacheKey = "fixture";
        shaping->shapedRun = FallbackTextShaper([advance](int32_t) { return advance; }).shape(item, options.shaperOptions);
        run.shaping = std::move(shaping);
        result.runs.push_back(std::move(run));
        return result;
    };
}

@interface MarklineParagraphCacheOptionsXCTest : XCTestCase
@end

@implementation MarklineParagraphCacheOptionsXCTest

- (void)testHanPunctuationBatchingPreservesIndependentRunGlyphs {
    const auto blobProvider = md::PlatformFontProvider::blobProvider();
    const auto nativeCoverage = md::PlatformFontProvider::coverageProvider();
    const uint64_t generation = md::PlatformFontProvider::currentGeneration();
    const std::vector<std::string> sources = {
        "中文，标点。“引号”与《书名》；括号（内容）。",
        "《中文》、１２３，标点…中文——内容。",
        "中文 ❤︎，☀︎，👩‍💻；中文"
    };
    for (const std::string family : {"PingFangSC", "System", "Menlo"}) {
        for (int size : {14, 18}) for (int style : {md::Font::PLAIN, md::Font::BOLD, md::Font::ITALIC}) {
            md::FontFallbackRuntimeOptions options;
            options.platform = md::PlatformFontBridgeKind::IOSCoreText;
            options.fontGeneration = generation;
            options.shaperOptions.fontName = family;
            options.shaperOptions.fontSize = size;
            options.shaperOptions.fontStyle = style;
            options.fallbackOptions = md::FontFallbackOptions::fromShapingOptions(options.shaperOptions);
            const auto coverage = [&](const md::PlatformFontCoverageRequest& input) {
                auto request = input;
                request.font.kind = options.platform;
                request.font.fontGeneration = generation;
                return nativeCoverage(request);
            };
            md::FontFallbackRuntime runtime(blobProvider, nativeCoverage);
            for (const auto& source : sources) {
                const auto original = md::FontFallbackResolverResult::resolvePlan(source, options.fallbackOptions, coverage, {100, 100 + static_cast<int>(source.size())});
                std::vector<md::GlyphPaintSpan> expected;
                double origin = 0.0;
                for (const auto& run : original.plan.runs) {
                    auto shaping = options.shaperOptions;
                    shaping.fontName = run.font.familyName;
                    shaping.fontSize = run.font.fontSize;
                    shaping.fontStyle = run.font.fontStyle;
                    md::PlatformFontBridgeRequest request;
                    request.kind = options.platform; request.familyName = run.font.familyName;
                    request.fontSize = run.font.fontSize; request.fontStyle = run.font.fontStyle;
                    request.fontGeneration = generation;
                    md::HarfBuzzAdapterOptions adapter;
                    adapter.script = md::UnicodeTextPreparer::scriptName(run.script);
                    adapter.sourceRange = run.sourceRange;
                    const auto result = md::HarfBuzzShaperAdapter::shape(source.substr(run.textStart, run.textEnd - run.textStart), shaping,
                        md::PlatformFontBridge::harfBuzzRequest(request), [&](const md::HarfBuzzFontRequest&) { return blobProvider(request); }, adapter);
                    XCTAssertTrue(result.usedRealShaper);
                    const auto paint = md::GlyphRunPaintContract::build(result.shapedRun, shaping, origin, 0.0);
                    expected.insert(expected.end(), paint.glyphs.begin(), paint.glyphs.end());
                    origin += result.shapedRun.advanceX;
                }
                const auto result = runtime.shapeParagraph(md::InlineItem::textRun(source, {100, 100 + static_cast<int>(source.size())}), options);
                XCTAssertTrue(result.ready, @"family=%s size=%d style=%d", family.c_str(), size, style);
                size_t index = 0;
                double x = 0.0;
                for (const auto& run : result.runs) for (size_t glyph = 0; glyph < run.shapingResult().shapedRun.glyphs.size(); ++glyph) {
                    const auto& actual = run.shapingResult().shapedRun.glyphs[glyph];
                    if (index >= expected.size()) { XCTFail(@"extra glyph"); break; }
                    const auto& reference = expected[index++];
                    const auto range = run.glyphSourceRange(glyph);
                    XCTAssertEqual(actual.glyphId, reference.glyphId);
                    XCTAssertEqual(range.start, reference.sourceRange.start); XCTAssertEqual(range.end, reference.sourceRange.end);
                    XCTAssertEqualWithAccuracy(x + actual.xOffset, reference.x, 1e-8);
                    XCTAssertEqualWithAccuracy(actual.yOffset, reference.y, 1e-8);
                    XCTAssertEqualWithAccuracy(actual.xAdvance, reference.xAdvance, 1e-8);
                    x += actual.xAdvance;
                }
                XCTAssertEqual(index, expected.size());
                XCTAssertEqualWithAccuracy(x, origin, 1e-8);
                XCTAssertLessThanOrEqual(result.runs.size(), original.plan.runs.size());
            }
        }
    }
}

- (void)testExplicitShapingPolicyKeepsHanRunBoundaries {
    const auto coverageProvider = md::PlatformFontProvider::coverageProvider();
    md::FontFallbackRuntimeOptions options;
    options.platform = md::PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = md::PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "PingFangSC";
    options.shaperOptions.fontSize = 14; options.shaperOptions.fontStyle = md::Font::PLAIN;
    options.fallbackOptions = md::FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    const std::string source = "中文，标点。";
    auto coverage = [&](const md::PlatformFontCoverageRequest& input) {
        auto request = input; request.font.kind = options.platform; request.font.fontGeneration = options.fontGeneration;
        return coverageProvider(request);
    };
    const auto reference = md::FontFallbackResolverResult::resolvePlan(source, options.fallbackOptions, coverage, {0, static_cast<int>(source.size())});
    XCTAssertGreaterThan(reference.plan.runs.size(), static_cast<size_t>(1));
    for (bool explicitLanguage : {false, true}) {
        options.shaperOptions.language = explicitLanguage ? "zh" : "";
        options.shaperOptions.features.clear();
        if (!explicitLanguage) { md::OpenTypeFeature feature; feature.tag = "kern"; feature.enabled = false; options.shaperOptions.features.push_back(feature); }
        md::FontFallbackRuntime runtime(md::PlatformFontProvider::blobProvider(), coverageProvider);
        const auto result = runtime.shapeParagraph(md::InlineItem::textRun(source, {0, static_cast<int>(source.size())}), options);
        XCTAssertTrue(result.ready);
        XCTAssertEqual(result.runs.size(), reference.plan.runs.size());
        for (size_t i = 0; i < std::min(result.runs.size(), reference.plan.runs.size()); ++i) {
            XCTAssertEqual(result.runs[i].textStart, reference.plan.runs[i].textStart);
            XCTAssertEqual(result.runs[i].textEnd, reference.plan.runs[i].textEnd);
            XCTAssertEqual(result.runs[i].script, reference.plan.runs[i].script);
        }
    }
}

- (void)testLayoutFallbackPlanMatchesDetailedCoverageWithoutRetainingDiagnostics {
    TextShaperOptions shaping;
    shaping.fontSize = 14;
    auto options = FontFallbackOptions::fromShapingOptions(shaping);
    options.primaryFont.familyName = "Long primary font for full and layout result parity";
    options.fallbackFont.familyName = "Long fallback font for full and layout result parity";
    options.fallbackFont.fontStyle = 2;
    options.emojiFont.familyName = "Long emoji font for full and layout result parity";
    options.emojiFont.fontSize = 20;
    const std::vector<std::string> texts = {
        "", u8"ASCII 中文 😀??", u8"a\u0301 🇨🇳 👨‍👩‍👧‍👦?",
        u8"العربية עברית हिन्दी?", u8"☀\uFE0E ☀\uFE0F 👍🏽 1️⃣?", std::string("a\xff?", 3)
    };
    for (const auto& text : texts) for (bool hasProvider : {false, true}) for (bool hasSource : {false, true}) {
        std::vector<PlatformFontCoverageRequest> fullCalls, layoutCalls;
        const auto provider = [&](std::vector<PlatformFontCoverageRequest>& calls) -> PlatformFontCoverageProvider {
            if (!hasProvider) return {};
            return [&calls, &options](const PlatformFontCoverageRequest& request) {
                calls.push_back(request);
                PlatformFontCoverageResult value;
                value.covered = request.codePoint != '?' && request.font.familyName == options.fallbackFont.familyName;
                if (value.covered) value.resolvedFamilyName = "resolved " + request.font.familyName;
                return value;
            };
        };
        const SourceRange source = hasSource ? SourceRange{100, 100 + static_cast<int>(text.size())} : SourceRange();
        const auto full = FontFallbackResolverResult::resolve(text, options, provider(fullCalls), source);
        const auto layout = FontFallbackResolverResult::resolvePlan(text, options, provider(layoutCalls), source);
        XCTAssertEqual(full.codePoints.size(), decodeUtf8(text).size());
        XCTAssertTrue(layout.codePoints.empty());
        const size_t missing = hasProvider ? static_cast<size_t>(std::count(text.begin(), text.end(), '?')) : 0;
        XCTAssertEqual(full.missingGlyphCount, missing);
        XCTAssertEqual(layout.missingGlyphCount, missing);
        XCTAssertEqual(full.usedCoverageProvider, layout.usedCoverageProvider);
        XCTAssertEqual(fullCalls.size(), layoutCalls.size());
        for (size_t i = 0; i < std::min(fullCalls.size(), layoutCalls.size()); ++i) {
            const auto& a = fullCalls[i]; const auto& b = layoutCalls[i];
            XCTAssertEqual(a.codePoint, b.codePoint); XCTAssertEqual(a.script, b.script);
            XCTAssertEqual(a.font.familyName, b.font.familyName);
            XCTAssertEqual(a.font.fontStyle, b.font.fontStyle); XCTAssertEqual(a.font.fontSize, b.font.fontSize);
        }
        XCTAssertEqual(full.plan.runs.size(), layout.plan.runs.size());
        for (size_t i = 0; i < std::min(full.plan.runs.size(), layout.plan.runs.size()); ++i) {
            const auto& a = full.plan.runs[i]; const auto& b = layout.plan.runs[i];
            XCTAssertEqual(a.textStart, b.textStart); XCTAssertEqual(a.textEnd, b.textEnd);
            XCTAssertEqual(a.sourceRange.start, b.sourceRange.start); XCTAssertEqual(a.sourceRange.end, b.sourceRange.end);
            XCTAssertTrue(a.script == b.script && a.font.role == b.font.role);
            XCTAssertEqual(a.font.familyName, b.font.familyName);
            XCTAssertEqual(a.font.fontStyle, b.font.fontStyle); XCTAssertEqual(a.font.fontSize, b.font.fontSize);
        }
        for (const auto& point : full.codePoints) XCTAssertFalse(point.attemptedChain.empty());
    }
}

- (void)testLoadedFaceCoverageMatchesNativeGlyphsAcrossStylesAndLanguages {
    for (const std::string family : {"PingFangSC", "System", "Menlo"}) {
        for (int size : {14, 18}) for (int style : {Font::PLAIN, Font::BOLD, Font::ITALIC}) {
            for (const std::string language : {"", "zh"}) {
                FontFallbackRuntimeOptions options;
                options.platform = PlatformFontBridgeKind::IOSCoreText;
                options.fontGeneration = PlatformFontProvider::currentGeneration();
                options.shaperOptions.fontName = family;
                options.shaperOptions.fontSize = size;
                options.shaperOptions.fontStyle = style;
                options.shaperOptions.language = language;
                options.fallbackOptions = FontFallbackOptions::fromShapingOptions(options.shaperOptions);
                options.maxFallbackPlanCacheEntries = 0;
                options.maxCoverageCacheEntries = 0;
                options.maxShapingCacheEntries = 0;
                FontFallbackRuntime reference(PlatformFontProvider::blobProvider(), PlatformFontProvider::coverageProvider());
                FontFallbackRuntime candidate(PlatformFontProvider::blobProvider(), PlatformFontProvider::coverageProvider(), FontCoveragePolicy::LoadedFaceThenProvider);
                for (const std::string source : {"中文，标点。“引号”123 office", "中文 ❤︎，☀︎，👩‍💻；中文", "English مرحبا かな 한글 中文"}) {
                    const auto item = InlineItem::textRun(source, {100, 100 + static_cast<int>(source.size())});
                    const auto warm = candidate.shapeParagraph(item, options);
                    const auto expected = reference.shapeParagraph(item, options);
                    const auto actual = candidate.shapeParagraph(item, options);
                    XCTAssertTrue(warm.ready && expected.ready && actual.ready, @"%s %d %d %s", family.c_str(), size, style, language.c_str());
                    XCTAssertEqual(actual.runs.size(), expected.runs.size());
                    for (size_t run = 0; run < std::min(actual.runs.size(), expected.runs.size()); ++run) {
                        const auto& a = actual.runs[run]; const auto& b = expected.runs[run];
                        XCTAssertEqual(a.stableFontId(), b.stableFontId());
                        XCTAssertEqual(a.script, b.script); XCTAssertEqual(a.direction, b.direction);
                        const auto& ag = a.shapingResult().shapedRun.glyphs;
                        const auto& bg = b.shapingResult().shapedRun.glyphs;
                        XCTAssertEqual(ag.size(), bg.size());
                        for (size_t i = 0; i < std::min(ag.size(), bg.size()); ++i) {
                            XCTAssertEqual(ag[i].glyphId, bg[i].glyphId);
                            XCTAssertEqual(ag[i].xOffset, bg[i].xOffset); XCTAssertEqual(ag[i].yOffset, bg[i].yOffset);
                            XCTAssertEqual(ag[i].xAdvance, bg[i].xAdvance); XCTAssertEqual(ag[i].yAdvance, bg[i].yAdvance);
                            XCTAssertEqual(a.glyphSourceRange(i).start, b.glyphSourceRange(i).start);
                            XCTAssertEqual(a.glyphSourceRange(i).end, b.glyphSourceRange(i).end);
                        }
                    }
                }
            }
        }
    }
}

- (void)testLoadedFaceCoveragePreservesCustomProviderByDefault {
    const auto native = PlatformFontProvider::coverageProvider();
    size_t calls = 0;
    PlatformFontCoverageProvider provider = [&](const PlatformFontCoverageRequest& request) {
        ++calls;
        auto result = native(request);
        if (request.codePoint == 'B') result.resolvedFamilyName = "Courier";
        return result;
    };
    FontFallbackRuntime runtime(PlatformFontProvider::blobProvider(), provider);
    FontFallbackRuntimeOptions options;
    options.platform = PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "Helvetica";
    options.shaperOptions.fontSize = 14;
    options.fallbackOptions = FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    options.maxFallbackPlanCacheEntries = 0;
    options.maxCoverageCacheEntries = 0;
    const auto first = runtime.shapeParagraph(InlineItem::textRun("A", {0, 1}), options);
    const size_t before = calls;
    const auto second = runtime.shapeParagraph(InlineItem::textRun("B", {100, 101}), options);
    XCTAssertTrue(first.ready && second.ready);
    XCTAssertGreaterThan(calls, before);
    XCTAssertEqual(second.runs.size(), size_t(1));
    if (second.runs.size() == 1) {
        XCTAssertEqual(second.runs.front().font.familyName, std::string("Courier"));
        XCTAssertEqual(second.runs.front().sourceRange.start, 100);
    }
}

- (void)testLoadedFaceCoverageHonorsCacheBudgetsAndGeneration {
    size_t calls = 0;
    const auto native = PlatformFontProvider::coverageProvider();
    PlatformFontCoverageProvider provider = [&](const PlatformFontCoverageRequest& request) { ++calls; return native(request); };
    FontFallbackRuntime runtime(PlatformFontProvider::blobProvider(), provider, FontCoveragePolicy::LoadedFaceThenProvider);
    FontFallbackRuntimeOptions options;
    options.platform = PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "Helvetica";
    options.shaperOptions.fontSize = 14;
    options.fallbackOptions = FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    options.maxFallbackPlanCacheEntries = 0;
    options.maxCoverageCacheEntries = 0;
    auto shape = [&](const char* text) { return runtime.shapeParagraph(InlineItem::textRun(text, {0, 1}), options); };
    XCTAssertTrue(shape("A").ready);
    const size_t warmed = calls;
    XCTAssertGreaterThan(warmed, size_t(0));
    XCTAssertTrue(shape("B").ready);
    XCTAssertEqual(calls, warmed); // A resident, matching face answers positive coverage.
    options.maxBlobCacheEntries = 0;
    XCTAssertTrue(shape("C").ready);
    XCTAssertGreaterThan(calls, warmed);
    options.maxBlobCacheEntries = 64;
    XCTAssertTrue(shape("D").ready);
    const size_t reloaded = calls;
    XCTAssertTrue(shape("E").ready);
    XCTAssertEqual(calls, reloaded);
    options.maxBlobCacheBytes = 0;
    XCTAssertTrue(shape("F").ready);
    XCTAssertGreaterThan(calls, reloaded);
    options.maxBlobCacheBytes = 64 * 1024 * 1024;
    XCTAssertTrue(shape("G").ready);
    const size_t oldGeneration = calls;
    ++options.fontGeneration;
    XCTAssertTrue(shape("H").ready);
    XCTAssertGreaterThan(calls, oldGeneration);
    const size_t newGeneration = calls;
    XCTAssertTrue(shape("I").ready);
    XCTAssertEqual(calls, newGeneration);
    options.shaperOptions.language = "en";
    XCTAssertTrue(shape("J").ready);
    XCTAssertGreaterThan(calls, newGeneration);
    const size_t newLanguage = calls;
    XCTAssertTrue(shape("K").ready);
    XCTAssertEqual(calls, newLanguage);
    runtime.clearCaches();
    XCTAssertTrue(shape("L").ready);
    XCTAssertGreaterThan(calls, newLanguage);
}

- (void)testLoadedFaceCoverageIsConcurrentAndFollowsRetainedLifetime {
    PlatformFontBridgeRequest request;
    request.kind = PlatformFontBridgeKind::IOSCoreText;
    request.familyName = "Helvetica";
    request.fontStyle = Font::PLAIN;
    request.fontSize = 14;
    request.fontGeneration = PlatformFontProvider::currentGeneration();
    auto blob = PlatformFontProvider::blobProvider()(request);
    auto face = blob.face ? blob.face : (blob.backing ? adapters::makeHarfBuzzFaceFromData(blob.backing, blob.faceIndex)
        : adapters::makeHarfBuzzFace(blob.sharedData, blob.faceIndex));
    XCTAssertTrue(face != nullptr);
    std::weak_ptr<const adapters::HarfBuzzFace> weak = face;
    std::atomic<bool> valid{true};
    std::vector<std::thread> workers;
    for (int thread = 0; thread < 8; ++thread) workers.emplace_back([face, &valid] {
        for (int pass = 0; pass < 1024; ++pass) {
            if (!adapters::harfBuzzFaceCoversCodePoint(face, 'A') ||
                adapters::harfBuzzFaceCoversCodePoint(face, 0x10ffff) ||
                adapters::harfBuzzFaceCoversCodePoint(face, -1)) valid.store(false);
        }
    });
    for (auto& worker : workers) worker.join();
    workers.clear();
    XCTAssertTrue(valid.load());
    XCTAssertFalse(weak.expired());
    face.reset();
    XCTAssertFalse(weak.expired()); // Provider cache and source blob still own the face.
    blob = {};
    PlatformFontProvider::clearCache();
    XCTAssertTrue(weak.expired());
}

- (void)testFontFaceReuseFollowsBlobCacheAndRetainedResultLifetime {
    std::weak_ptr<const adapters::HarfBuzzFace> lifetime;
    @autoreleasepool {
    FontFallbackRuntime runtime(PlatformFontProvider::blobProvider(), PlatformFontProvider::coverageProvider());
    FontFallbackRuntimeOptions options;
    options.platform = PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "Helvetica";
    options.shaperOptions.fontSize = 14;
    options.fallbackOptions = FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    auto first = runtime.shapeParagraph(InlineItem::textRun("office", {0, 6}), options);
    auto second = runtime.shapeParagraph(InlineItem::textRun("affine", {10, 16}), options);
    auto hit = runtime.shapeParagraph(InlineItem::textRun("office", {20, 26}), options);
    XCTAssertTrue(first.ready && second.ready && hit.ready);
    XCTAssertEqual(first.runs.size(), size_t(1));
    XCTAssertEqual(second.runs.size(), size_t(1));
    XCTAssertEqual(hit.runs.size(), size_t(1));
    if (first.runs.size() != 1 || second.runs.size() != 1 || hit.runs.size() != 1) return;
    const auto& firstBlob = first.runs.front().shapingResult().retainedFont;
    XCTAssertTrue(firstBlob.face != nullptr);
    XCTAssertTrue(firstBlob.face == second.runs.front().shapingResult().retainedFont.face);
    XCTAssertTrue(firstBlob.face == hit.runs.front().shapingResult().retainedFont.face);
    lifetime = firstBlob.face;
    runtime.clearCaches();
    PlatformFontProvider::clearCache();
    options.fontGeneration = PlatformFontProvider::currentGeneration();
    XCTAssertFalse(lifetime.expired()); // Published/retained results remain usable.
    const auto rebuilt = runtime.shapeParagraph(InlineItem::textRun("office", {0, 6}), options);
    XCTAssertTrue(rebuilt.ready);
    XCTAssertEqual(rebuilt.runs.size(), size_t(1));
    if (rebuilt.runs.size() != 1) return;
    XCTAssertTrue(rebuilt.runs.front().shapingResult().retainedFont.face != firstBlob.face);
    const auto& before = first.runs.front().shapingResult().shapedRun;
    const auto& after = rebuilt.runs.front().shapingResult().shapedRun;
    XCTAssertEqual(before.glyphs.size(), after.glyphs.size());
    for (size_t i = 0; i < std::min(before.glyphs.size(), after.glyphs.size()); ++i) {
        XCTAssertEqual(before.glyphs[i].glyphId, after.glyphs[i].glyphId);
        XCTAssertEqual(before.glyphs[i].xAdvance, after.glyphs[i].xAdvance);
        XCTAssertEqual(before.glyphs[i].sourceRange.start, after.glyphs[i].sourceRange.start);
        XCTAssertEqual(before.glyphs[i].sourceRange.end, after.glyphs[i].sourceRange.end);
    }
    first = {}; second = {}; hit = {};
    } // Drain temporary Objective-C cache-entry references too.
    XCTAssertTrue(lifetime.expired());
}

- (void)testCoverageLookupTracksFontStyleAndSizeAcrossSwitchesAndCacheHits {
    FontFallbackRuntimeOptions options;
    options.platform = PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "System";
    options.shaperOptions.fontSize = 14;
    options.fallbackOptions = FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    options.fallbackOptions.fallbackFont.familyName = "System";
    options.fallbackOptions.fallbackFont.fontStyle = Font::BOLD;
    options.fallbackOptions.emojiFont.familyName = "System";
    options.fallbackOptions.emojiFont.fontStyle = Font::BOLD;
    options.fallbackOptions.emojiFont.fontSize = 20;
    options.maxFallbackPlanCacheEntries = 0;
    std::vector<std::pair<int32_t, int>> calls;
    std::vector<int> sizes;
    const PlatformFontCoverageProvider coverage = [&](const PlatformFontCoverageRequest& request) {
        calls.emplace_back(request.codePoint, request.font.fontStyle);
        sizes.push_back(request.font.fontSize);
        const int expectedStyle = request.codePoint == 'B' || request.codePoint == 'C' ? Font::BOLD : 0;
        PlatformFontCoverageResult value;
        value.covered = request.font.fontStyle == expectedStyle && request.font.fontSize == (request.codePoint == 'C' ? 20 : 14);
        if (value.covered) value.resolvedFamilyName = request.codePoint == 'C' ? "Courier-Bold" : expectedStyle == Font::BOLD ? "Helvetica-Bold" : "Helvetica";
        return value;
    };
    FontFallbackRuntime runtime(PlatformFontProvider::blobProvider(), coverage);
    const auto first = runtime.shapeParagraph(InlineItem::textRun("ABCD", {0, 4}), options);
    XCTAssertTrue(first.ready);
    const std::vector<std::pair<int32_t, int>> expected = {
        {'A', 0}, {'B', 0}, {'B', Font::BOLD}, {'C', 0}, {'C', Font::BOLD}, {'C', Font::BOLD}, {'D', 0}
    };
    XCTAssertTrue(calls == expected);
    XCTAssertTrue(sizes == std::vector<int>({14, 14, 14, 14, 14, 20, 14}));
    const auto second = runtime.shapeParagraph(InlineItem::textRun("DCBA", {100, 104}), options);
    XCTAssertTrue(second.ready);
    XCTAssertTrue(calls == expected);
    XCTAssertTrue(sizes == std::vector<int>({14, 14, 14, 14, 14, 20, 14}));
    XCTAssertGreaterThanOrEqual(runtime.stats().coverageHits, size_t(7));
    XCTAssertEqual(runtime.stats().fallbackPlanHits, size_t(0));
    for (const auto& run : second.runs) {
        XCTAssertGreaterThanOrEqual(run.sourceRange.start, 100);
        XCTAssertLessThanOrEqual(run.sourceRange.end, 104);
    }
}

- (void)testFallbackCandidateReusePreservesCoverageOrderAndOwnedRecords {
    TextShaperOptions shaping;
    shaping.fontSize = 14;
    auto options = FontFallbackOptions::fromShapingOptions(shaping);
    const std::string primary = "Long primary family for ownership checks";
    const std::string fallback = "Long fallback family for ownership checks";
    const std::string emoji = "Long emoji family for ownership checks";
    options.primaryFont.familyName = primary;
    options.fallbackFont.familyName = fallback;
    options.fallbackFont.fontStyle = 2;
    options.emojiFont.familyName = emoji;
    options.emojiFont.fontStyle = 1;
    options.emojiFont.fontSize = 20;
    std::vector<std::pair<int32_t, std::string>> calls;
    std::vector<PlatformFontCoverageRequest> requests;
    const PlatformFontCoverageProvider provider = [&](const PlatformFontCoverageRequest& request) {
        calls.emplace_back(request.codePoint, request.font.familyName);
        requests.push_back(request);
        PlatformFontCoverageResult coverage;
        coverage.covered = request.font.familyName == (request.codePoint == 0x4e2d ? primary : fallback);
        if (coverage.covered) coverage.resolvedFamilyName = "Resolved " + request.font.familyName;
        return coverage;
    };
    std::string text = u8"A中😀ب";
    const auto resolved = FontFallbackResolverResult::resolve(text, options, provider, {100, 110});
    const std::vector<std::pair<int32_t, std::string>> expectedCalls = {
        {0x41, primary}, {0x41, fallback}, {0x4e2d, primary},
        {0x1f600, emoji}, {0x1f600, primary}, {0x1f600, fallback}, {0x628, fallback}
    };
    XCTAssertTrue(calls == expectedCalls);
    const std::vector<std::string> scripts = {"Latn", "Latn", "Hani", "Zsye", "Zsye", "Zsye", "Arab"};
    const std::vector<int> styles = {0, 2, 0, 1, 0, 2, 2};
    const std::vector<int> sizes = {14, 14, 14, 20, 14, 14, 14};
    XCTAssertEqual(requests.size(), scripts.size());
    for (size_t i = 0; i < std::min(requests.size(), scripts.size()); ++i) {
        XCTAssertEqual(requests[i].script, scripts[i]);
        XCTAssertEqual(requests[i].font.fontStyle, styles[i]);
        XCTAssertEqual(requests[i].font.fontSize, sizes[i]);
        XCTAssertTrue(requests[i].font.kind == PlatformFontBridgeKind::Unknown);
        XCTAssertTrue(requests[i].font.language.empty() && requests[i].font.platformFontId.empty());
        XCTAssertEqual(requests[i].font.fontGeneration, uint64_t(0));
    }
    options.primaryFont.familyName.clear();
    options.fallbackFont.familyName.clear();
    options.emojiFont.familyName.clear();
    text.clear();
    XCTAssertEqual(resolved.codePoints.size(), size_t(4));
    XCTAssertEqual(resolved.plan.runs.size(), size_t(4));
    if (resolved.codePoints.size() != 4 || resolved.plan.runs.size() != 4) return;
    const std::vector<size_t> starts = {0, 1, 4, 8};
    const std::vector<size_t> ends = {1, 4, 8, 10};
    const std::vector<std::vector<std::string>> chains = {{primary, fallback}, {primary}, {emoji, primary, fallback}, {fallback}};
    for (size_t index = 0; index < 4; ++index) {
        const auto& point = resolved.codePoints[index];
        XCTAssertTrue(point.covered);
        XCTAssertEqual(point.textStart, starts[index]); XCTAssertEqual(point.textEnd, ends[index]);
        XCTAssertEqual(point.sourceRange.start, 100 + static_cast<int>(starts[index]));
        XCTAssertEqual(point.sourceRange.end, 100 + static_cast<int>(ends[index]));
        XCTAssertEqual(point.attemptedChain.size(), chains[index].size());
        for (size_t candidate = 0; candidate < std::min(point.attemptedChain.size(), chains[index].size()); ++candidate) {
            XCTAssertEqual(point.attemptedChain[candidate].familyName, chains[index][candidate]);
        }
        XCTAssertEqual(point.resolvedFont.familyName, "Resolved " + (index == 1 ? primary : fallback));
        XCTAssertEqual(point.resolvedFont.fontStyle, index == 1 ? 0 : 2);
        XCTAssertEqual(resolved.plan.runs[index].font.familyName, point.resolvedFont.familyName);
        XCTAssertEqual(resolved.plan.runs[index].sourceRange.start, point.sourceRange.start);
        XCTAssertEqual(resolved.plan.runs[index].sourceRange.end, point.sourceRange.end);
    }
}

- (void)testCoverageBridgeAlwaysReturnsTheCallersRequest {
    PlatformFontCoverageRequest request;
    request.codePoint = 0x4e2d;
    request.script = "Hani";
    request.font.familyName = "Long requested family preserved in the result";
    request.font.fontStyle = 2;
    request.font.fontSize = 20;
    const auto result = PlatformFontBridge::resolveCoverage(request, [](const PlatformFontCoverageRequest&) {
        PlatformFontCoverageResult value;
        value.request.font.familyName = "provider-owned stale request";
        value.covered = true;
        value.resolvedFamilyName = "actual provider family";
        return value;
    });
    const auto missing = PlatformFontBridge::resolveCoverage(request, {});
    XCTAssertTrue(result.covered);
    XCTAssertFalse(missing.covered);
    XCTAssertEqual(result.resolvedFamilyName, std::string("actual provider family"));
    for (const auto* value : {&result, &missing}) {
        XCTAssertEqual(value->request.font.familyName, request.font.familyName);
        XCTAssertEqual(value->request.font.fontStyle, 2);
        XCTAssertEqual(value->request.font.fontSize, 20);
        XCTAssertEqual(value->request.codePoint, request.codePoint);
        XCTAssertEqual(value->request.script, request.script);
#if defined(DEBUG) && DEBUG
        XCTAssertFalse(value->diagnostic.empty());
#endif
    }
}

- (void)testAppendingPaintRunsPreservesUnicodeCoordinatesAcrossBufferGrowth {
    const auto shaper = FallbackTextShaper([](int32_t) { return 2.0; });
    const std::string leftText = u8"A😀";
    const std::string rightText = u8"e\u0301BC";
    const std::string text = leftText + rightText;
    const int sourceStart = 10;
    TextShaperOptions options;
    options.fontName = "fixture";
    const auto shaped = shaper.shape(InlineItem::textRun(text, {sourceStart, sourceStart + static_cast<int>(text.size())}), options);
    const auto expected = GlyphRunPaintContract::build(shaped, options, 3, 7);
    std::vector<TextClusterMapping> fullMappings;
    shaped.writeClusterMappings(fullMappings);
    XCTAssertEqual(expected.clusters.size(), fullMappings.size());
    for (size_t i = 0; i < std::min(expected.clusters.size(), fullMappings.size()); ++i) {
        const auto& paint = expected.clusters[i];
        const auto& full = fullMappings[i];
        XCTAssertEqual(paint.utf8Start, full.utf8Start); XCTAssertEqual(paint.utf8End, full.utf8End);
        XCTAssertEqual(paint.glyphStart, full.glyphStart); XCTAssertEqual(paint.glyphEnd, full.glyphEnd);
        XCTAssertEqual(paint.sourceRange.start, full.sourceRange.start); XCTAssertEqual(paint.sourceRange.end, full.sourceRange.end);
    }
    const auto left = GlyphRunPaintContract::build(
        shaper.shape(InlineItem::textRun(leftText, {sourceStart, sourceStart + static_cast<int>(leftText.size())}), options), options, 3, 7);
    const auto right = GlyphRunPaintContract::build(
        shaper.shape(InlineItem::textRun(rightText, {sourceStart + static_cast<int>(leftText.size()), sourceStart + static_cast<int>(text.size())}), options), options, 3 + left.advanceX, 7);
    for (bool reserve : {false, true}) {
        GlyphRunPaintContract actual;
        actual.append(left);
        if (reserve) {
            actual.glyphs.reserve(expected.glyphs.size());
            actual.clusters.reserve(expected.clusters.size());
            actual.textPaint.text.reserve(text.size());
        }
        actual.append(right);
        actual.append(GlyphRunPaintContract());
        XCTAssertEqual(actual.textPaint.text, text);
        XCTAssertEqual(actual.textPaint.fontName, expected.textPaint.fontName);
        XCTAssertEqual(actual.hasResolvedGlyphIds, expected.hasResolvedGlyphIds);
        XCTAssertEqual(actual.advanceX, expected.advanceX);
        XCTAssertEqual(actual.sourceRange.start, expected.sourceRange.start);
        XCTAssertEqual(actual.sourceRange.end, expected.sourceRange.end);
        XCTAssertEqual(actual.glyphs.size(), expected.glyphs.size());
        XCTAssertEqual(actual.clusters.size(), expected.clusters.size());
        for (size_t i = 0; i < std::min(actual.glyphs.size(), expected.glyphs.size()); ++i) {
            const auto& a = actual.glyphs[i]; const auto& b = expected.glyphs[i];
            XCTAssertEqual(a.glyphId, b.glyphId);
            XCTAssertEqual(a.x, b.x); XCTAssertEqual(a.y, b.y); XCTAssertEqual(a.xAdvance, b.xAdvance);
            XCTAssertEqual(a.sourceRange.start, b.sourceRange.start); XCTAssertEqual(a.sourceRange.end, b.sourceRange.end);
        }
        for (size_t i = 0; i < std::min(actual.clusters.size(), expected.clusters.size()); ++i) {
            const auto& a = actual.clusters[i]; const auto& b = expected.clusters[i];
            XCTAssertEqual(a.glyphStart, b.glyphStart); XCTAssertEqual(a.glyphEnd, b.glyphEnd);
            XCTAssertEqual(a.utf8Start, b.utf8Start); XCTAssertEqual(a.utf8End, b.utf8End);
            XCTAssertEqual(a.sourceRange.start, b.sourceRange.start); XCTAssertEqual(a.sourceRange.end, b.sourceRange.end);
        }
    }
}

- (void)testReusablePaintBufferClearsPreviousSourceAndGlyphState {
    const auto shaper = FallbackTextShaper([](int32_t) { return 2.0; });
    auto first = shaper.shape(InlineItem::textRun("AB", {10, 12}), {});
    TextShaperOptions options;
    options.fontName = "first";
    options.fontSize = 12;
    GlyphRunPaintContract paint;
    paint.reset(first, options, 3, 7);
    XCTAssertTrue(paint.hasResolvedGlyphIds);
    const auto published = std::make_shared<const GlyphRunPaintContract>(paint);

    auto unresolved = first;
    unresolved.text = "x";
    unresolved.direction = TextDirection::RightToLeft;
    unresolved.glyphs.resize(1);
    unresolved.glyphs.front().glyphId = 0;
    unresolved.glyphs.front().sourceRange = {};
    unresolved.clusters.resize(1);
    unresolved.clusters.front().textEnd = 1;
    unresolved.clusters.front().glyphEnd = 1;
    unresolved.clusters.front().sourceRange = {};
    options.fontName = "second";
    options.fontSize = 20;
    paint.reset(unresolved, options, 20, 30);
    XCTAssertFalse(paint.hasResolvedGlyphIds);
    XCTAssertFalse(paint.sourceRange.isValid());
    XCTAssertEqual(paint.glyphs.size(), size_t(1));
    XCTAssertEqual(paint.clusters.size(), size_t(1));
    XCTAssertEqual(paint.textPaint.fontName, std::string("second"));
    XCTAssertEqual(paint.textPaint.fontSize, 20);
    XCTAssertEqual(paint.direction, TextDirection::RightToLeft);
    paint.reset(ShapedTextRun(), options, 40, 50);
    XCTAssertTrue(paint.empty() && paint.clusters.empty() && paint.textPaint.text.empty());
    XCTAssertFalse(paint.hasResolvedGlyphIds || paint.sourceRange.isValid());
    const auto final = shaper.shape(InlineItem::textRun("Z", {30, 31}), {});
    paint.reset(final, options, 60, 70);
    XCTAssertTrue(paint.hasResolvedGlyphIds);
    XCTAssertEqual(paint.sourceRange.start, 30);
    XCTAssertEqual(paint.sourceRange.end, 31);
    XCTAssertEqual(paint.glyphs.front().x, 60.0);
    XCTAssertEqual(paint.glyphs.front().y, 70.0);
    XCTAssertEqual(published->textPaint.text, std::string("AB"));
    XCTAssertEqual(published->sourceRange.start, 10);
    XCTAssertEqual(published->sourceRange.end, 12);
    XCTAssertEqual(published->textPaint.fontName, std::string("first"));
}

- (void)testLatinSpacesKeepSegmentedGlyphsPositionsAndSourceRanges {
    PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    struct PositionedGlyph {
        uint32_t id;
        SourceRange source;
        double x, y, advanceX, advanceY;
        std::string font;
    };
    const auto append = [](const FontFallbackRuntimeResult& result, std::vector<PositionedGlyph>& glyphs, double& x, double& y) {
        for (const auto& run : result.runs) {
            double cursorX = x, cursorY = y;
            for (size_t gi = 0; gi < run.shapingResult().shapedRun.glyphs.size(); ++gi) {
                const auto& glyph = run.shapingResult().shapedRun.glyphs[gi];
                glyphs.push_back({glyph.glyphId, run.glyphSourceRange(gi), cursorX + glyph.xOffset, cursorY + glyph.yOffset,
                    glyph.xAdvance, glyph.yAdvance, run.stableFontId()});
                cursorX += glyph.xAdvance;
                cursorY += glyph.yAdvance;
            }
            x += run.shapingResult().shapedRun.advanceX;
            y += run.shapingResult().shapedRun.advanceY;
        }
    };
    FontFallbackRuntime runtime(PlatformFontProvider::blobProvider(), PlatformFontProvider::coverageProvider());
    for (const std::string& family : {"System", "PingFangSC", "Menlo"}) {
        for (bool ligatures : {false, true}) {
            FontFallbackRuntimeOptions options;
            options.platform = PlatformFontBridgeKind::IOSCoreText;
            options.fontGeneration = PlatformFontProvider::currentGeneration();
            options.shaperOptions.fontName = family;
            options.shaperOptions.fontSize = 16;
            options.shaperOptions.features = {{"liga", ligatures}, {"kern", true}};
            options.fallbackOptions = FontFallbackOptions::fromShapingOptions(options.shaperOptions);
            for (const std::string& text : {std::string("office file atlas"), std::string("alpha   beta, gamma delta"),
                    std::string(" leading trailing "), std::string(u8"中文 alpha beta 😀"),
                    std::string("alpha-beta"), std::string(u8"alpha 中 beta"), std::string(u8"alpha 😀 beta")}) {
                const auto item = InlineItem::textRun(text, {100, 100 + static_cast<int>(text.size())});
                const auto raw = FontFallbackResolverResult::resolve(text, options.fallbackOptions, PlatformFontProvider::coverageProvider(), item.sourceRange);
                const auto joined = runtime.shapeParagraph(item, options);
                XCTAssertTrue(joined.ready, @"%s: %s", family.c_str(), text.c_str());
                std::vector<PositionedGlyph> expected, actual;
                double expectedX = 0, expectedY = 0, actualX = 0, actualY = 0;
                for (const auto& run : raw.plan.runs) {
                    const auto part = runtime.shapeParagraph(item.sliceText(run.textStart, run.textEnd), options);
                    XCTAssertTrue(part.ready);
                    append(part, expected, expectedX, expectedY);
                }
                append(joined, actual, actualX, actualY);
                XCTAssertEqual(actual.size(), expected.size());
                XCTAssertEqualWithAccuracy(actualX, expectedX, 1e-6);
                XCTAssertEqualWithAccuracy(actualY, expectedY, 1e-6);
                for (size_t index = 0; index < std::min(actual.size(), expected.size()); ++index) {
                    const auto& a = actual[index];
                    const auto& b = expected[index];
                    XCTAssertEqual(a.id, b.id);
                    XCTAssertEqual(a.font, b.font);
                    XCTAssertEqual(a.source.start, b.source.start);
                    XCTAssertEqual(a.source.end, b.source.end);
                    XCTAssertEqualWithAccuracy(a.x, b.x, 1e-6);
                    XCTAssertEqualWithAccuracy(a.y, b.y, 1e-6);
                    XCTAssertEqualWithAccuracy(a.advanceX, b.advanceX, 1e-6);
                    XCTAssertEqualWithAccuracy(a.advanceY, b.advanceY, 1e-6);
                }
                if (text == "office file atlas") XCTAssertLessThan(joined.runs.size(), raw.plan.runs.size());
                if (text == "alpha-beta" || text == u8"alpha 中 beta" || text == u8"alpha 😀 beta") XCTAssertEqual(joined.runs.size(), raw.plan.runs.size());
            }
        }
    }
}

- (void)testScalarClusterMappingMatchesUnicodePositionsAndKeepsComplexSequences {
    const std::vector<std::string> texts = {
        "a", "\n", u8"中", u8"é", u8"😀", u8"e\u0301", u8"👩‍💻", u8"🇨🇳", "\r\n", "ab",
        std::string("\xff", 1), std::string("\xc0\xaf", 2), ""
    };
    std::vector<TextClusterMapping> reused(7);
    for (const auto& text : texts) {
        ShapedTextRun run;
        run.text = text;
        TextCluster cluster;
        cluster.textEnd = text.size();
        cluster.glyphStart = 2;
        cluster.glyphEnd = 4;
        cluster.sourceRange = {10, 20};
        run.clusters.push_back(cluster);
        const auto positions = UnicodePositionMap::build(text);
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 1) run.clusters.front().textStart = std::min(size_t{1}, text.size());
            const auto& current = run.clusters.front();
            const auto expected = positions.platformRangeForUtf8({static_cast<int>(current.textStart), static_cast<int>(current.textEnd)});
            run.writeClusterMappings(reused);
            const auto& mappings = reused;
            XCTAssertEqual(mappings.size(), size_t{1});
            if (mappings.size() != 1) continue;
            const auto& mapping = mappings.front();
            XCTAssertEqual(mapping.utf8Start, current.textStart);
            XCTAssertEqual(mapping.utf8End, current.textEnd);
            XCTAssertEqual(mapping.utf16Start, expected.iosUtf16Start);
            XCTAssertEqual(mapping.utf16End, expected.iosUtf16End);
            XCTAssertEqual(mapping.scalarStart, expected.scalarStart);
            XCTAssertEqual(mapping.scalarEnd, expected.scalarEnd);
            XCTAssertEqual(mapping.graphemeStart, expected.graphemeStart);
            XCTAssertEqual(mapping.graphemeEnd, expected.graphemeEnd);
            XCTAssertEqual(mapping.glyphStart, size_t{2});
            XCTAssertEqual(mapping.glyphEnd, size_t{4});
            XCTAssertEqual(mapping.sourceRange.start, 10);
            XCTAssertEqual(mapping.sourceRange.end, 20);
        }
    }
}

- (void)testLateTextStylesRebuildAnAlreadyCoalescedProjection {
    int calls = 0;
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    LayoutEnvironment environment;
    environment.constraints.maxWidth = 100;
    environment.fontSize = 14;
    environment.paragraphLayoutRuntime = std::make_shared<ParagraphLayoutRuntime>(executor, options, 1, 1);
    ParagraphRenderNode paragraph(false);
    paragraph.setInlineItems({InlineItem::textRun("abcdef", {10, 16})});
    paragraph.measure(environment);
    paragraph.setRect({0, 0, 100, 24});
    paragraph.prepareFragmentProjection(0, 0, false);
    XCTAssertTrue(paragraph.fragmentProjection() && paragraph.fragmentProjection()->ready());
    if (!paragraph.fragmentProjection()) return;
    XCTAssertEqual(paragraph.fragmentProjection()->retainedRunCount, size_t(1));
    FrameRenderTextRun style;
    style.startByte = 0; style.endByte = 3;
#if defined(DEBUG) && DEBUG
    style.styleToken = "syntax.first";
#endif
    style.hasForegroundColor = true;
    style.foregroundRGBA = 0xff112233;
    paragraph.setTextRuns({style});
    XCTAssertFalse(paragraph.prepareFragmentProjection(0, 0, true));
    XCTAssertTrue(paragraph.fragmentProjection()->ready());
    XCTAssertEqual(paragraph.fragmentProjection()->retainedRunCount, size_t(6));
    const auto snapshot = RenderSnapshot::build(paragraph);
    const auto colored = std::find_if(snapshot->fragments().begin(), snapshot->fragments().end(), [](const FrameRenderItem& fragment) {
        return fragment.hasForegroundColor && fragment.foregroundRGBA == 0xff112233;
    });
    XCTAssertTrue(colored != snapshot->fragments().end());
    if (colored != snapshot->fragments().end()) XCTAssertEqual(colored->textData().text, std::string("abc"));
    XCTAssertEqual(calls, 1);
}

- (void)testClonedParagraphSharesImmutableInputsButSettersStayIndependent {
    InlineItem item = InlineItem::textRun(std::string(512, 'x'), {10,522});
    item.metadata["key"] = "original";
    ParagraphRenderNode original({item}, true);
    auto cloned = original.clone();
    auto* paragraph = dynamic_cast<ParagraphRenderNode*>(cloned.get());
    XCTAssertTrue(paragraph != nullptr);
    if (!paragraph) return;
    XCTAssertEqual(paragraph->inlineItems().data(), original.inlineItems().data());
    auto replacement = paragraph->inlineItems();
    replacement.front().text = "changed";
    replacement.front().metadata["key"] = "changed";
    paragraph->setInlineItems(std::move(replacement));
    XCTAssertNotEqual(paragraph->inlineItems().data(), original.inlineItems().data());
    XCTAssertEqual(original.inlineItems().front().text, item.text);
    XCTAssertEqual(original.inlineItems().front().metadata.at("key"), std::string("original"));
    XCTAssertEqual(paragraph->inlineItems().front().text, std::string("changed"));
}

- (void)testEarlyCoalescingPreservesEachGlyphAndRejectsBadInteriorSourceMapping {
    int calls = 0;
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    ParagraphLayoutRuntime runtime(executor, options, 1, 1);
    auto request = cacheRequest();
    request.items = {InlineItem::textRun("abcdef", {10, 16})};
    request.maxWidth = 3;
    const auto transaction = runtime.execute(request);
    XCTAssertTrue(transaction && transaction->ready());
    if (!transaction || !transaction->ready()) return;
    const auto separate = ParagraphFragmentBuilder::build(*transaction, LayoutEnvironment(), 37, 91);
    const auto coalesced = ParagraphFragmentBuilder::build(*transaction, LayoutEnvironment(), 37, 91, true);
    XCTAssertTrue(separate.ready() && coalesced.ready());
    XCTAssertEqual(separate.retainedRunCount, size_t(6));
    XCTAssertEqual(coalesced.retainedRunCount, size_t(2));
    XCTAssertEqual(coalesced.glyphCount, separate.glyphCount);
    std::vector<GlyphPaintSpan> original, combined;
    for (const auto& fragment : separate.fragments) if (fragment.retainedGlyphRun) {
        const auto& glyphs = fragment.retainedGlyphRun->glyphs;
        original.insert(original.end(), glyphs.begin(), glyphs.end());
    }
    for (const auto& fragment : coalesced.fragments) if (fragment.retainedGlyphRun) {
        const auto& glyphs = fragment.retainedGlyphRun->glyphs;
        combined.insert(combined.end(), glyphs.begin(), glyphs.end());
        XCTAssertEqual(fragment.retainedGlyphRun->textPaint.text, fragment.textData().text);
    }
    XCTAssertEqual(combined.size(), original.size());
    for (size_t index = 0; index < std::min(combined.size(), original.size()); ++index) {
        XCTAssertEqual(combined[index].glyphId, original[index].glyphId);
        XCTAssertEqual(combined[index].x, original[index].x);
        XCTAssertEqual(combined[index].y, original[index].y);
        XCTAssertEqual(combined[index].xAdvance, original[index].xAdvance);
        XCTAssertEqual(combined[index].sourceRange.start, original[index].sourceRange.start);
        XCTAssertEqual(combined[index].sourceRange.end, original[index].sourceRange.end);
    }
    auto corrupted = *transaction;
    auto& middle = corrupted.paragraphFrame.lines.front().children[1];
    auto badRun = std::make_shared<ShapedTextRun>(middle.shapedText());
    for (auto& glyph : badRun->glyphs) glyph.sourceRange = {100, 101};
    for (auto& cluster : badRun->clusters) cluster.sourceRange = {100, 101};
    middle.item.shapedText = std::move(badRun);
    middle.item.shapedClusterIndex = std::numeric_limits<size_t>::max();
    const auto rejected = ParagraphFragmentBuilder::build(corrupted, LayoutEnvironment(), 37, 91, true);
    XCTAssertFalse(rejected.ready());
    XCTAssertTrue(std::any_of(rejected.issues.begin(), rejected.issues.end(), [](const ParagraphFragmentIssue& issue) {
        return issue.kind == ParagraphFragmentIssueKind::SourceRangeMismatch;
    }));
}

- (void)testPlainParagraphCoalescesCommandsWithoutDiscardingSourceGeometry {
    MarklineParam *param = [MarklineParam new];
    param.content = [@"x" stringByPaddingToLength:256 withString:@"x" startingAtIndex:0];
    param.maxWidth = 4096;
    param.fontSize = 14;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertTrue(document.document != nullptr);
    if (!document.document) return;
    const auto plan = document.document->renderPlan();
    XCTAssertTrue(plan && !plan->requiresFallback);
    if (!plan) return;
    const ParagraphRenderNode* paragraph = nullptr;
    std::function<void(const RenderNode&)> findParagraph = [&](const RenderNode& node) {
        if (!paragraph) paragraph = dynamic_cast<const ParagraphRenderNode*>(&node);
        for (const auto* child : node.children()) if (child) findParagraph(*child);
    };
    findParagraph(*document.document->getRenderTree()->layoutRoot());
    XCTAssertTrue(paragraph && paragraph->fragmentProjection());
    if (!paragraph || !paragraph->fragmentProjection()) return;
    const auto cached = paragraph->fragmentProjection();
    XCTAssertEqual(cached->retainedRunCount, size_t(1));
    size_t commands = 0, clusters = 0, glyphs = 0;
    for (const auto& command : plan->commands) {
        if (command.type != FrameRenderCommandType::DrawText) continue;
        ++commands;
        const auto run = command.payload.retainedGlyphRun;
        XCTAssertTrue(run != nullptr);
        if (!run) continue;
        XCTAssertEqual(run.get(), cached->fragments.front().retainedGlyphRun.get());
        for (const auto& cluster : run->clusters) {
            XCTAssertEqual(cluster.sourceRange.start, static_cast<int>(clusters));
            XCTAssertEqual(cluster.sourceRange.end, static_cast<int>(clusters + 1));
            XCTAssertEqual(cluster.utf8Start, clusters);
            XCTAssertEqual(cluster.glyphStart, clusters);
            XCTAssertEqual(cluster.glyphEnd, clusters + 1);
            ++clusters;
        }
        glyphs += run->glyphs.size();
        for (size_t index : {size_t(0), size_t(127), size_t(255)}) {
            if (index >= run->glyphs.size()) continue;
            const auto& glyph = run->glyphs[index];
            const double x = glyph.x + glyph.xAdvance * 0.25;
            const double y = command.payload.rect.y + command.payload.rect.height * 0.5;
            const auto selection = document.document->resolveSelection(x, y, x, y, SelectionGranularity::Grapheme);
            XCTAssertTrue(selection.valid());
            XCTAssertEqual(selection.sourceRange.start, static_cast<int>(index));
            XCTAssertEqual(selection.sourceRange.end, static_cast<int>(index + 1));
            XCTAssertEqual(selection.selectedText, std::string("x"));
        }
        if (!run->glyphs.empty()) {
            XCTAssertEqualWithAccuracy(run->glyphs.front().x, command.payload.rect.x, 0.00001);
            XCTAssertEqualWithAccuracy(run->glyphs.back().x + run->glyphs.back().xAdvance,
                command.payload.rect.x + command.payload.rect.width, 0.00001);
        }
    }
    XCTAssertEqual(commands, size_t(1));
    XCTAssertEqual(clusters, size_t(256));
    XCTAssertEqual(glyphs, size_t(256));
}

- (void)testBatchedClusterStorageRetainsDistinctSlotsAndEntityMappings {
    auto item = InlineItem::textRun("a&😀", {100, 112});
    item.textSourceRanges = {{100,101}, {101,106}, {106,112}, {106,112}, {106,112}, {106,112}};
    auto run = FallbackTextShaper([](int32_t) { return 2.0; }).shape(item, {});
    auto storage = std::make_shared<std::vector<ShapedTextRun>>(run.clusters.size());
    std::vector<InlineItem> items;
    for (size_t i = 0; i < run.clusters.size(); ++i) {
        auto slot = std::shared_ptr<ShapedTextRun>(storage, &(*storage)[i]);
        auto actual = run.itemForCluster(item, run.clusters[i], slot);
        auto expected = run.itemForCluster(item, run.clusters[i]);
        XCTAssertEqual(actual.text, expected.text);
        XCTAssertEqual(actual.sourceRange.start, expected.sourceRange.start);
        XCTAssertEqual(actual.sourceRange.end, expected.sourceRange.end);
        XCTAssertEqual(actual.shapedText->advanceX, expected.shapedText->advanceX);
        XCTAssertEqual(actual.shapedText->glyphs.size(), expected.shapedText->glyphs.size());
        for (size_t g = 0; g < actual.shapedText->glyphs.size(); ++g) {
            XCTAssertEqual(actual.shapedText->glyphs[g].sourceRange.start, actual.sourceRange.start);
            XCTAssertEqual(actual.shapedText->glyphs[g].sourceRange.end, actual.sourceRange.end);
        }
        items.push_back(std::move(actual));
    }
    XCTAssertEqual(items.size(), size_t(3));
    const auto first = items.front().shapedText;
    const auto last = items.back().shapedText;
    XCTAssertFalse(first.owner_before(last));
    XCTAssertFalse(last.owner_before(first));
    XCTAssertNotEqual(first.get(), last.get());
    storage.reset(); run = {}; item = {}; items.clear();
    XCTAssertEqual(first->text, std::string("a"));
    XCTAssertEqual(last->text, std::string("😀"));
    XCTAssertEqual(last->clusters.front().sourceRange.start, 106);
    XCTAssertEqual(last->clusters.front().sourceRange.end, 112);
}

- (void)testSplitClusterPayloadsRemainValidAfterTemporaryRunsAndItemsAreReleased {
    auto item = InlineItem::textRun(std::string(128, 'x'), {100, 228});
    auto run = FallbackTextShaper([](int32_t) { return 2.0; }).shape(item, {});
    auto items = run.splitInlineItem(item);
    XCTAssertEqual(items.size(), size_t(128));
    if (items.size() != 128) return;
    const auto first = items.front().shapedText;
    const auto last = items.back().shapedText;
    const auto directFirst = run.itemForCluster(item, run.clusters.front()).shapedText;
    const auto directLast = run.itemForCluster(item, run.clusters.back()).shapedText;
    run = {};
    item = {};
    items.clear();
    XCTAssertTrue(first && last && first.get() != last.get());
    if (!first || !last) return;
    XCTAssertEqual(first->text, std::string("x"));
    XCTAssertEqual(last->text, std::string("x"));
    XCTAssertEqual(first->glyphs.size(), size_t(1));
    XCTAssertEqual(last->glyphs.size(), size_t(1));
    XCTAssertEqual(first->clusters.front().sourceRange.start, 100);
    XCTAssertEqual(last->clusters.front().sourceRange.end, 228);
    XCTAssertEqual(first->advanceX, 2.0);
    XCTAssertEqual(last->advanceX, 2.0);
    XCTAssertTrue(directFirst && directLast);
    if (!directFirst || !directLast) return;
    XCTAssertEqual(directFirst->text, std::string("x"));
    XCTAssertEqual(directLast->text, std::string("x"));
    XCTAssertEqual(directFirst->clusters.front().sourceRange.start, 100);
    XCTAssertEqual(directLast->clusters.front().sourceRange.end, 228);
    XCTAssertEqual(directFirst->advanceX, 2.0);
    XCTAssertEqual(directLast->advanceX, 2.0);
}

- (void)testUnicodePositionRecordsPreserveBoundaryAndRangeMapping {
    const std::vector<std::string> fixtures = {
        "", "A", u8"中", u8"😀", "ABC", u8"中文", u8"A😀", u8"a\u0301b", "\r\nX",
        u8"👩‍💻X", u8"🇨🇳X", u8"क्" u8"षX", std::string("a\xff", 2),
        std::string("\xff", 1), std::string("\xe4\xb8", 2), std::string("A\0B", 3)
    };
    for (const auto& text : fixtures) {
        // Reference the prior scalar-boundary path to catch byte/scalar index drift.
        UnicodePositionMap expected;
        expected.utf8Bytes = text.size();
        expected.validUtf8 = true;
        const auto scalars = decodeUtf8(text);
        const auto breaks = collectGraphemeBreaksUtf8(text);
        size_t grapheme = 0;
        for (size_t index = 0; index < scalars.size(); ++index) {
            const auto& scalar = scalars[index];
            UnicodeScalarPositionRecord record;
            record.utf8Start = scalar.offset;
            record.utf8End = scalar.offset + scalar.length;
            record.scalarStart = index;
            record.scalarEnd = index + 1;
            record.utf16Start = expected.utf16Units;
            record.utf16End = record.utf16Start + (scalar.value > 0xffff ? 2 : 1);
            record.graphemeIndex = grapheme;
            record.valid = scalar.valid;
            expected.records.push_back(record);
            expected.utf16Units = record.utf16End;
            expected.validUtf8 = expected.validUtf8 && scalar.valid;
            if (index + 1 < scalars.size() && index < breaks.size() && breaks[index].strength == TextBoundaryStrength::Allow) ++grapheme;
        }
        expected.scalarCount = scalars.size();
        expected.graphemeCount = scalars.empty() ? 0 : grapheme + 1;
        const auto actual = UnicodePositionMap::build(text);
        XCTAssertEqual(actual.records.size(), expected.records.size());
        XCTAssertEqual(actual.validUtf8, expected.validUtf8);
        XCTAssertEqual(actual.graphemeCount, expected.graphemeCount);
        XCTAssertEqual(actual.scalarCount, expected.scalarCount);
        XCTAssertEqual(actual.utf16Units, expected.utf16Units);
        XCTAssertEqual(actual.ready(), expected.ready());
        for (size_t index = 0; index < expected.records.size(); ++index) {
            const auto& a = actual.records[index];
            const auto& b = expected.records[index];
            XCTAssertEqual(a.utf8Start, b.utf8Start); XCTAssertEqual(a.utf8End, b.utf8End);
            XCTAssertEqual(a.graphemeIndex, b.graphemeIndex); XCTAssertEqual(a.valid, b.valid);
        }
        for (int start = -1; start <= static_cast<int>(text.size()) + 1; ++start) {
            for (int end = -1; end <= static_cast<int>(text.size()) + 1; ++end) {
                const auto a = actual.platformRangeForUtf8({start, end});
                const auto b = expected.platformRangeForUtf8({start, end});
                XCTAssertEqual(a.iosUtf16Start, b.iosUtf16Start); XCTAssertEqual(a.iosUtf16End, b.iosUtf16End);
                XCTAssertEqual(a.androidUtf16Start, b.androidUtf16Start); XCTAssertEqual(a.androidUtf16End, b.androidUtf16End);
                        XCTAssertEqual(a.exact, b.exact);
            }
        }
    }
}

- (void)testMovedLineUnitsKeepWrappedTextAndRecomputeCarriedTabs {
    int calls = 0;
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    ParagraphLayoutRuntime runtime(executor, options, 1, 1);
    auto request = cacheRequest();
    request.items = {InlineItem::textRun("ab cd", {0, 5})};
    request.maxWidth = 3;
    const auto wrapped = runtime.execute(request);
    XCTAssertTrue(wrapped && wrapped->ready());
    if (!wrapped || !wrapped->ready()) return;
    XCTAssertEqual(wrapped->paragraphFrame.lines.size(), size_t(2));
    std::vector<std::string> lines;
    for (const auto& line : wrapped->paragraphFrame.lines) {
        std::string text;
        for (const auto& frame : line.children) { const auto slice = frame.item.text(); text.append(slice.data(), slice.size()); }
        lines.push_back(text);
    }
    XCTAssertTrue(lines == std::vector<std::string>({"ab ", "cd"}));
    request.items = {InlineItem::textRun("ab cd ef gh ij kl", {100, 117})};
    request.items.front().stableNodeId = "wrapped-source";
    const auto repeated = runtime.execute(request);
    XCTAssertTrue(repeated && repeated->ready());
    if (!repeated || !repeated->ready()) return;
    const std::vector<std::string> expectedLines = {"ab ", "cd ", "ef ", "gh ", "ij ", "kl"};
    XCTAssertEqual(repeated->paragraphFrame.lines.size(), expectedLines.size());
    int sourceOffset = 100;
    for (size_t index = 0; index < std::min(repeated->paragraphFrame.lines.size(), expectedLines.size()); ++index) {
        const auto& line = repeated->paragraphFrame.lines[index];
        std::string text;
        for (const auto& frame : line.children) {
            { const auto slice = frame.item.text(); text.append(slice.data(), slice.size()); }
            XCTAssertEqual(frame.item.semantics().stableNodeId, std::string("wrapped-source"));
            XCTAssertEqual(frame.item.sourceRange.start, sourceOffset);
            sourceOffset += static_cast<int>(frame.item.text().size());
            XCTAssertEqual(frame.item.sourceRange.end, sourceOffset);
            XCTAssertTrue(frame.hasShapedText());
            if (frame.hasShapedText()) {
                const auto selected = frame.item.glyphRange();
                for (size_t glyphIndex = selected.first; glyphIndex < selected.second; ++glyphIndex) {
                    const auto& glyph = frame.shapedText().glyphs[glyphIndex];
                    XCTAssertGreaterThanOrEqual(glyph.sourceRange.start, frame.item.sourceRange.start);
                    XCTAssertLessThanOrEqual(glyph.sourceRange.end, frame.item.sourceRange.end);
                }
            }
        }
        XCTAssertEqual(text, expectedLines[index]);
    }
    XCTAssertEqual(sourceOffset, 117);
    auto tab = InlineItem::glue(0, {2, 3});
    tab.text = "\t";
    request.items = {InlineItem::textRun("ab", {0, 2}), tab, InlineItem::textRun("c", {3, 4})};
    request.tabWidth = 4;
    const auto tabs = runtime.execute(request);
    XCTAssertTrue(tabs && tabs->ready());
    if (!tabs || !tabs->ready()) return;
    XCTAssertEqual(tabs->paragraphFrame.lines.size(), size_t(3));
    if (tabs->paragraphFrame.lines.size() != 3) return;
    XCTAssertTrue(tabs->paragraphFrame.lines[1].children.front().item.text().equals("\t"));
    XCTAssertEqual(tabs->paragraphFrame.lines[1].children.front().width, 4.0);
    XCTAssertEqual(tabs->paragraphFrame.lines[1].children.front().item.sourceRange.start, 2);
    XCTAssertEqual(tabs->paragraphFrame.lines[1].children.front().item.sourceRange.end, 3);
    XCTAssertTrue(tabs->paragraphFrame.lines[2].children.front().item.text().equals("c"));
    // A tab that fits its stop stays on the line; nowrap retains the full advance.
    request.maxWidth = 4;
    const auto atStop = runtime.execute(request);
    XCTAssertTrue(atStop && atStop->ready());
    if (atStop && atStop->ready()) {
        XCTAssertEqual(atStop->paragraphFrame.lines.size(),size_t(2));
        XCTAssertEqual(atStop->paragraphFrame.lines.front().width,4.0);
        XCTAssertTrue(atStop->paragraphFrame.lines.front().children.back().item.text().equals("\t"));
        XCTAssertEqual(atStop->paragraphFrame.lines.front().children.back().width,2.0);
    }
    request.maxWidth = 3;
    request.wrapLines = false;
    const auto nowrap = runtime.execute(request);
    XCTAssertTrue(nowrap && nowrap->ready());
    if (nowrap && nowrap->ready()) {
        XCTAssertEqual(nowrap->paragraphFrame.lines.size(),size_t(1));
        XCTAssertEqual(nowrap->paragraphFrame.lines.front().width,5.0);
    }
}

- (void)testClusterFramesShareSourceSemanticsWithoutSharingDifferentInlineItems {
    int calls = 0;
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    options.useUnicodeLineBreaks = false;
    ParagraphLayoutRuntime runtime(executor, options, 1, 1);
    auto request = cacheRequest();
    request.maxWidth = 100;
    auto first = InlineItem::textRun("abc", {0, 3});
    first.style.bold = true;
    first.stableNodeId = "first-node";
    first.role = HitRegionRoleLink;
    first.url = "https://example.com/first";
    first.metadata["key"] = "first";
    auto second = InlineItem::textRun("def", {3, 6});
    second.stableNodeId = "second-node";
    second.metadata["key"] = "second";
    request.items = {first, second};
    auto result = runtime.execute(request);
    XCTAssertTrue(result && result->ready());
    if (!result || !result->ready()) return;
    std::vector<const InlineFrame *> frames;
    for (const auto& line : result->paragraphFrame.lines) for (const auto& frame : line.children) frames.push_back(&frame);
    XCTAssertEqual(frames.size(), size_t(6));
    if (frames.size() != 6) return;
    for (size_t i = 0; i < frames.size(); ++i) {
        XCTAssertEqual(frames[i]->item.metadataOwner, frames[i < 3 ? 0 : 3]->item.metadataOwner);
        XCTAssertEqual(frames[i]->item.sourceRange.start, static_cast<int>(i));
        XCTAssertEqual(frames[i]->item.sourceRange.end, static_cast<int>(i + 1));
    }
    XCTAssertNotEqual(frames[0]->item.metadataOwner, frames[3]->item.metadataOwner);
    XCTAssertTrue(frames[0]->item.semantics().style.bold);
    XCTAssertFalse(frames[3]->item.semantics().style.bold);
    XCTAssertEqual(frames[0]->item.semantics().url, first.url);
    XCTAssertEqual(frames[3]->item.semantics().metadata.at("key"), std::string("second"));
    const auto copy = *result;
    result.reset();
    executor->clear();
    request.items[0].url = "changed";
    request.items[0].metadata["key"] = "changed";
    const auto& retained = copy.paragraphFrame.lines.front().children.front();
    XCTAssertEqual(retained.item.semantics().url, std::string("https://example.com/first"));
    XCTAssertEqual(retained.item.semantics().metadata.at("key"), std::string("first"));
    XCTAssertTrue(retained.item.text().equals("a"));
    XCTAssertTrue(retained.hasShapedText());
}

- (void)testMutableTailDoesNotRetainHistoricalLayoutsButStableParagraphStillReuses {
    int calls = 0;
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    auto runtime = std::make_shared<ParagraphLayoutRuntime>(executor, options, 1, 1);
    MeasureContext environment;
    environment.constraints.maxWidth = 30;
    environment.lineHeight = 18;
    environment.fontSize = 14;
    environment.paragraphLayoutRuntime = runtime;
    environment.reusableSourcePrefixEnd = 0;
    std::shared_ptr<const ParagraphLayoutTransactionResult> oldest;
    for (int count = 2; count <= 18; ++count) {
        std::vector<InlineItem> items{InlineItem::textRun(std::string(count, 'x'), {0,count})};
        RenderNodeMetadata metadata; metadata.sourceRange = {0,count}; metadata.stableNodeId = "mutable-tail";
        ParagraphRenderNode node(std::move(items), false, metadata);
        node.measure(environment);
        XCTAssertTrue(node.transactionResult() && node.transactionResult()->ready());
        XCTAssertEqual(executor->cachedParagraphCount(), size_t(0));
        if (!oldest) oldest = node.transactionResult();
    }
    XCTAssertTrue(oldest && oldest->ready());
    XCTAssertEqual(oldest->request.items.front().text, std::string("xx"));
    XCTAssertTrue(oldest->paragraphFrame.lines.front().children.front().item.text().equals("x"));
    environment.reusableSourcePrefixEnd = 18;
    RenderNodeMetadata metadata; metadata.sourceRange = {0,18}; metadata.stableNodeId = "mutable-tail";
    ParagraphRenderNode stable(std::vector<InlineItem>{InlineItem::textRun(std::string(18,'x'), {0,18})}, false, metadata);
    stable.measure(environment);
    XCTAssertTrue(stable.transactionResult() && stable.transactionResult()->ready());
    XCTAssertEqual(executor->cachedParagraphCount(), size_t(1));
    const int before = calls;
    stable.measure(environment);
    XCTAssertEqual(calls, before);
    XCTAssertTrue(stable.transactionResult()->cacheHit);
    executor->clear();
    XCTAssertTrue(oldest->ready() && stable.transactionResult()->ready());
}

- (void)testLineFramesRetainOneImmutableGlyphPayloadAcrossSnapshotCopies {
    int calls = 0;
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    options.useUnicodeLineBreaks = false;
    ParagraphLayoutRuntime runtime(executor, options, 1, 1);
    const auto result = runtime.execute(cacheRequest());
    XCTAssertTrue(result && result->ready());
    if (!result || !result->ready()) return;
    XCTAssertEqual(result->paragraphFrame.lines.size(), size_t(3));
    std::string text;
    for (const auto& line : result->paragraphFrame.lines) for (const auto& frame : line.children) {
        XCTAssertTrue(frame.hasShapedText());
        XCTAssertEqual(&frame.shapedText(), frame.item.shapedText.get());
        XCTAssertEqual(frame.item.glyphRange().second - frame.item.glyphRange().first, size_t(1));
        XCTAssertEqual(frame.item.shapedText.get(), &result->textRuntimes().front().runs.front().shapingResult().shapedRun);
        { const auto slice = frame.item.text(); text.append(slice.data(), slice.size()); }
    }
    XCTAssertEqual(text, std::string("abcdef"));
    const auto copy = *result;
    executor->clear();
    const auto& original = result->paragraphFrame.lines.front().children.front();
    const auto& retained = copy.paragraphFrame.lines.front().children.front();
    XCTAssertEqual(&original.shapedText(), &retained.shapedText());
    XCTAssertEqual(retained.shapedText().glyphs.front().sourceRange.start, 0);
    XCTAssertEqual(retained.shapedText().glyphs.front().sourceRange.end, 1);
}

- (void)testShapingKeysPreserveFeatureOrderAndNumericEncoding {
    TextShaperOptions options;
    options.features = {{"liga", true, 0, 12}, {"kern", false, 2, 9}};
    XCTAssertEqual(options.featurePolicyKey(), std::string("4:liga=1@0:12,4:kern=0@2:9"));
    HarfBuzzFontHandle handle;
    handle.request.familyName = "fixture";
    handle.request.fontSize = 14;
    handle.blob.data = {1, 2, 3, 4};
    handle.blob.familyName = "fixture";
    handle.blob.unitsPerEm = 1000;
    handle.blob.fingerprint = "font-digest";
    handle.options.xScale = 896;
    handle.options.yScale = 896;
    const auto request = HarfBuzzShapingRequest::build("abc", options, handle, "Latn", {5, 8});
    XCTAssertTrue(request.canShape());
    XCTAssertEqual(request.sourceRange.start, 5);
    XCTAssertEqual(request.sourceRange.end, 8);
    XCTAssertEqual(request.features.size(), size_t(2));
    XCTAssertEqual(request.features[0].tag, std::string("kern"));
    XCTAssertEqual(request.features[1].tag, std::string("liga"));
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(request.stableKey, std::string("textBytes=3|source=5..8|family=fixture|style=0|size=14|lang=|script=Latn|dir=ltr|face=0|scale=896x896|font=font-digest|features=kern=0@2:9,liga=1@0:12"));
#endif
}

- (void)testRetainedTransactionSnapshotsSurviveCacheReuseAndClear {
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    int calls = 0;
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    options.useUnicodeLineBreaks = false;
    ParagraphLayoutRuntime runtime(executor, options, 1, 1);
    const auto request = cacheRequest();
    const auto first = runtime.execute(request);
    XCTAssertTrue(first && first->ready());
    if (!first || !first->ready()) return;
    const auto* retainedLines = first->paragraphFrame.lines.data();
    const double retainedWidth = first->paragraphFrame.lines.front().children.front().width;
    const auto reused = runtime.execute(request);
    XCTAssertTrue(reused && reused->ready() && reused->cacheHit);
    XCTAssertNotEqual(first.get(), reused.get());
    XCTAssertFalse(first->cacheHit);
    XCTAssertTrue(first->finalState == ParagraphLayoutTransactionState::Completed);
    const auto fork = runtime.forkForNextDocument();
    const auto next = fork->execute(request);
    XCTAssertTrue(next && next->ready() && next->cacheHit);
    XCTAssertEqual(next->request.generation, fork->documentGeneration());
    XCTAssertEqual(first->request.generation, size_t(1));
    XCTAssertEqual(calls, 1);

    auto value = executor->execute(request, options);
    XCTAssertTrue(value.ready());
    value.paragraphFrame.lines.front().children.front().width = 999;
    executor->clear();
    executor->rolloverProviderGeneration(2);
    XCTAssertTrue(first->ready() && reused->ready() && next->ready());
    XCTAssertEqual(first->paragraphFrame.lines.data(), retainedLines);
    XCTAssertEqual(first->paragraphFrame.lines.front().children.front().width, retainedWidth);
    XCTAssertEqual(reused->paragraphFrame.lines.front().children.front().width, retainedWidth);
    XCTAssertEqual(next->paragraphFrame.lines.front().children.front().width, retainedWidth);
}

- (void)testBreakFilteringCursorPreservesArbitraryCandidateOrder {
    const std::vector<std::string> texts = {"", "abc", u8"中文", u8"e\u0301", u8"👩‍💻🇨🇳", u8"क्ष", std::string("a\xff" "b", 3)};
    uint32_t random = 17;
    for (const auto& text : texts) for (int round = 0; round < 20; ++round) {
        std::vector<BreakOpportunity> candidates;
        for (size_t i = 0; i < 80; ++i) {
            random = random * 1664525u + 1013904223u;
            BreakOpportunity b;
            b.offset = random % (text.size() + 3);
            b.strength = i % 7 == 0 ? BreakStrength::Must : BreakStrength::Allow;
            b.source = BreakSource::Hyphenation; b.penalty = int(i);
            candidates.push_back(b);
        }
        if (round % 2) std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a.offset < b.offset; });
        const auto filtered = LineBreakResolver::filterClusterUnsafe(text, candidates);
        size_t index = 0;
        for (const auto& b : candidates) {
            if (b.strength != BreakStrength::Must && !LineBreakResolver::isClusterSafeOffset(text, b.offset)) continue;
            XCTAssertLessThan(index, filtered.size());
            if (index >= filtered.size()) break;
            XCTAssertEqual(filtered[index].offset, b.offset);
            XCTAssertTrue(filtered[index].strength == b.strength && filtered[index].source == b.source);
            XCTAssertEqual(filtered[index].penalty, b.penalty); ++index;
        }
        XCTAssertEqual(index, filtered.size());
    }
}

- (void)testBatchedLineBreakFilteringPreservesUnicodeBoundariesAndMandatoryBreaks {
    struct Fixture { std::string text; std::set<size_t> safeOffsets; };
    const std::vector<Fixture> fixtures = {
        {"", {0}}, {"abc", {0, 1, 2, 3}}, {u8"中文", {0, 3, 6}},
        {u8"a\u0301b", {0, 3, 4}}, {u8"👩‍💻X", {0, 11, 12}},
        {u8"🇨🇳X", {0, 8, 9}}, {u8"क्" u8"षX", {0, 9, 10}},
        {std::string("a\xff", 2), {0, 1, 2}}
    };
    for (const auto& fixture : fixtures) {
        std::vector<BreakOpportunity> candidates;
        for (size_t offset = fixture.text.size() + 1;; --offset) {
            BreakOpportunity opportunity;
            opportunity.offset = offset;
            opportunity.strength = BreakStrength::Allow;
            opportunity.source = BreakSource::Hyphenation;
            opportunity.penalty = 37;
            candidates.push_back(opportunity);
            const bool expected = offset >= fixture.text.size() || fixture.safeOffsets.count(offset);
            XCTAssertEqual(LineBreakResolver::isClusterSafeOffset(fixture.text, offset), expected);
            if (offset == 0) break;
        }
        BreakOpportunity mandatory;
        mandatory.offset = fixture.text.size() > 1 ? 1 : 0;
        mandatory.strength = BreakStrength::Must;
        candidates.push_back(mandatory);
        const auto filtered = LineBreakResolver::filterClusterUnsafe(fixture.text, candidates);
        size_t index = 0;
        for (const auto& candidate : candidates) {
            const bool expected = candidate.strength == BreakStrength::Must || candidate.offset >= fixture.text.size() || fixture.safeOffsets.count(candidate.offset);
            if (!expected) continue;
            XCTAssertLessThan(index, filtered.size());
            if (index >= filtered.size()) break;
            XCTAssertEqual(filtered[index].offset, candidate.offset);
            XCTAssertTrue(filtered[index].strength == candidate.strength && filtered[index].source == candidate.source);
            XCTAssertEqual(filtered[index].penalty, candidate.penalty);
            ++index;
        }
        XCTAssertEqual(index, filtered.size());
        line_break_test::Options options;
        options.enableHyphenation = true;
        std::vector<size_t> offsets;
        for (size_t offset = 1; offset < fixture.text.size(); ++offset) offsets.push_back(offset);
        const auto policy = line_break_test::resolvePolicy(fixture.text, options, offsets);
        for (const auto& opportunity : policy.opportunities) {
            if (opportunity.source == BreakSource::Hyphenation) XCTAssertTrue(fixture.safeOffsets.count(opportunity.offset) != 0);
        }
    }
    line_break_test::Options options;
    options.enableHyphenation = true;
    options.enableCjkProhibition = true;
    const auto punctuation = line_break_test::resolvePolicy(u8"中（文）字", options, {3, 6, 9, 12});
    for (size_t offset : {size_t(6), size_t(9)}) {
        const auto found = std::find_if(punctuation.opportunities.begin(), punctuation.opportunities.end(), [offset](const BreakOpportunity& opportunity) {
            return opportunity.source == BreakSource::Hyphenation && opportunity.offset == offset;
        });
        XCTAssertTrue(found != punctuation.opportunities.end());
        if (found != punctuation.opportunities.end()) {
            XCTAssertTrue(found->strength == BreakStrength::Avoid);
            XCTAssertGreaterThanOrEqual(found->penalty, 1000);
        }
    }
}
- (void)testInlineMeasurementReusesBoundedRuntimeCacheAcrossSourceLocations {
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    int calls = 0;
    uint64_t generation = 1;
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(2.75, true, calls);
    options.currentFontGeneration = [&] { return generation; };
    LayoutEnvironment environment;
    environment.fontName = "fixture";
    environment.fontSize = 17;
    environment.lineHeight = 23.5;
    environment.scale = 1.25;
    environment.paragraphLayoutRuntime = std::make_shared<ParagraphLayoutRuntime>(executor, options, ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
    InlineTextMeasurer measurer(environment);
    const auto measurement = measurer.measure(InlineItem::textRun("abcdef"));
    XCTAssertTrue(measurement.ready());
    XCTAssertEqual(calls, 1);
    XCTAssertEqualWithAccuracy(measurement.width, 6 * 2.75 * environment.scale, 1e-9);
    XCTAssertEqualWithAccuracy(measurement.ascent + measurement.descent, environment.lineHeight * environment.scale, 1e-9);
    XCTAssertEqual(executor->cachedParagraphCount(), size_t(1));
    auto relocated = InlineItem::textRun("abcdef", {100, 130});
    relocated.textSourceRanges.assign(relocated.text.size(), SourceRange{100, 130});
    relocated.interactionOwnerId = "another-owner";
    const auto reused = measurer.measure(relocated);
    XCTAssertTrue(reused.ready());
    XCTAssertEqualWithAccuracy(reused.width, measurement.width, 1e-9);
    XCTAssertEqual(calls, 1);
    auto fork = environment;
    fork.paragraphLayoutRuntime = environment.paragraphLayoutRuntime->forkForNextDocument();
    XCTAssertTrue(InlineTextMeasurer(fork).measure(relocated).ready());
    XCTAssertEqual(calls, 1);
    XCTAssertEqualWithAccuracy(measurer.measureWidth(InlineItem::glue(3.5)), 3.5, 1e-9);
    XCTAssertEqual(calls, 1);
    relocated.style.bold = true;
    XCTAssertTrue(measurer.measure(relocated).ready());
    XCTAssertEqual(calls, 2);
    generation = 2;
    XCTAssertFalse(measurer.measure(InlineItem::textRun("abcdef")).ready());
    XCTAssertEqual(calls, 2);
}

- (void)testFailedInjectedMeasurementDoesNotSwitchToNativeFonts {
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    int calls = 0;
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = [&calls](const InlineItem&, const FontFallbackRuntimeOptions&) {
        ++calls;
        return FontFallbackRuntimeResult();
    };
    LayoutEnvironment environment;
    environment.paragraphLayoutRuntime = std::make_shared<ParagraphLayoutRuntime>(executor, options, ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
    const auto measurement = InlineTextMeasurer(environment).measure(InlineItem::textRun("visible"));
    XCTAssertEqual(calls, 1);
    XCTAssertFalse(measurement.ready());
    XCTAssertFalse(measurement.failureReason.empty());
    XCTAssertEqual(measurement.width, 0.0);
    XCTAssertFalse(measurement.hasVerticalMetrics());
    bool rejected = false;
    try { measurement.requireReady(); } catch (const TextMeasurementError&) { rejected = true; }
    XCTAssertTrue(rejected);
}

- (void)testZeroWidthMeasurementIsNotATransactionFailure {
    ParagraphLayoutTransactionExecutionOptions options;
    LayoutEnvironment environment;
    environment.paragraphLayoutRuntime = std::make_shared<ParagraphLayoutRuntime>(nullptr, options, 1, 1);
    const InlineTextMeasurer measurer(environment);
    XCTAssertTrue(measurer.measure(InlineItem::textRun("")).ready());
    XCTAssertTrue(measurer.measure(InlineItem::glue(0.0)).ready());
    XCTAssertEqual(measurer.measureWidth(InlineItem::glue(0.0)), 0.0);
    const auto failed = measurer.measure(InlineItem::textRun("not empty"));
    XCTAssertFalse(failed.ready());
    XCTAssertEqual(failed.failureReason, std::string("inline-measurement-runtime-unavailable"));
}

- (void)testBuilderReportsMeasurementFailureInsteadOfPublishingGuessedGeometry {
    ParagraphLayoutTransactionExecutionOptions options;
    auto param = std::make_shared<MLBuildParam>();
    param->maxWidth = 180;
    RenderDocumentBuilder builder(param);
    builder.setParagraphLayoutRuntime(std::make_shared<ParagraphLayoutRuntime>(nullptr, options, 1, 1));
    std::string error;
    builder.callback = [&error](const std::string& value) { error = value; };
    XCTAssertTrue(builder.build("- item") == nullptr);
    XCTAssertEqual(error, std::string("measurement: inline-measurement-runtime-unavailable"));
}

- (void)testTransactionUsesActualFontAscendersAndDescendersAcrossRuns {
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    int calls = 0;
    const auto provider = cacheProvider(3.0, true, calls);
    options.textRuntimeProvider = [provider](const InlineItem& item, const FontFallbackRuntimeOptions& options) {
        auto result = provider(item, options);
        auto shaping = std::make_shared<HarfBuzzAdapterResult>(result.runs.front().shapingResult());
        result.runs.front().shaping = shaping;
        auto& metrics = shaping->shapedRun.verticalMetrics;
        metrics.ascent = item.text == "a" ? 15 : 7;
        metrics.descent = item.text == "a" ? 5 : 9;
        metrics.baseline = metrics.ascent;
        metrics.lineHeight = metrics.ascent + metrics.descent;
        metrics.source = VerticalMetricsSource::Custom;
        return result;
    };
    ParagraphLayoutRuntime runtime(executor, options, 1, 1);
    auto request = cacheRequest();
    request.items = {InlineItem::textRun("a", {0, 1}), InlineItem::textRun("b", {1, 2})};
    request.lineHeight = 10;
    request.maxWidth = 100;
    const auto transaction = runtime.execute(request);
    XCTAssertTrue(transaction && transaction->ready());
    if (!transaction || !transaction->ready()) return;
    const auto& line = transaction->paragraphFrame.lines.front();
    XCTAssertEqualWithAccuracy(line.baseline, 15, 1e-9);
    XCTAssertEqualWithAccuracy(line.height, 24, 1e-9);
    XCTAssertEqual(line.verticalMetrics.source, VerticalMetricsSource::Custom);
    XCTAssertEqualWithAccuracy(line.children[0].y, 0, 1e-9);
    XCTAssertEqualWithAccuracy(line.children[1].y, 8, 1e-9);
    XCTAssertEqualWithAccuracy(line.children[0].baseline, line.children[1].baseline, 1e-9);
}

- (void)testCodeLineNoWrapAndTabStopsShareTransactionGeometryAndCache {
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    ParagraphLayoutTransactionExecutionOptions options;
    int calls = 0;
    options.textRuntimeProvider = cacheProvider(2, true, calls);
    LayoutEnvironment environment;
    environment.fontName = "fixture";
    environment.codeCharWidth = 2;
    environment.constraints.maxWidth = 3;
    environment.paragraphLayoutRuntime = std::make_shared<ParagraphLayoutRuntime>(executor, options, 1, 1);
    CodeLineRenderNode first;
    first.setSourceRange({0, 3});
    first.setText("a\tb");
    const auto size = first.measure(environment);
    XCTAssertEqualWithAccuracy(size.maxContentWidth, 10, 1e-9);
    XCTAssertEqual(first.paragraphTransaction()->paragraphFrame.lines.size(), size_t(1));
    const int afterFirst = calls;
    environment.paragraphLayoutRuntime = environment.paragraphLayoutRuntime->forkForNextDocument();
    CodeLineRenderNode unchanged;
    unchanged.setSourceRange({0, 3});
    unchanged.setText("a\tb");
    unchanged.measure(environment);
    XCTAssertTrue(unchanged.paragraphTransaction()->cacheHit);
    XCTAssertEqual(calls, afterFirst);
    auto wrapped = std::make_shared<MarkdownLayoutStyle>();
    wrapped->wrapsCodeBlockLines = true;
    environment.markdownStyle = wrapped;
    CodeLineRenderNode next;
    next.setSourceRange({0, 3});
    next.setText("abc");
    next.measure(environment);
    XCTAssertGreaterThan(next.paragraphTransaction()->paragraphFrame.lines.size(), size_t(1));
    XCTAssertFalse(next.paragraphTransaction()->cacheHit);
}

- (void)testRuntimeNamespaces {
    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
    auto request = cacheRequest();
    int calls = 0;
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    options.useUnicodeLineBreaks = false;
    options.emergencyBreakLongRuns = false;
    ParagraphLayoutRuntime first(executor, options, 1, 1);
    const auto initial = first.execute(request);
    XCTAssertTrue(initial->ready() && !initial->cacheHit && calls == 1);
    XCTAssertTrue(initial->paragraphFrame.lines.size() == 1);
    XCTAssertTrue(first.execute(request)->cacheHit && calls == 1);
    const auto fork = first.forkForNextDocument();
    XCTAssertTrue(first.sharesLayoutInputsWith(*fork));
    const auto forked = fork->execute(request);
    XCTAssertTrue(forked->ready() && forked->cacheHit && calls == 1);
    XCTAssertTrue(forked->request.generation == fork->documentGeneration());

    options.emergencyBreakLongRuns = true;
    ParagraphLayoutRuntime second(executor, options, 2, 1);
    XCTAssertTrue(!first.sharesLayoutInputsWith(second));
    const auto changed = second.execute(request);
    XCTAssertTrue(changed->ready() && !changed->cacheHit && calls == 2);
    XCTAssertTrue(changed->paragraphFrame.lines.size() > initial->paragraphFrame.lines.size());
    XCTAssertTrue(second.execute(request)->cacheHit && calls == 2);
    XCTAssertTrue(first.execute(request)->cacheHit && calls == 2);

    options.textRuntimeProvider = cacheProvider(2, true, calls);
    ParagraphLayoutRuntime third(executor, options, 3, 1);
    const auto wider = third.execute(request);
    XCTAssertTrue(wider->ready() && !wider->cacheHit && calls == 3);
    XCTAssertTrue(wider->paragraphFrame.lines.size() > changed->paragraphFrame.lines.size());

    options.textRuntimeProvider = cacheProvider(1, false, calls);
    ParagraphLayoutRuntime permissive(executor, options, 4, 1);
    XCTAssertTrue(permissive.execute(request)->ready());
    options.requireCommittedShaping = true;
    ParagraphLayoutRuntime strict(executor, options, 5, 1);
    const auto rejected = strict.execute(request);
    XCTAssertTrue(!rejected->ready() && !rejected->cacheHit);
    XCTAssertTrue(permissive.execute(request)->cacheHit);

    for (int i = 0; i < 4; ++i) {
        options.requireCommittedShaping = false;
        ParagraphLayoutRuntime temporary(executor, options, 10 + i, 1);
        XCTAssertTrue(!temporary.execute(request)->cacheHit);
        XCTAssertTrue(temporary.execute(request)->cacheHit);
    }

    executor->cancel(request.transactionId);
    XCTAssertTrue(first.execute(request)->cancelledBeforePublish);
    executor->clear();
    XCTAssertTrue(executor->cachedParagraphCount() == 0);
    XCTAssertTrue(!first.execute(request)->cacheHit);
    executor->rolloverProviderGeneration(2);
    const auto stale = first.execute(request);
    XCTAssertTrue(!stale->ready() && stale->publicationOutcome == TextPublicationOutcome::Retry);
}

- (void)testMutableDirectOptions {
    int calls = 0;
    ParagraphLayoutTransactionExecutor executor(nullptr);
    auto request = cacheRequest();
    ParagraphLayoutTransactionExecutionOptions options;
    options.textRuntimeProvider = cacheProvider(1, true, calls);
    const auto first = executor.execute(request, options);
    XCTAssertTrue(first.ready() && !first.cacheHit && calls == 1);
    XCTAssertTrue(executor.execute(request, options).ready() && calls == 2);
    options.textRuntimeProvider = cacheProvider(2, true, calls);
    const auto changed = executor.execute(request, options);
    XCTAssertTrue(changed.ready() && !changed.cacheHit && calls == 3);
    XCTAssertTrue(changed.paragraphFrame.lines.size() > first.paragraphFrame.lines.size());
    double mutableAdvance = 1;
    options.textRuntimeProvider = [&mutableAdvance, &calls](const InlineItem& item, const FontFallbackRuntimeOptions& runtime) {
        return cacheProvider(mutableAdvance, true, calls)(item, runtime);
    };
    const auto beforeCaptureChange = executor.execute(request, options);
    mutableAdvance = 2;
    const auto afterCaptureChange = executor.execute(request, options);
    XCTAssertTrue(!afterCaptureChange.cacheHit);
    XCTAssertTrue(afterCaptureChange.paragraphFrame.lines.size() > beforeCaptureChange.paragraphFrame.lines.size());
    options.textRuntimeProvider = cacheProvider(1, false, calls);
    XCTAssertTrue(executor.execute(request, options).ready());
    options.requireCommittedShaping = true;
    const auto strict = executor.execute(request, options);
    XCTAssertTrue(!strict.ready() && !strict.cacheHit);
    XCTAssertTrue(executor.cachedParagraphCount() == 0);
}

- (void)testDirectValueCache {
    auto fonts = std::make_shared<FontFallbackRuntime>(
        [](const PlatformFontBridgeRequest& request) {
            return HarfBuzzFontBlob::fromBytes(request.familyName, 0, 1000, {0});
        },
        [](const PlatformFontCoverageRequest& request) {
            PlatformFontCoverageResult coverage;
            coverage.request = request;
            coverage.covered = true;
            return coverage;
        });
    ParagraphLayoutTransactionExecutor executor(fonts);
    auto request = cacheRequest();
    const auto initial = executor.execute(request);
    XCTAssertTrue(initial.ready() && !initial.cacheHit);
    XCTAssertTrue(executor.execute(request).cacheHit);
    ParagraphLayoutTransactionExecutionOptions options;
    XCTAssertTrue(executor.execute(request, options).cacheHit);
    options.emergencyBreakLongRuns = false;
    const auto noBreak = executor.execute(request, options);
    XCTAssertTrue(noBreak.ready() && !noBreak.cacheHit);
    XCTAssertTrue(noBreak.paragraphFrame.lines.size() == 1);
    XCTAssertTrue(executor.execute(request, options).cacheHit);
    options.emergencyBreakLongRuns = true;
    XCTAssertTrue(executor.execute(request, options).cacheHit);
    options.textRuntimeOptions.shaperOptions.features = {{"liga", false}};
    XCTAssertTrue(!executor.execute(request, options).cacheHit);
    XCTAssertTrue(executor.execute(request, options).cacheHit);
    options.textRuntimeOptions.shaperOptions.features[0].enabled = true;
    XCTAssertTrue(!executor.execute(request, options).cacheHit);
    options.textRuntimeOptions.shaperOptions.language = "ar";
    XCTAssertTrue(!executor.execute(request, options).cacheHit);
    auto advances = std::make_shared<std::vector<double>>(8, 1);
    options.textRuntimeOptions.shaperOptions.horizontalAdvances = advances;
    XCTAssertTrue(!executor.execute(request, options).cacheHit);
    XCTAssertTrue(executor.execute(request, options).cacheHit);
    (*advances)[0] = 2;
    XCTAssertTrue(!executor.execute(request, options).cacheHit);
    XCTAssertTrue(executor.execute(request, options).cacheHit);
    options.requireCommittedShaping = true;
    const auto strict = executor.execute(request, options);
    XCTAssertTrue(!strict.cacheHit);
    options.requireCommittedShaping = false;
    int callbacks = 0;
    uint64_t generation = 1;
    options.currentFontGeneration = [&] { ++callbacks; return generation; };
    XCTAssertTrue(executor.execute(request, options).ready());
    XCTAssertTrue(!executor.execute(request, options).cacheHit);
    XCTAssertTrue(callbacks > 0);
    generation = 2;
    const auto stale = executor.execute(request, options);
    XCTAssertTrue(!stale.ready() && stale.publicationOutcome == TextPublicationOutcome::Retry);
}

@end

#import <XCTest/XCTest.h>
#include "paragraph_projection_fixtures.h"

@interface MarklineParagraphProjectionXCTest : XCTestCase
@end
@implementation MarklineParagraphProjectionXCTest
- (void)testSynthesizedWhitespaceKeepsItsSourceAnchorThroughGlyphProjection {
    auto runtime = createIOSParagraphRuntime("monospace", 16);
    md::ParagraphLayoutTransactionRequest request;
    request.transactionId = "synthesized-indentation";
    request.fontFamily = "monospace";
    request.fontSize = 16;
    request.lineHeight = 24;
    request.maxWidth = 120;
    auto item = md::InlineItem::textRun("   ", {40, 40});
    item.textSourceRanges.assign(item.text.size(), md::SourceRange{40, 40});
    request.items.push_back(item);
    const auto transaction = runtime->execute(std::move(request));
    XCTAssertTrue(transaction && transaction->ready());
    if (!transaction || !transaction->ready()) return;
    const auto projection = md::ParagraphFragmentBuilder::build(*transaction);
    XCTAssertTrue(projection.ready());
    XCTAssertEqual(projection.retainedRunCount, size_t(3));
    for (const auto& fragment : projection.fragments) {
        XCTAssertEqual(fragment.sourceRange.start, 40);
        XCTAssertEqual(fragment.sourceRange.end, 40);
    }

    for (const md::SourceRange wrongRange : {md::SourceRange{41, 41}, md::SourceRange{40, 41}, md::SourceRange{-1, -1}}) {
        auto mismatched = *transaction;
        auto& frame = mismatched.paragraphFrame.lines.front().children.front();
        auto shaped = std::make_shared<md::ShapedTextRun>(frame.shapedText());
        for (auto& glyph : shaped->glyphs) glyph.sourceRange = wrongRange;
        for (auto& cluster : shaped->clusters) cluster.sourceRange = wrongRange;
        frame.item.shapedText = std::move(shaped);
        frame.item.shapedClusterIndex = std::numeric_limits<size_t>::max();
        const auto rejected = md::ParagraphFragmentBuilder::build(mismatched);
        XCTAssertFalse(rejected.ready());
        XCTAssertTrue(std::any_of(rejected.issues.begin(), rejected.issues.end(), [](const md::ParagraphFragmentIssue& issue) {
            return issue.kind == md::ParagraphFragmentIssueKind::SourceRangeMismatch;
        }));
    }
}

- (void)testProjectionPrepassKeepsFallbackAcrossSkippedFrames {
    auto transaction = paragraph_projection_test::transaction();
    auto make = [&](int start, double x) {
        auto frame = transaction.paragraphFrame.lines.front().children.front();
        auto shaped = std::make_shared<md::ShapedTextRun>(frame.shapedText());
        const md::SourceRange range{start,start+1};
        shaped->glyphs.front().sourceRange = range; shaped->clusters.front().sourceRange = range;
        frame.item.shapedText = shaped; frame.item.sourceRange = range;
        frame.x = x; frame.decodedTextOffset = size_t(start); return frame;
    };
    auto first = make(20,0), second = make(21,10), skipped = make(99,5);
    skipped.runIndex = std::numeric_limits<size_t>::max();
    transaction.paragraphFrame.lines.front().children = {first,skipped,second};
    const auto projection = md::ParagraphFragmentBuilder::build(transaction, md::LayoutEnvironment(),0,0,true);
    XCTAssertFalse(projection.ready()); // Missing font remains an explicit issue.
    XCTAssertEqual(projection.issues.size(),size_t(1));
    XCTAssertEqual(projection.fragments.size(),size_t(1));
    XCTAssertEqual(projection.glyphCount,size_t(2));
    if (projection.fragments.size()!=1) return;
    XCTAssertEqual(projection.fragments.front().textData().text,std::string("xx"));
    XCTAssertEqual(projection.fragments.front().sourceRange.start,20);
    XCTAssertEqual(projection.fragments.front().sourceRange.end,22);
    const auto separate = md::ParagraphFragmentBuilder::build(transaction, md::LayoutEnvironment(),0,0,false);
    XCTAssertEqual(separate.fragments.size(),size_t(2));
}

- (void)testPaintOffsetPreservesLocalGeometryAndSource {
    XCTAssertTrue(paragraph_projection_test::paintOffsetPreservesLocalGeometryAndSource());
}
- (void)testBlockContainerSplitPreservesPublicationMetadataAndSourceGlyphs {
    md::RenderPlan plan;
    plan.layoutWidth = 320.0;
    plan.fontName = "TestFont";
    plan.fontSize = 19.0;
    plan.documentGeneration = 7;
    plan.usesRenderTree = true;
    plan.requiresFallback = true;
    plan.publicationOutcome = md::TextPublicationOutcome::Retry;
    plan.publicationReceipt.documentGeneration = 7;
    plan.publicationReceipt.providerRolloverGeneration = 9;
    plan.publicationReceipt.providerRolloverSequence = 11;
    plan.publicationReceipt.outcome = plan.publicationOutcome;
    md::ContainerRenderNode root(md::RenderNodeKind::Document);
    plan.sourceRenderSnapshot = md::RenderSnapshot::build(root);
    plan.clippedToViewport = true;
    plan.skippedByViewport = 3;
    const auto projection = md::ParagraphFragmentBuilder::build(paragraph_projection_test::transaction(), md::LayoutEnvironment(), 37.0, 91.0);
    XCTAssertTrue(projection.ready());
    if (!projection.ready()) return;
    auto command = md::RenderCommandFactory::commandFor(projection.fragments.front());
    command.blockContainerId = "valid-host";
    plan.commands.push_back(command);
    command.blockContainerId = "invalid-host";
    plan.commands.push_back(command);
    plan.directCommandCount = 2;
    md::BlockContainerPlacement placement;
    placement.kind = md::BlockContainerKind::CodeBlock;
    placement.identifier = "valid-host";
    placement.viewport = {37, 91, 100, 40};
    placement.content = {37, 91, 200, 40};
    plan.blockContainerPlacements.push_back(placement);
    placement.identifier = "invalid-host";
    placement.viewport.width = 0;
    plan.blockContainerPlacements.push_back(placement);

    const auto split = md::BlockContainerPlanner::split(plan);
    XCTAssertEqual(split.containers.size(), static_cast<size_t>(1));
    XCTAssertEqual(split.mainPlan.commands.size(), static_cast<size_t>(1));
    if (split.containers.size() != 1 || split.mainPlan.commands.size() != 1) return;
    const auto& host = split.containers.front().renderPlan;
    for (const auto* part : {&split.mainPlan, &host}) {
        XCTAssertEqual(part->fontName, plan.fontName);
        XCTAssertEqual(part->fontSize, plan.fontSize);
        XCTAssertEqual(part->documentGeneration, plan.documentGeneration);
        XCTAssertEqual(part->usesRenderTree, plan.usesRenderTree);
        XCTAssertEqual(part->requiresFallback, plan.requiresFallback);
        XCTAssertTrue(part->publicationOutcome == plan.publicationOutcome);
        XCTAssertEqual(part->publicationReceipt.documentGeneration, static_cast<uint64_t>(7));
        XCTAssertEqual(part->publicationReceipt.providerRolloverGeneration, static_cast<uint64_t>(9));
        XCTAssertEqual(part->publicationReceipt.providerRolloverSequence, static_cast<uint64_t>(11));
        XCTAssertTrue(part->publicationReceipt.outcome == plan.publicationOutcome);
        XCTAssertTrue(part->sourceRenderSnapshot == plan.sourceRenderSnapshot);
        XCTAssertTrue(part->blockContainerPlacements.empty());
        XCTAssertFalse(part->clippedToViewport);
        XCTAssertEqual(part->skippedByViewport, static_cast<size_t>(0));
        XCTAssertEqual(part->directCommandCount, static_cast<size_t>(1));
    }
    XCTAssertEqual(split.mainPlan.layoutWidth, 320.0);
    XCTAssertEqual(host.layoutWidth, 200.0);
    XCTAssertEqual(split.mainPlan.commands.front().blockContainerId, std::string("invalid-host"));
    XCTAssertEqual(host.commands.size(), static_cast<size_t>(1));
    if (host.commands.empty()) return;
    const auto& original = plan.commands.front().payload.retainedGlyphRun;
    const auto& translated = host.commands.front().payload.retainedGlyphRun;
    XCTAssertTrue(original == translated);
    XCTAssertTrue(original == split.mainPlan.commands.front().payload.retainedGlyphRun);
    XCTAssertEqualWithAccuracy(original->originX, 37.0, 0.001);
    XCTAssertEqualWithAccuracy(original->baselineY, 111.0, 0.001);
    XCTAssertEqualWithAccuracy(translated->originX + host.commands.front().payload.glyphOffsetX, 0.0, 0.001);
    XCTAssertEqualWithAccuracy(translated->baselineY + host.commands.front().payload.glyphOffsetY, 20.0, 0.001);
    XCTAssertEqualWithAccuracy(translated->glyphs.front().x + host.commands.front().payload.glyphOffsetX, original->glyphs.front().x - 37.0, 0.001);
    XCTAssertEqualWithAccuracy(translated->glyphs.front().y + host.commands.front().payload.glyphOffsetY, original->glyphs.front().y - 91.0, 0.001);
    XCTAssertEqual(plan.commands.size(), static_cast<size_t>(2));
    XCTAssertTrue(plan.clippedToViewport);

    // A repeated mount must not subtract its source commands twice when
    // sizing the main plan. Invalid mounts still fall back to the main plan.
    plan.blockContainerPlacements.push_back(plan.blockContainerPlacements.front());
    const auto repeated = md::BlockContainerPlanner::split(plan);
    XCTAssertEqual(repeated.containers.size(), static_cast<size_t>(2));
    XCTAssertEqual(repeated.mainPlan.commands.size(), static_cast<size_t>(1));
    if (!repeated.mainPlan.commands.empty()) {
        XCTAssertEqual(repeated.mainPlan.commands.front().blockContainerId, std::string("invalid-host"));
    }
}
- (void)testParagraphProjectionDistinguishesSameSourceRangeFontsWithinRuntime {
    XCTAssertTrue(paragraph_projection_test::exactFontAndOffsetProvenance(false));
}
- (void)testParagraphProjectionDistinguishesSameSourceRangeFontsAcrossRuntimes {
    XCTAssertTrue(paragraph_projection_test::exactFontAndOffsetProvenance(true));
}
- (void)testParagraphProjectionRejectsMissingOrInvalidRuntimeProvenance {
    XCTAssertTrue(paragraph_projection_test::missingOrInvalidProvenanceIsRejected());
}
- (void)testParagraphProjectionCombinedStrikeUnderlineConsumesLayoutStyle {
    XCTAssertTrue(paragraph_projection_test::combinedDecorationsConsumeStyle());
}
- (void)testParagraphProjectionDecorationDefaultsAndClampsMatchInlineRules {
    XCTAssertTrue(paragraph_projection_test::decorationDefaultsAndClampsMatchInlineRules());
}
@end

namespace {


enum class PublicApiCorpusCase {
#define ML_MARKDOWN_SAMPLE(NAME, SOURCE) NAME,
#include "public_api_markdown_corpus.inc"
#undef ML_MARKDOWN_SAMPLE
    Count
};

struct PublicApiMarkdownSample {
    const char* name;
    const char* source;
};

const std::vector<PublicApiMarkdownSample>& publicApiMarkdownCorpus() {
    static const std::vector<PublicApiMarkdownSample> samples = {
#define ML_MARKDOWN_SAMPLE(NAME, SOURCE) {#NAME, SOURCE},
#include "public_api_markdown_corpus.inc"
#undef ML_MARKDOWN_SAMPLE
    };
    return samples;
}

const std::string& publicApiMatrixMarkdown(size_t index) {
    static const std::vector<std::string> samples = {
        "",
        "Latin text with punctuation, numbers 12345, and words that wrap across lines.",
        "中文段落，包含标点、数字 123 和 English 混排，检查不同宽度下的换行。",
        "שלום 123 العربية مرحبا **mixed** [link](https://example.com).",
        "Emoji 👩‍💻 👨‍👩‍👧‍👦 🇨🇳 👍🏽 and combining e\xcc\x81.",
        "A &amp; &lt; &gt; &quot; &#x1F600; &NotEqualTilde; &fjlig; Z",
        "# Heading one\n\n## 标题二\n\n### Heading three\n\nBody text.",
        "1. ordered\n2. second\n   - nested\n\n- [x] done\n- [ ] pending\n",
        "| 阶段 | Value |\n| :--- | ---: |\n| Parse | 123 |\n| Layout | שלום |\n",
        "```cpp\nint main() {\n    const char* text = \"thread\";\n    return 42;\n}\n```\n",
        "**bold** *italic* ~~strike~~ `inline code` [link](https://example.com) and ***both***.",
        "> quote **strong**\n>\n> second line\n\nH<sub>2</sub>O and <u>underline</u>.\n"
    };
    return samples.at(index);
}

} // namespace

@interface MarklineArchitectureRegressionXCTest : XCTestCase
@end

@implementation MarklineArchitectureRegressionXCTest

- (void)testRetainedClusterOutlivesItsTransactionAndReleasesItsSharedStorage {
    std::weak_ptr<const ShapedTextRun> weakPayload;
    InlineFrame retained;
    {
        int calls = 0;
        auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(nullptr);
        ParagraphLayoutTransactionExecutionOptions options;
        options.textRuntimeProvider = cacheProvider(1, true, calls);
        options.useUnicodeLineBreaks = false;
        ParagraphLayoutRuntime runtime(executor, options, 1, 1);
        auto result = runtime.execute(cacheRequest());
        XCTAssertTrue(result && result->ready());
        if (!result || !result->ready()) return;
        retained = result->paragraphFrame.lines.front().children.front();
        weakPayload = retained.item.shapedText;
        result.reset();
        executor->clear();
        XCTAssertFalse(weakPayload.expired());
    }
    GlyphRunPaintContract paint;
    paint.reset(retained.item, TextShaperOptions(), 37, 91);
    XCTAssertEqual(paint.textPaint.text, std::string("a"));
    XCTAssertTrue(paint.hasResolvedGlyphIds);
    XCTAssertEqual(paint.glyphs.size(), size_t(1));
    if (paint.glyphs.size() == 1) {
        XCTAssertEqual(paint.glyphs.front().sourceRange.start, 0);
        XCTAssertEqual(paint.glyphs.front().sourceRange.end, 1);
        XCTAssertEqual(paint.glyphs.front().x, 37.0);
        XCTAssertEqual(paint.glyphs.front().y, 91.0);
    }
    retained = InlineFrame();
    XCTAssertTrue(weakPayload.expired());
}

- (void)testSharedRuntimeClusterPaintMatchesIndependentSplitReference {
    XCTAssertTrue(paragraph_projection_test::sharedClusterPaintMatchesSplitReference());
}

- (void)testProjectionCoalescesSharedFacesAcrossRunsWithoutMixingOtherFaces {
    for (bool separateRuntimes : {false, true}) {
        for (int variant = 0; variant < 6; ++variant) {
            auto input = paragraph_projection_test::transaction(separateRuntimes);
            auto mutableRuntimes = std::make_shared<std::vector<FontFallbackRuntimeResult>>(input.textRuntimes());
            input.textRuntimeResults = mutableRuntimes;
            const auto bytes = std::make_shared<const std::vector<uint8_t>>(std::initializer_list<uint8_t>{1, 2, 3});
            for (size_t index = 0; index < 2; ++index) {
                auto& frame = input.paragraphFrame.lines.front().children[index];
                auto& run = (*mutableRuntimes)[frame.runtimeIndex].runs[frame.runIndex];
                frame.item.sourceRange = {20 + static_cast<int>(index), 21 + static_cast<int>(index)};
                frame.decodedTextOffset = index;
                auto shaped = std::make_shared<ShapedTextRun>(*frame.item.shapedText);
                shaped->glyphs.front().sourceRange = frame.item.sourceRange;
                shaped->clusters.front().sourceRange = frame.item.sourceRange;
                frame.item.shapedText = shaped;
                auto shaping = std::make_shared<HarfBuzzAdapterResult>(run.shapingResult());
                run.shaping = shaping;
                shaping->shapedRun = *shaped;
                shaping->retainedFont.cacheKey = "shared-font";
                run.font.familyName = "shared-family";
                run.font.fontStyle = 0;
                run.font.fontSize = 14;
                run.font.role = FontFallbackRole::Primary;
                run.script = UnicodeScript::Latin;
                shaping->retainedFont.sharedData = bytes;
                shaping->retainedFont.faceIndex = 0;
                if (index == 1) {
                    if (variant == 1) shaping->retainedFont.sharedData = std::make_shared<const std::vector<uint8_t>>(*bytes);
                    if (variant == 2) shaping->retainedFont.faceIndex = 1;
                    if (variant == 3) shaping->retainedFont.cacheKey = "different-font";
                    if (variant == 4) run.font.fontSize = 22;
                    if (variant == 5) run.font.role = FontFallbackRole::Emoji;
                }
            }
            const auto projection = ParagraphFragmentBuilder::build(input, LayoutEnvironment(), 3, 7, true);
            XCTAssertTrue(projection.ready());
            XCTAssertEqual(projection.fragments.size(), variant == 0 ? size_t(1) : size_t(2));
            if (variant != 0 || projection.fragments.size() != 1) continue;
            const auto& fragment = projection.fragments.front();
            XCTAssertEqual(fragment.textData().text, std::string("xx"));
            XCTAssertEqual(fragment.sourceRange.start, 20);
            XCTAssertEqual(fragment.sourceRange.end, 22);
            const auto& glyphs = *fragment.retainedGlyphRun;
            XCTAssertEqual(glyphs.glyphs.size(), size_t(2));
            XCTAssertEqual(glyphs.clusters.size(), size_t(2));
            if (glyphs.glyphs.size() != 2 || glyphs.clusters.size() != 2) continue;
            XCTAssertEqual(glyphs.glyphs[0].glyphId, uint32_t(101));
            XCTAssertEqual(glyphs.glyphs[1].glyphId, uint32_t(202));
            XCTAssertEqual(glyphs.glyphs[0].x, 3.0);
            XCTAssertEqual(glyphs.glyphs[1].x, 13.0);
            XCTAssertEqual(glyphs.glyphs[1].y, 27.0);
            XCTAssertEqual(glyphs.clusters[1].utf8Start, size_t(1));
            XCTAssertEqual(glyphs.clusters[1].glyphStart, size_t(1));
            XCTAssertEqual(glyphs.clusters[1].sourceRange.start, 21);
        }
    }
}


- (void)testBuildBarrierWaitsForInitialAndReplacementConfiguration {
    for (bool replacement : {false, true}) {
        markline_detail::EngineConfiguration configuration;
        if (replacement) configuration.start();
        std::promise<void> entered, release, attempted;
        auto enteredFuture = entered.get_future();
        auto releaseFuture = release.get_future().share();
        std::atomic<bool> applied{false}, failed{false};
        const auto apply = [&] { entered.set_value(); releaseFuture.wait(); applied = true; };
        if (!replacement) configuration.set(apply);
        std::thread initializer([&] {
            try { if (replacement) configuration.set(apply); else configuration.start(); }
            catch (...) { failed = true; }
        });
        XCTAssertEqual(enteredFuture.wait_for(std::chrono::seconds(5)), std::future_status::ready);
        auto observer = std::async(std::launch::async, [&] {
            attempted.set_value();
            try { configuration.start(); return applied.load(); }
            catch (...) { return false; }
        });
        attempted.get_future().wait();
        const auto stateWhileConfiguring = observer.wait_for(std::chrono::milliseconds(30));
        release.set_value();
        initializer.join();
        XCTAssertEqual(stateWhileConfiguring, std::future_status::timeout);
        XCTAssertTrue(observer.get());
        XCTAssertFalse(failed.load());
    }
}

- (void)testFailedConfigurationCanRetryAndRecursiveBuildIsRejected {
    markline_detail::EngineConfiguration configuration;
    int calls = 0;
    configuration.set([&] { ++calls; throw std::runtime_error("configuration failed"); });
    for (int attempt = 0; attempt < 2; ++attempt) {
        bool rejected = false;
        try { configuration.start(); } catch (const std::runtime_error&) { rejected = true; }
        XCTAssertTrue(rejected);
    }
    XCTAssertEqual(calls, 2);
    configuration.set([&] { configuration.start(); });
    bool recursiveRejected = false;
    try { configuration.start(); } catch (const std::logic_error&) { recursiveRejected = true; }
    XCTAssertTrue(recursiveRejected);
    configuration.set([&] { ++calls; });
    configuration.start();
    configuration.start();
    XCTAssertEqual(calls, 3);
}

- (void)testConcurrentStartsApplyConfigurationExactlyOnce {
    markline_detail::EngineConfiguration configuration;
    std::atomic<int> calls{0};
    configuration.set([&] { ++calls; });
    const auto errors = runConcurrentWorkers(8, [&](size_t) { configuration.start(); });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
    XCTAssertEqual(calls.load(), 1);
}

- (void)testObjectiveCConfigurationExceptionReleasesBarrier {
    markline_detail::EngineConfiguration configuration;
    configuration.set([] { @throw [NSException exceptionWithName:@"ConfigurationFailure" reason:@"test" userInfo:nil]; });
    bool rejected = false;
    @try { configuration.start(); } @catch (NSException *) { rejected = true; }
    XCTAssertTrue(rejected);
    configuration.set([] {});
    configuration.start();
}

- (void)testPublicBuildPreservesContentAfterEmbeddedNull {
    const std::vector<std::string> inputs = {
        std::string("before\0after **tail**", 21), std::string("\0after", 6),
        std::string("before\0", 7), std::string("a\0\0after", 8),
        std::string("`a\0after`", 9), std::string("```\na\0after\n```", 15)
    };
    for (const auto& source : inputs) {
        MarklineParam *param = [[MarklineParam alloc] init];
        param.content = [[NSString alloc] initWithBytes:source.data() length:source.size() encoding:NSUTF8StringEncoding];
        param.maxWidth = 240;
        XCTAssertTrue([MarklineEngine canParseMarkdown:param.content]);
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document);
        if (!document) continue;
        XCTAssertEqual(document.document->getSourceContent(), source);
        XCTAssertEqual(document.document->getRawContent().find('\0'), std::string::npos);
        if (source.find("after") != std::string::npos) XCTAssertTrue([document.rawContent containsString:@"after"]);
        if (source.find("tail") != std::string::npos) XCTAssertTrue([document.rawContent containsString:@"tail"]);
    }
}

- (void)testStreamReplacementAndAppendPreserveEmbeddedNull {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.maxWidth = 240;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    const std::string initial("before\0after", 12), suffix("\0tail", 5);
    NSString *initialText = [[NSString alloc] initWithBytes:initial.data() length:initial.size() encoding:NSUTF8StringEncoding];
    NSString *suffixText = [[NSString alloc] initWithBytes:suffix.data() length:suffix.size() encoding:NSUTF8StringEncoding];
    XCTestExpectation *replaced = [self expectationWithDescription:@"NUL stream replacement"];
    [stream replaceContent:initialText completion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        if (update.document) XCTAssertEqual(update.document.document->getSourceContent(), initial);
        [replaced fulfill];
    }];
    [self waitForExpectations:@[replaced] timeout:10];
    XCTestExpectation *appended = [self expectationWithDescription:@"NUL stream append"];
    [stream appendChunk:suffixText completion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        if (update.document) {
            XCTAssertEqual(update.document.document->getSourceContent(), initial + suffix);
            XCTAssertEqual(update.document.document->getRawContent().find('\0'), std::string::npos);
            XCTAssertTrue([update.document.rawContent containsString:@"tail"]);
            XCTAssertFalse(update.document.document->findText("tail").empty());
        }
        [appended fulfill];
    }];
    [self waitForExpectations:@[appended] timeout:10];
    XCTAssertEqualObjects(stream.content, [initialText stringByAppendingString:suffixText]);
    XCTestExpectation *finished = [self expectationWithDescription:@"NUL stream finish"];
    [stream finishWithCompletion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        XCTAssertEqual(update.document.document->getSourceContent(), initial + suffix);
        XCTAssertEqual(update.document.document->getRawContent().find('\0'), std::string::npos);
        XCTAssertTrue([update.document.rawContent containsString:@"tail"]);
        [finished fulfill];
    }];
    [self waitForExpectations:@[finished] timeout:10];
    [stream cancel];
}

- (void)testTextSlicePreservesSemanticsAndOnlyRequestedSourceMap {
    auto item = md::InlineItem::textRun(std::string(8192, 'a'), {20, 8212});
    item.textSourceRanges.assign(item.text.size(), {20, 25});
    item.width = 120; item.height = 14; item.depth = 2;
    item.style.bold = true; item.style.code = true;
    item.role = md::HitRegionRoleLink;
    item.url = "https://example.com/slice";
    item.taskMark = "x"; item.stableNodeId = "stable"; item.interactionOwnerId = "owner";
    item.metadata = {{"key", "value"}};
    item.breakOpportunity.strength = md::BreakStrength::Allow;
    item.shapedText = std::make_shared<md::ShapedTextRun>();
    const auto slice = item.sliceText(8189, 8192);
    XCTAssertEqual(slice.text, std::string("aaa"));
    XCTAssertEqual(slice.textSourceRanges.size(), static_cast<size_t>(3));
    XCTAssertEqual(slice.sourceRange.start, 20); XCTAssertEqual(slice.sourceRange.end, 25);
    XCTAssertTrue(slice.style == item.style); XCTAssertEqual(slice.role, item.role);
    XCTAssertEqual(slice.url, item.url); XCTAssertEqual(slice.metadata, item.metadata);
    XCTAssertEqual(slice.taskMark, item.taskMark); XCTAssertEqual(slice.stableNodeId, item.stableNodeId);
    XCTAssertEqual(slice.interactionOwnerId, item.interactionOwnerId);
    XCTAssertEqual(slice.width, item.width); XCTAssertEqual(slice.height, item.height); XCTAssertEqual(slice.depth, item.depth);
    XCTAssertEqual(slice.breakOpportunity.strength, item.breakOpportunity.strength);
    XCTAssertTrue(slice.shapedText == nullptr);
    XCTAssertEqual(item.text.size(), static_cast<size_t>(8192));
    XCTAssertTrue(item.shapedText != nullptr);
}

- (void)testPreparedBidiKeepsIndependentImmutableLineOrder {
    const auto prepared = md::FriBidiResolver().prepare("abc אבג def");
    const auto originalRuns = prepared.paragraph.logicalRuns;
    const auto errors = runConcurrentWorkers(8, [&](size_t) {
        for (int repeat = 0; repeat < 20; ++repeat) {
            std::vector<size_t> offsets;
            if (!prepared.reorderLine(4, 10, offsets) || offsets != std::vector<size_t>{8, 6, 4}) throw std::runtime_error("Hebrew line order changed");
            if (!prepared.reorderLine(10, 14, offsets) || offsets != std::vector<size_t>{10, 11, 12, 13}) throw std::runtime_error("LTR line order changed");
            if (!prepared.reorderLine(0, 14, offsets) || offsets != std::vector<size_t>{0, 1, 2, 3, 8, 6, 4, 10, 11, 12, 13}) throw std::runtime_error("full paragraph order changed");
            if (prepared.reorderLine(14, 15, offsets) || !offsets.empty()) throw std::runtime_error("invalid line accepted");
        }
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
    XCTAssertEqual(prepared.paragraph.logicalRuns.size(), originalRuns.size());
}

- (void)testTextCacheByteBudgetsBypassOversizedValuesAndPreserveSourceMapping {
    const auto provider = md::PlatformFontProvider::blobProvider();
    std::atomic<int> loads{0};
    md::FontFallbackRuntime runtime([&](const md::PlatformFontBridgeRequest& request) { ++loads; return provider(request); }, md::PlatformFontProvider::coverageProvider());
    md::FontFallbackRuntimeOptions options;
    options.platform = md::PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = md::PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "System";
    options.shaperOptions.fontSize = 14;
    options.fallbackOptions = md::FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    options.maxBlobCacheBytes = 1;
    const auto first = runtime.shapeParagraph(md::InlineItem::textRun("cached text", {0, 11}), options);
    const int firstLoads = loads.load();
    const auto second = runtime.shapeParagraph(md::InlineItem::textRun("cached text", {500, 511}), options);
    XCTAssertTrue(first.ready && second.ready);
    XCTAssertGreaterThan(firstLoads, 0);
    XCTAssertEqual(loads.load(), firstLoads);
    XCTAssertGreaterThan(runtime.stats().shapingHits, static_cast<size_t>(0));
    XCTAssertGreaterThan(runtime.stats().fallbackPlanHits, static_cast<size_t>(0));
    for (const auto& run : second.runs) {
        XCTAssertGreaterThanOrEqual(run.sourceRange.start, 500);
        for (size_t glyph = 0; glyph < run.shapingResult().shapedRun.glyphs.size(); ++glyph) XCTAssertGreaterThanOrEqual(run.glyphSourceRange(glyph).start, 500);
    }
    runtime.clearCaches();
    options.maxBlobCacheBytes = options.maxCoverageCacheBytes = options.maxShapingCacheBytes = options.maxFallbackPlanCacheBytes = 1;
    for (int attempt = 0; attempt < 2; ++attempt) XCTAssertTrue(runtime.shapeParagraph(md::InlineItem::textRun("cached text", {0, 11}), options).ready);
    const auto stats = runtime.stats();
    XCTAssertEqual(stats.shapingHits, static_cast<size_t>(0));
    XCTAssertEqual(stats.fallbackPlanHits, static_cast<size_t>(0));
    XCTAssertEqual(stats.blobCacheBytes + stats.coverageCacheBytes + stats.shapingCacheBytes + stats.fallbackPlanCacheBytes, static_cast<size_t>(0));
    options.maxBlobCacheBytes = 64 * 1024 * 1024;
    options.maxCoverageCacheBytes = 4096; options.maxShapingCacheBytes = 8192; options.maxFallbackPlanCacheBytes = 16384;
    const auto errors = runConcurrentWorkers(4, [&](size_t worker) {
        for (size_t iteration = 0; iteration < 12; ++iteration) {
            const std::string text = "budget worker " + std::to_string(worker) + " iteration " + std::to_string(iteration);
            const auto result = runtime.shapeParagraph(md::InlineItem::textRun(text, {0, static_cast<int>(text.size())}), options);
            if (!result.ready) throw std::runtime_error("bounded cache changed shaping readiness");
            const auto current = runtime.stats();
            if (current.blobCacheBytes > options.maxBlobCacheBytes || current.coverageCacheBytes > options.maxCoverageCacheBytes ||
                current.shapingCacheBytes > options.maxShapingCacheBytes || current.fallbackPlanCacheBytes > options.maxFallbackPlanCacheBytes) throw std::runtime_error("cache exceeded payload budget");
        }
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str());
    runtime.clearCaches();
    XCTAssertEqual(runtime.stats().shapingCacheBytes, static_cast<size_t>(0));
}

- (void)testCachedFallbackKeepsSourceMapsAndMissingGlyphsIndependent {
    md::FontFallbackRuntime cached(md::PlatformFontProvider::blobProvider(), md::PlatformFontProvider::coverageProvider());
    md::FontFallbackRuntime uncached(md::PlatformFontProvider::blobProvider(), md::PlatformFontProvider::coverageProvider());
    md::FontFallbackRuntimeOptions options;
    options.platform = md::PlatformFontBridgeKind::IOSCoreText;
    options.fontGeneration = md::PlatformFontProvider::currentGeneration();
    options.shaperOptions.fontName = "System";
    options.shaperOptions.fontSize = 14;
    options.fallbackOptions = md::FontFallbackOptions::fromShapingOptions(options.shaperOptions);
    auto withoutCache = options;
    withoutCache.maxFallbackPlanCacheEntries = 0;
    const std::string text = "office file 中文 👨‍👩‍👧‍👦 العربية";
    for (int offset : {0, 700, 25, 0}) {
        auto item = md::InlineItem::textRun(text, {offset, offset + static_cast<int>(text.size())});
        // Entity-like many-to-one mapping must not leak into a later cache hit.
        if (offset == 25) item.textSourceRanges.assign(text.size(), {25, 31});
        const auto actual = cached.shapeParagraph(item, options);
        const auto expected = uncached.shapeParagraph(item, withoutCache);
        XCTAssertTrue(actual.ready && expected.ready);
        XCTAssertEqual(actual.missingGlyphCount, expected.missingGlyphCount);
        XCTAssertEqual(actual.runs.size(), expected.runs.size());
        for (size_t index = 0; index < std::min(actual.runs.size(), expected.runs.size()); ++index) {
            const auto& left = actual.runs[index];
            const auto& right = expected.runs[index];
            XCTAssertTrue(left.shapingResult().retainedFont.valid());
            XCTAssertEqual(left.shapingResult().shapedRun.text, item.text.substr(left.textStart, left.textEnd - left.textStart));
            const auto& leftFont = left.shapingResult().retainedFont;
            const auto& rightFont = right.shapingResult().retainedFont;
            XCTAssertEqual(leftFont.byteSize(), rightFont.byteSize());
            if (leftFont.byteSize() == rightFont.byteSize() && leftFont.byteSize() > 0)
                XCTAssertTrue(std::equal(leftFont.bytes(), leftFont.bytes() + leftFont.byteSize(), rightFont.bytes()));
            XCTAssertEqual(left.shapingResult().shapedRun.text, right.shapingResult().shapedRun.text);
            XCTAssertEqual(left.stableFontId(), right.stableFontId());
            XCTAssertEqual(left.sourceRange.start, right.sourceRange.start);
            XCTAssertEqual(left.sourceRange.end, right.sourceRange.end);
            XCTAssertEqual(left.shapingResult().shapedRun.glyphs.size(), right.shapingResult().shapedRun.glyphs.size());
            for (size_t glyph = 0; glyph < std::min(left.shapingResult().shapedRun.glyphs.size(), right.shapingResult().shapedRun.glyphs.size()); ++glyph) {
                const auto& a = left.shapingResult().shapedRun.glyphs[glyph];
                const auto& b = right.shapingResult().shapedRun.glyphs[glyph];
                XCTAssertEqual(a.glyphId, b.glyphId);
                XCTAssertEqualWithAccuracy(a.xAdvance, b.xAdvance, 1e-6);
                XCTAssertEqual(left.glyphSourceRange(glyph).start, right.glyphSourceRange(glyph).start);
                XCTAssertEqual(left.glyphSourceRange(glyph).end, right.glyphSourceRange(glyph).end);
            }
        }
    }
#if defined(DEBUG) && DEBUG
    XCTAssertGreaterThan(cached.stats().fallbackPlanHits, static_cast<size_t>(0));
#else
    XCTAssertEqual(cached.stats().fallbackPlanHits, static_cast<size_t>(0));
#endif
    md::FontFallbackRuntime missing(md::PlatformFontProvider::blobProvider(), [](const md::PlatformFontCoverageRequest&) {
        return md::PlatformFontCoverageResult();
    });
    for (int offset : {10, 100, 10}) {
        const auto result = missing.shapeParagraph(md::InlineItem::textRun("abc", {offset, offset + 3}), options);
        XCTAssertEqual(result.missingGlyphCount, static_cast<size_t>(3));
        XCTAssertFalse(result.ready);
    }
#if defined(DEBUG) && DEBUG
    XCTAssertGreaterThan(missing.stats().fallbackPlanHits, static_cast<size_t>(0));
#else
    XCTAssertEqual(missing.stats().fallbackPlanHits, static_cast<size_t>(0));
#endif
}

- (void)testBuildFailuresReportStageAndReasonThroughExistingCallback {
    for (bool duringPublish : {false, true}) {
        uint64_t checks = 0;
        md::ParagraphLayoutTransactionExecutionOptions options;
        options.currentFontGeneration = [&] { return duringPublish && ++checks == 1 ? uint64_t(1) : uint64_t(2); };
        auto runtime = std::make_shared<md::ParagraphLayoutRuntime>(nullptr, options, md::ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
        md::RenderDocumentBuilder builder;
        builder.setParagraphLayoutRuntime(runtime);
        std::vector<std::string> failures;
        builder.callback = [&](const std::string& reason) { failures.push_back(reason); };
        XCTAssertTrue(builder.build("---") == nullptr);
        XCTAssertEqual(failures.size(), static_cast<size_t>(1));
        if (!failures.empty()) XCTAssertEqual(failures.front(), duringPublish ? std::string("publish: font-generation-changed") : std::string("layout: font-generation-changed"));
    }
}

@end

@interface MarklinePublicAPIConcurrencyMatrixXCTest : XCTestCase
@end

@implementation MarklinePublicAPIConcurrencyMatrixXCTest

// Expand to real selectors so XCTest reports every matrix cell independently.
#define ML_PUBLIC_API_CASE(CONTENT, INDEX, FONT, FAMILY, WIDTH, SIZE) \
- (void)testConcurrent_##CONTENT##_##FONT##_W##WIDTH##_S##SIZE { \
    const auto errors = runPublicBuildScenario(4, 1, [](size_t worker, size_t) { \
        std::string source = publicApiMatrixMarkdown(INDEX); \
        if (worker >= 2) source = "request-" + std::to_string(worker) + "\n\n" + source; \
        MarklineParam *param = concurrentBuildParam(source, 0); \
        param.fontName = FAMILY; \
        param.maxWidth = WIDTH; \
        param.fontSize = SIZE; \
        if (worker >= 2) { \
            param.fontStyle = worker == 2 ? MarklineFontStyleBold : MarklineFontStyleItalic; \
            param.align = worker == 2 ? MarklineAlignCenter : MarklineAlignRight; \
            param.enableSemanticContentRightToLeft = worker == 3; \
        } \
        return param; \
    }); \
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"%s", error.c_str()); \
}

#define ML_PUBLIC_API_SIZES(CONTENT, INDEX, FONT, FAMILY, WIDTH) \
    ML_PUBLIC_API_CASE(CONTENT, INDEX, FONT, FAMILY, WIDTH, 12) \
    ML_PUBLIC_API_CASE(CONTENT, INDEX, FONT, FAMILY, WIDTH, 18) \
    ML_PUBLIC_API_CASE(CONTENT, INDEX, FONT, FAMILY, WIDTH, 26)

#define ML_PUBLIC_API_WIDTHS(CONTENT, INDEX, FONT, FAMILY) \
    ML_PUBLIC_API_SIZES(CONTENT, INDEX, FONT, FAMILY, 120) \
    ML_PUBLIC_API_SIZES(CONTENT, INDEX, FONT, FAMILY, 240) \
    ML_PUBLIC_API_SIZES(CONTENT, INDEX, FONT, FAMILY, 480)

#define ML_PUBLIC_API_FONTS(CONTENT, INDEX) \
    ML_PUBLIC_API_WIDTHS(CONTENT, INDEX, System, @"System") \
    ML_PUBLIC_API_WIDTHS(CONTENT, INDEX, PingFangSC, @"PingFangSC") \
    ML_PUBLIC_API_WIDTHS(CONTENT, INDEX, Menlo, @"Menlo")

ML_PUBLIC_API_FONTS(Empty, 0)
ML_PUBLIC_API_FONTS(Latin, 1)
ML_PUBLIC_API_FONTS(CJK, 2)
ML_PUBLIC_API_FONTS(RTL, 3)
ML_PUBLIC_API_FONTS(Emoji, 4)
ML_PUBLIC_API_FONTS(Entities, 5)
ML_PUBLIC_API_FONTS(Headings, 6)
ML_PUBLIC_API_FONTS(Lists, 7)
ML_PUBLIC_API_FONTS(Table, 8)
ML_PUBLIC_API_FONTS(CodeBlock, 9)
ML_PUBLIC_API_FONTS(InlineStyles, 10)
ML_PUBLIC_API_FONTS(QuoteHtml, 11)

#undef ML_PUBLIC_API_FONTS
#undef ML_PUBLIC_API_WIDTHS
#undef ML_PUBLIC_API_SIZES
#undef ML_PUBLIC_API_CASE

@end

@interface MarklinePublicAPIMarkdownCorpusXCTest : XCTestCase
@end

@implementation MarklinePublicAPIMarkdownCorpusXCTest

- (void)testCorpusContains300DistinctMarkdownStrings {
    const auto& samples = publicApiMarkdownCorpus();
    std::set<std::string> names, sources;
    XCTAssertEqual(samples.size(), static_cast<size_t>(300));
    XCTAssertEqual(samples.size(), static_cast<size_t>(PublicApiCorpusCase::Count));
    for (const auto& sample : samples) {
        XCTAssertTrue(names.insert(sample.name).second, @"Duplicate corpus name: %s", sample.name);
        XCTAssertTrue(sources.insert(sample.source).second, @"Duplicate Markdown string: %s", sample.name);
        XCTAssertNotNil([NSString stringWithUTF8String:sample.source], @"Invalid UTF-8: %s", sample.name);
    }
}

- (void)checkCorpusCase:(PublicApiCorpusCase)identifier {
    const size_t index = static_cast<size_t>(identifier);
    const auto& samples = publicApiMarkdownCorpus();
    const size_t offsets[] = {0, 1, 101, 211};
    const auto errors = runPublicBuildScenario(4, 1, [&](size_t worker, size_t) {
        const auto& sample = samples[(index + offsets[worker]) % samples.size()];
        MarklineParam *param = concurrentBuildParam(sample.source, worker);
        param.fontName = @[@"System", @"PingFangSC", @"Menlo"][(index + worker) % 3];
        param.maxWidth = 140.0 + ((index + worker) % 5) * 60.0;
        param.fontSize = 12.0 + ((index + worker) % 4) * 4.0;
        param.fontStyle = static_cast<MarklineFontStyle>(worker * 2);
        param.align = static_cast<MarklineAlign>(worker);
        param.enableSemanticContentRightToLeft = worker % 2 != 0;
        return param;
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"sample=%s: %s", samples[index].name, error.c_str());
}

#define ML_MARKDOWN_SAMPLE(NAME, SOURCE) \
- (void)testCorpus_##NAME { [self checkCorpusCase:PublicApiCorpusCase::NAME]; }
#include "public_api_markdown_corpus.inc"
#undef ML_MARKDOWN_SAMPLE

@end

@interface MarklinePublicAPILongMarkdownXCTest : XCTestCase
@end

@implementation MarklinePublicAPILongMarkdownXCTest

- (void)testLongCorpusLengthsAndUniqueness {
    const auto& profiles = public_api_long_corpus::profiles();
    XCTAssertEqual(profiles.size(), static_cast<size_t>(12));
    std::set<std::string> sources, names;
    for (size_t index = 0; index < profiles.size(); ++index) {
        XCTAssertTrue(names.insert(profiles[index].name).second);
        for (size_t kib : {static_cast<size_t>(6), static_cast<size_t>(18)}) {
            const auto source = public_api_long_corpus::document(index, kib * 1024);
            XCTAssertGreaterThanOrEqual(source.size(), kib * 1024);
            XCTAssertLessThan(source.size(), kib * 1024 + 2048);
            XCTAssertTrue(sources.insert(source).second);
            XCTAssertNotNil([NSString stringWithUTF8String:source.c_str()]);
        }
    }
    XCTAssertEqual(sources.size(), static_cast<size_t>(24));
}

- (void)checkLongProfile:(size_t)profile kib:(size_t)kib {
    const auto errors = runPublicBuildScenario(4, 1, [&](size_t worker, size_t) {
        const size_t index = (profile + worker * 5) % public_api_long_corpus::profiles().size();
        const auto source = public_api_long_corpus::document(index, kib * 1024);
        MarklineParam *param = concurrentBuildParam(source, worker);
        param.maxWidth = 240.0 + worker * 120.0;
        param.fontSize = worker % 2 == 0 ? 14.0 : 18.0;
        param.fontName = @[@"System", @"Menlo", @"PingFangSC", @"System"][worker];
        param.enableSemanticContentRightToLeft = worker == 3;
        return param;
    });
    for (const auto& error : errors) XCTAssertTrue(error.empty(), @"profile=%s minimumKiB=%zu: %s", public_api_long_corpus::profiles()[profile].name, kib, error.c_str());
}

#define ML_LONG_CASE(NAME, INDEX, KIB) \
- (void)testLong_##NAME##_##KIB##KiB { [self checkLongProfile:INDEX kib:KIB]; }
#define ML_LONG_PROFILE(NAME, INDEX) ML_LONG_CASE(NAME, INDEX, 6) ML_LONG_CASE(NAME, INDEX, 18)
ML_LONG_PROFILE(LatinParagraph, 0)
ML_LONG_PROFILE(CjkParagraph, 1)
ML_LONG_PROFILE(BidiParagraph, 2)
ML_LONG_PROFILE(WideTable, 3)
ML_LONG_PROFILE(CppCodeBlock, 4)
ML_LONG_PROFILE(JsonCodeBlock, 5)
ML_LONG_PROFILE(NestedLists, 6)
ML_LONG_PROFILE(NestedQuotes, 7)
ML_LONG_PROFILE(InlineStyles, 8)
ML_LONG_PROFILE(GraphemeParagraph, 9)
ML_LONG_PROFILE(MixedChapters, 10)
ML_LONG_PROFILE(ManyBlocks, 11)
#undef ML_LONG_PROFILE
#undef ML_LONG_CASE

@end

@interface MarklineStreamBenchmarkXCTest : XCTestCase
@end

@implementation MarklineStreamBenchmarkXCTest
// Opt-in real-layout benchmark: 200 gallery inputs, background construction,
// main-thread first playback query. Geometry checks are outside the timed spans.
- (void)testPlaybackPreparationCostAndGeometry {
    XCTSkipUnless([NSProcessInfo.processInfo.environment[@"MARKLINE_RUN_BENCHMARKS"] isEqualToString:@"1"], @"Run the playback benchmark explicitly.");
    XCTAssertTrue(NSThread.isMainThread);
    NSString *path = [NSBundle.mainBundle pathForResource:@"markline_production_gallery" ofType:@"plist"];
    NSArray<NSString *> *samples = [NSArray arrayWithContentsOfFile:path];
    XCTAssertGreaterThan(samples.count, 20u);
    NSString *source = [samples componentsJoinedByString:@"\n\n"];
    const auto cpu = [] { struct timespec t{}; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; };
    const bool pendingOnly = [NSProcessInfo.processInfo.environment[@"MARKLINE_PLAYBACK_PENDING_ONLY"] isEqualToString:@"1"];
    NSString *input = pendingOnly ? [@"" stringByPaddingToLength:200 withString:@"x" startingAtIndex:0] : source;
    const auto footprint = [] { task_vm_info_data_t info{}; mach_msg_type_number_t count = TASK_VM_INFO_COUNT; return task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS ? uint64_t(info.phys_footprint) : uint64_t(0); };
    const auto heap = [] { malloc_statistics_t stats{}; malloc_zone_statistics(nullptr, &stats); return uint64_t(stats.size_in_use); };
    const auto mix = [](uint64_t& value, uint64_t part) { value ^= part + 0x9e3779b97f4a7c15ull + (value << 6) + (value >> 2); };
    const auto bits = [](double value) { uint64_t result; std::memcpy(&result, &value, sizeof(result)); return result; };
    id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
    [MarklineEngine registerImageDownloader:[MarklineDeferredImageDownloader new]];
    NSMutableArray<NSString *> *reference = [NSMutableArray array];
    dispatch_queue_t queue = dispatch_queue_create("com.markline.playback-benchmark", DISPATCH_QUEUE_SERIAL);
    @try {
        for (NSUInteger round = 0; round < 5; ++round) {
            @autoreleasepool {
                MarklineParam *param = [MarklineParam new];
                param.maxWidth = 360; param.fontSize = 16; param.fontName = @"System"; param.lineSpace = 0.35;
                auto builder = [MarklineEngine buildDocumentBuilderWithParam:param];
                auto runtime = [MarklineEngine paragraphLayoutRuntimeWithParam:param];
                md::StreamDocumentBuildContext context(builder, runtime, {}, {}, true, true);
                md::StreamRenderSession session;
                auto *contextPtr = &context; auto *sessionPtr = &session;
                if (pendingOnly) {
                    const auto seed = session.replace(std::string(source.UTF8String) + "\n\n![pending(");
                    dispatch_sync(queue, ^{
                        md::StreamPreparedDocument prepared;
                        auto result = sessionPtr->render(seed, [&](const std::string& content, uint64_t revision) {
                            prepared = contextPtr->prepare(content, revision, *sessionPtr);
                            return prepared.document;
                        });
                        XCTAssertTrue(result.published());
                        if (result.published()) contextPtr->commit(prepared);
                    });
                }
                const uint64_t footprintStart = footprint(), heapStart = heap();
                __block uint64_t peakFootprint = footprintStart, peakHeap = heapStart;
#if MARKLINE_STREAM_PROFILING_ENABLED
                md::diagnostics::StreamWorkMetrics stageMetrics;
                auto *metricsPtr = &stageMetrics;
#endif
                double prepareMs = 0, coldMs = 0, warmMs = 0, collectMs = 0, maxColdMs = 0;
                NSUInteger offset = 0, documents = 0;
                uint64_t checksum = 0;
                for (NSUInteger chunk = 1; chunk <= 201; ++chunk) {
                    @autoreleasepool {
                        md::StreamRenderRequest request;
                        if (chunk == 201) request = session.finish();
                        else {
                            NSUInteger end = input.length * chunk / 200;
                            if (end > 0 && end < input.length) end = NSMaxRange([input rangeOfComposedCharacterSequenceAtIndex:end - 1]);
                            end = MAX(offset, end);
                            NSString *part = [input substringWithRange:NSMakeRange(offset, end - offset)];
                            request = session.append(part.UTF8String ? part.UTF8String : "");
                            offset = end;
                        }
                        __block std::shared_ptr<md::RenderDocument> document;
                        __block double prepareCpu = 0;
                        dispatch_sync(queue, ^{
#if MARKLINE_STREAM_PROFILING_ENABLED
                            const md::diagnostics::StreamWorkCapture capture(metricsPtr);
#endif
                            const double start = cpu();
                            md::StreamPreparedDocument prepared;
                            auto result = sessionPtr->render(request, [&](const std::string& content, uint64_t revision) {
                                prepared = contextPtr->prepare(content, revision, *sessionPtr);
                                return prepared.document;
                            });
                            prepareCpu = cpu() - start;
                            // Sample while the previous publication and new document coexist.
                            // Allocator/OS sampling is outside the CPU-timed spans.
                            peakFootprint = std::max(peakFootprint, footprint());
                            peakHeap = std::max(peakHeap, heap());
                            const double commitStart = cpu();
                            if (result.published()) { contextPtr->commit(prepared); document = result.document(); }
                            prepareCpu += cpu() - commitStart;
                        });
                        prepareMs += prepareCpu;
                        XCTAssertTrue(document != nullptr, @"chunk %lu", (unsigned long)chunk);
                        if (!document) continue;
                        ++documents;
                        const auto snapshot = document->getRenderTree()->renderSnapshot();
                        double start = cpu();
                        auto units = md::textgeometry::collectUnits(*snapshot);
                        collectMs += cpu() - start;
                        start = cpu();
                        auto frame = document->playbackFrame(0, -1, false);
                        const double cold = cpu() - start;
                        coldMs += cold; maxColdMs = std::max(maxColdMs, cold);
                        start = cpu();
                        auto cached = document->playbackFrame(0, -1, false);
                        warmMs += cpu() - start;
                        XCTAssertEqual(frame.total, cached.total);
                        for (const auto& unit : units) {
                            mix(checksum, unit.sourceRange.start); mix(checksum, unit.sourceRange.end);
                            mix(checksum, std::hash<std::string>{}(unit.text));
                            mix(checksum, std::hash<std::string>{}(unit.blockContainerId));
                            mix(checksum, bits(unit.rect.x)); mix(checksum, bits(unit.rect.y));
                            mix(checksum, bits(unit.rect.width)); mix(checksum, bits(unit.rect.height));
                            mix(checksum, unit.decodedTextOffset); mix(checksum, static_cast<int>(unit.direction));
                        }
                        for (double fraction : {0.0, 0.01, 0.25, 0.5, 0.9, 1.0}) {
                            auto sample = document->playbackFrame(frame.total * fraction);
                            mix(checksum, bits(sample.total)); mix(checksum, sample.sourceEnd);
                            mix(checksum, bits(sample.contentHeight)); mix(checksum, std::hash<std::string>{}(sample.text));
                            for (const auto& clip : sample.clips) {
                                mix(checksum, bits(clip.x)); mix(checksum, bits(clip.y));
                                mix(checksum, bits(clip.width)); mix(checksum, bits(clip.height));
                            }
                        }
                    }
                }
                NSString *signature = [NSString stringWithUTF8String:std::to_string(checksum).c_str()];
                if (round == 0) [reference addObject:signature];
                else XCTAssertEqualObjects(signature, reference.firstObject);
                NSMutableDictionary *details = [NSMutableDictionary dictionary];
#if MARKLINE_STREAM_PROFILING_ENABLED
                NSArray<NSString *> *stageNames = @[@"parse", @"layout", @"publish", @"playbackCollect", @"playbackRows", @"playbackAssign", @"playbackGraphemes", @"playbackEmit"];
                for (NSUInteger i = 0; i < stageNames.count; ++i) {
                    const auto& stage = stageMetrics.stages[i];
                    details[stageNames[i]] = @{@"count":@(stage.count), @"cpuMs":@(stage.cpuNanoseconds / 1e6), @"wallMs":@(stage.nanoseconds / 1e6)};
                }
#endif
                NSDictionary *row = @{@"round":@(round), @"pendingOnly":@(pendingOnly), @"sampledFootprintPeakDeltaMiB":@((peakFootprint - footprintStart) / 1048576.0), @"sampledHeapPeakDeltaMiB":@((peakHeap - heapStart) / 1048576.0), @"warmup":@(round == 0), @"sourceUTF16":@(source.length), @"documents":@(documents), @"prepareCpuMs":@(prepareMs), @"firstPlaybackCpuMs":@(coldMs), @"cachedPlaybackCpuMs":@(warmMs), @"maxFirstPlaybackCpuMs":@(maxColdMs), @"collectCpuMs":@(collectMs), @"constructionPlusFirstPlaybackCpuMs":@(prepareMs + coldMs), @"signature":signature, @"stages":details};
                NSData *data = [NSJSONSerialization dataWithJSONObject:row options:0 error:nil];
                NSLog(@"MARKLINE_PLAYBACK_COST %@", [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]);
            }
        }
    } @finally { [MarklineEngine registerImageDownloader:previous]; }
}

// Measures the large-message demo with fresh builders; UIKit painting excludes image downloads.
- (void)testLargeMessageParseLayoutAndFirstViewportPaintBenchmark {
    NSString *path = [NSBundle.mainBundle pathForResource:@"markline_production_gallery" ofType:@"plist"];
    NSArray<NSString *> *samples = [NSArray arrayWithContentsOfFile:path];
    XCTAssertGreaterThan(samples.count, 20u);
    if (samples.count == 0) return;
    NSString *source = [samples componentsJoinedByString:@"\n\n"];
    const std::string content(source.UTF8String);
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
    [MarklineEngine registerImageDownloader:[MarklineDeferredImageDownloader new]];
    NSMutableArray<NSDictionary *> *rounds = [NSMutableArray array];
    const auto milliseconds = [](std::chrono::steady_clock::time_point start) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    };
    @try {
        for (NSInteger index = 0; index < 11; ++index) {
            @autoreleasepool {
                MLTableViewCellModel *model = [MLTableViewCellModel new];
                model.rawString = source;
                MarklineParam *demoParam = model.param;
                const auto totalStart = std::chrono::steady_clock::now();
                MarklineParam *param = [MarklineEngine snapshotParam:demoParam];
                auto builder = [MarklineEngine buildDocumentBuilderWithParam:param];
                builder->setParagraphLayoutRuntime([MarklineEngine paragraphLayoutRuntimeWithParam:param]);
                const double setupMs = milliseconds(totalStart);
                const auto parseStart = std::chrono::steady_clock::now();
                builder->parse(content);
                const double parseMs = milliseconds(parseStart);
                const auto buildStart = std::chrono::steady_clock::now();
                auto core = builder->buildParsed();
                const double postParseMs = milliseconds(buildStart);
                MarklineDocument *document = [MarklineDocument new];
                document.document = core;
                document.param = param;
                const double totalMs = milliseconds(totalStart);
                XCTAssertTrue(core != nullptr);
                if (!core) return;
                const auto profile = builder->buildProfile();
                const auto bindStart = std::chrono::steady_clock::now();
                UIScrollView *viewport = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, param.maxWidth, 700)];
                viewport.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
                MarklineView *view = [[MarklineView alloc] initWithDocument:document];
                view.frame = CGRectMake(0, 0, param.maxWidth, document.height);
                [viewport addSubview:view];
                viewport.contentSize = view.bounds.size;
                [viewport layoutIfNeeded];
                [view layoutIfNeeded];
                const double bindMs = milliseconds(bindStart);
                // Allocate only a screen-sized bitmap, outside the draw timer.
                UIGraphicsBeginImageContextWithOptions(viewport.bounds.size, YES, UIScreen.mainScreen.scale);
                CGContextRef context = UIGraphicsGetCurrentContext();
                XCTAssertTrue(context != nullptr);
                if (!context) { UIGraphicsEndImageContext(); return; }
                const auto paintStart = std::chrono::steady_clock::now();
                CGContextSaveGState(context);
                [view paintDocumentInRect:viewport.bounds];
                CGContextFlush(context);
                CGContextRestoreGState(context);
                const double paintMs = milliseconds(paintStart);
                UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
                XCTAssertNotNil(image);
                if (index == 0) {
                    XCTAttachment *attachment = [XCTAttachment attachmentWithImage:image];
                    attachment.name = @"Large message benchmark first viewport";
                    attachment.lifetime = XCTAttachmentLifetimeKeepAlways;
                    [self addAttachment:attachment];
                }
                UIGraphicsEndImageContext();
                [rounds addObject:@{@"index": @(index), @"setupMs": @(setupMs), @"parseMs": @(parseMs),
                    @"postParseBuildMs": @(postParseMs), @"totalBuildMs": @(totalMs), @"bindMs": @(bindMs),
                    @"firstViewportPaintMs": @(paintMs), @"documentHeight": @(document.height),
#if defined(DEBUG) && DEBUG
                    @"renderObjectsMs": @(profile.renderObjectBuildNanoseconds / 1e6),
                    @"measureLayoutMs": @(profile.measureLayoutNanoseconds / 1e6),
                    @"projectionMs": @(profile.fragmentProjectionNanoseconds / 1e6),
                    @"publicationMs": @(profile.publicationNanoseconds / 1e6),
#endif
                }];
            }
        }
        NSDictionary *report = @{@"utf8Bytes": @(content.size()), @"utf16Units": @(source.length),
            @"sampleCount": @(samples.count), @"width": @(UIScreen.mainScreen.bounds.size.width - 32),
            @"viewportHeight": @700, @"scale": @(UIScreen.mainScreen.scale), @"fontSize": @14,
            @"osVersion": UIDevice.currentDevice.systemVersion, @"rounds": rounds};
        NSData *json = [NSJSONSerialization dataWithJSONObject:report options:0 error:nil];
        NSLog(@"MARKLINE_LARGE_MESSAGE_BENCHMARK %@", [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding]);
    } @finally {
        MarklineParam.imageDownloaderDelegate = previous;
    }
}

- (void)testRetainedParagraphProjectionRebuildsWhenAbsoluteCoordinatesMove {
    auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320; param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    builder->setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
    auto document = builder->build("First **paragraph** <u>underline</u> ~~strike~~ and `code`.\n\nSecond [link](https://example.com).");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    auto original = document->getRenderTree();
    const auto* first = dynamic_cast<const md::ParagraphRenderNode*>(original->layoutRoot()->children().front());
    XCTAssertTrue(first && first->fragmentProjection());
    if (!first || !first->fragmentProjection()) return;
    const auto cached = first->fragmentProjection();
    const auto originalGlyph = std::find_if(original->renderSnapshot()->fragments().begin(), original->renderSnapshot()->fragments().end(), [](const md::FrameRenderItem& item) { return item.retainedGlyphRun != nullptr; });
    XCTAssertTrue(originalGlyph != original->renderSnapshot()->fragments().end());
    if (originalGlyph == original->renderSnapshot()->fragments().end()) return;
    const double originalX = originalGlyph->retainedGlyphRun->originX;
    const double originalY = originalGlyph->retainedGlyphRun->baselineY;
    for (int mode = 0; mode < 3; ++mode) {
        auto root = original->layoutRoot()->clone();
        root->setReusesCommittedLayout(true);
        if (mode == 1) {
            auto rect = root->children().front()->rect(); rect.x += 11; rect.y += 27;
            root->children().front()->setRect(rect);
        } else if (mode == 2) {
            auto rect = root->rect(); rect.x += 7; rect.y += 13; root->setRect(rect);
        }
        md::RenderTree::BuildProfile profile;
        auto tree = md::RenderTree::build(std::move(root), &profile);
        const auto& before = original->renderSnapshot()->fragments();
        const auto& after = tree->renderSnapshot()->fragments();
        XCTAssertEqual(before.size(), after.size());
        for (size_t index = 0; index < std::min(before.size(), after.size()); ++index) {
            const bool moved = mode == 2 || (mode == 1 && before[index].nodeId == first->nodeId());
            XCTAssertEqual(after[index].textData().text, before[index].textData().text);
#if defined(DEBUG) && DEBUG
            XCTAssertEqual(after[index].styleToken, before[index].styleToken);
#endif
            XCTAssertEqual(after[index].rect.x, before[index].rect.x + (moved ? (mode == 1 ? 11 : 7) : 0));
            XCTAssertEqual(after[index].rect.y, before[index].rect.y + (moved ? (mode == 1 ? 27 : 13) : 0));
        }
        const auto* next = dynamic_cast<const md::ParagraphRenderNode*>(tree->layoutRoot()->children().front());
        XCTAssertTrue(next && next->fragmentProjection());
        if (!next || !next->fragmentProjection()) continue;
        if (mode == 0) {
            XCTAssertEqual(next->fragmentProjection(), cached);
#if defined(DEBUG) && DEBUG
            XCTAssertEqual(profile.metrics.paragraphCount, 0u);
#endif
#if defined(DEBUG) && DEBUG
            XCTAssertEqual(profile.metrics.reusedParagraphCount, 2u);
#endif
        } else {
            XCTAssertNotEqual(next->fragmentProjection(), cached);
#if defined(DEBUG) && DEBUG
            XCTAssertEqual(profile.metrics.paragraphCount, mode == 1 ? 1u : 2u);
#endif
        }
        const auto glyph = std::find_if(tree->renderSnapshot()->fragments().begin(), tree->renderSnapshot()->fragments().end(), [](const md::FrameRenderItem& item) { return item.retainedGlyphRun != nullptr; });
        XCTAssertTrue(glyph != tree->renderSnapshot()->fragments().end());
        if (glyph != tree->renderSnapshot()->fragments().end()) {
            XCTAssertEqual(glyph->retainedGlyphRun->originX, originalX + (mode == 1 ? 11 : mode == 2 ? 7 : 0));
            XCTAssertEqual(glyph->retainedGlyphRun->baselineY, originalY + (mode == 1 ? 27 : mode == 2 ? 13 : 0));
        }
        XCTAssertEqual(originalGlyph->retainedGlyphRun->originX, originalX);
        XCTAssertEqual(originalGlyph->retainedGlyphRun->baselineY, originalY);
    }
    auto reset = original->layoutRoot()->clone();
    auto* paragraph = dynamic_cast<md::ParagraphRenderNode*>(reset->children().front().get());
    XCTAssertTrue(paragraph != nullptr);
    if (paragraph) {
        paragraph->setInlineItems(paragraph->inlineItems());
        XCTAssertFalse(paragraph->fragmentProjection());
        XCTAssertFalse(paragraph->transactionResult());
    }
}

- (void)testParagraphProjectionIsInvalidatedByWidthFontAndPaintChanges {
    for (int mode = 0; mode < 3; ++mode) {
        auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320; param->fontSize = 16;
        auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
        auto style = md::MLLayoutConfig::Instance().snapshot(); builder->setLayoutStyle(style);
        md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16));
        md::StreamRenderSession session;
        const auto request = session.replace("Stable [link](https://example.com).\n\nTail");
        auto first = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(first.document != nullptr); XCTAssertTrue(context.commit(first));
        if (mode == 0) { param->maxWidth = 200; builder->setBuildParam(param); }
        else if (mode == 1) { param->fontSize = 22; builder->setBuildParam(param); }
        else {
            style.linkForegroundColor = md::FactoryProvider::getInstance()->getGraphicsFactory()->createColor(180, 40, 20);
            builder->setLayoutStyle(style);
        }
        const auto update = session.replace(session.content());
        auto next = context.prepare(session.content(), update.revision(), session);
        XCTAssertTrue(next.document != nullptr);
#if defined(DEBUG) && DEBUG
        XCTAssertEqual(next.profile.metrics.reusedParagraphCount, 0u);
#endif
#if defined(DEBUG) && DEBUG
        XCTAssertGreaterThan(next.profile.metrics.paragraphCount, 0u);
#endif
    }
}

- (void)testIndependentClonesShareReadOnlyParagraphPayloadsConcurrently {
    auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320; param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    builder->setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
    auto document = builder->build("First **paragraph**.\n\nSecond paragraph.");
    XCTAssertTrue(document != nullptr);
    if (!document) return;
    auto tree = document->getRenderTree();
    const auto* first = dynamic_cast<const md::ParagraphRenderNode*>(tree->layoutRoot()->children().front());
    XCTAssertTrue(first && first->fragmentProjection());
    if (!first || !first->fragmentProjection()) return;
    auto payload = first->fragmentProjection();
    std::vector<int> failures(8, 0);
    std::vector<std::thread> workers;
    for (size_t index = 0; index < failures.size(); ++index) workers.emplace_back([&, index] {
        for (int round = 0; round < 8; ++round) {
            auto root = tree->layoutRoot()->clone(); root->setReusesCommittedLayout(true);
            md::RenderTree::BuildProfile profile;
            auto next = md::RenderTree::build(std::move(root), &profile);
            const auto* paragraph = dynamic_cast<const md::ParagraphRenderNode*>(next->layoutRoot()->children().front());
            if (!paragraph || paragraph->fragmentProjection() != payload) ++failures[index];
#if defined(DEBUG) && DEBUG
            if (profile.metrics.reusedParagraphCount != 2 || profile.metrics.glyphCount != 0) ++failures[index];
#endif
        }
    });
    for (auto& worker : workers) worker.join();
    for (int failure : failures) XCTAssertEqual(failure, 0);
}

#if defined(DEBUG) && DEBUG
- (void)testBuildStageCostsForTailBlockAndFinish {
    const bool benchmark = [NSProcessInfo.processInfo.environment[@"MARKLINE_RUN_BENCHMARKS"] isEqualToString:@"1"];
    const int rounds = benchmark ? 12 : 1;
    for (const std::string scenario : {"tail_append", "block_append", "finish", "block_containers", "wrapped_code"}) {
        for (bool reuse : {false, true}) for (int round = 0; round < rounds; ++round) {
            auto param = std::make_shared<md::MLBuildParam>(); param->maxWidth = 320; param->fontSize = 16;
            auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
            if (scenario == "wrapped_code") {
                auto style = md::MLLayoutConfig::Instance().snapshot(); style.wrapsCodeBlockLines = true; builder->setLayoutStyle(style);
            }
            md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), {}, {}, reuse);
            md::StreamRenderSession session;
            std::string source;
            for (size_t i = 0; i < 20; ++i) source += "Stable **paragraph** " + std::to_string(i) + " with [a link](https://example.com), 中文 and العربية.\n\n";
            if (scenario == "block_containers") for (size_t i = 0; i < 30; ++i) source += "```cpp\nint value = 123456789; // long long long code line\nreturn value;\n```\n\n";
            if (scenario == "wrapped_code") for (size_t i = 0; i < 10; ++i) source += "```cpp\nconst auto value = calculate(12345, 67890); // long highlighted code line that wraps\nreturn value + 42;\n```\n\n";
            source += "Mutable tail";
            const auto build = [&](const md::StreamRenderRequest& request) {
                md::StreamPreparedDocument prepared;
                auto result = session.render(request, [&](const std::string& content, uint64_t revision) { prepared = context.prepare(content, revision, session); return prepared.document; });
                XCTAssertTrue(result.published());
                if (result.published()) XCTAssertTrue(context.commit(prepared));
                return prepared;
            };
            auto initial = build(session.replace(source));
            if (!initial.document) return;
            const auto request = scenario == "finish" ? session.finish() : session.append(scenario == "block_append" ? "\n\nNew **paragraph** with 中文.\n\n" : " more 中文 text\n\n");
            auto prepared = build(request);
            if (!prepared.document) return;
            const auto& p = prepared.profile;
            const auto& m = p.metrics;
            const auto tree = prepared.document->getRenderTree();
            XCTAssertEqual(m.fragmentCount, tree->renderSnapshot()->fragments().size());
            XCTAssertEqual(m.nodeCount, tree->renderSnapshot()->nodes().size());
            XCTAssertEqual(m.commandCount, prepared.document->renderPlan()->commands.size());
            XCTAssertGreaterThan(m.paragraphCount + m.reusedParagraphCount, 0u);
            XCTAssertGreaterThan(m.glyphCount + m.reusedGlyphCount, 0u);
            if (reuse) {
                XCTAssertGreaterThanOrEqual(m.reusedParagraphCount, 19u);
                if (scenario != "wrapped_code") XCTAssertLessThanOrEqual(m.paragraphCount, scenario == "block_containers" ? 61u : scenario == "block_append" ? 3u : 2u);
            } else XCTAssertEqual(m.reusedParagraphCount, 0u);
            if (!benchmark && scenario == "wrapped_code") XCTAssertGreaterThan(m.avoidedTextRunCount, 0u);
            XCTAssertGreaterThanOrEqual(p.fragmentProjectionNanoseconds, m.paragraphProjectionNanoseconds + m.headingResolutionNanoseconds);
            XCTAssertGreaterThanOrEqual(p.interactionIndexNanoseconds, m.nodeCollectionNanoseconds + m.nodeLookupNanoseconds + m.interactionRegionNanoseconds);
            XCTAssertGreaterThanOrEqual(p.publicationNanoseconds, m.commandBuildNanoseconds + m.planValidationNanoseconds + m.planFreezeNanoseconds + m.blockContainerSplitNanoseconds + m.publicationSwapNanoseconds + m.sourceCopyNanoseconds);
            auto freshBuilder = std::make_shared<md::RenderDocumentBuilder>(param);
            if (scenario == "wrapped_code") {
                auto style = md::MLLayoutConfig::Instance().snapshot(); style.wrapsCodeBlockLines = true; freshBuilder->setLayoutStyle(style);
            }
            freshBuilder->setParagraphLayoutRuntime(createIOSParagraphRuntime("System", 16));
            auto fresh = freshBuilder->build(session.content());
            XCTAssertNotEqual(fresh, nullptr);
            if (!fresh) return;
            const auto& actual = tree->renderSnapshot()->fragments();
            const auto& expected = fresh->getRenderTree()->renderSnapshot()->fragments();
            std::unordered_set<const md::GlyphRunPaintContract*> initialRuns;
            for (const auto& fragment : initial.document->getRenderTree()->renderSnapshot()->fragments()) if (fragment.retainedGlyphRun) initialRuns.insert(fragment.retainedGlyphRun.get());
            size_t sharedRuns = 0;
            for (const auto& fragment : actual) if (fragment.retainedGlyphRun && initialRuns.count(fragment.retainedGlyphRun.get())) ++sharedRuns;
            if (reuse) XCTAssertGreaterThan(sharedRuns, 0u);
            else XCTAssertEqual(sharedRuns, 0u);
            XCTAssertEqual(actual.size(), expected.size());
            for (size_t i = 0; i < std::min(actual.size(), expected.size()); ++i) {
                if (!benchmark && scenario == "wrapped_code" && actual[i].retainedGlyphRun && !actual[i].blockContainerId.empty()) {
                    XCTAssertTrue(actual[i].textData().textRuns.empty());
                    XCTAssertEqual(actual[i].textData().textRuns.capacity(), 0u);
                }
                XCTAssertEqual(actual[i].textData().text, expected[i].textData().text);
#if defined(DEBUG) && DEBUG
                XCTAssertEqual(actual[i].styleToken, expected[i].styleToken);
#endif
                XCTAssertEqual(actual[i].rect.x, expected[i].rect.x); XCTAssertEqual(actual[i].rect.y, expected[i].rect.y);
                XCTAssertEqual(actual[i].rect.width, expected[i].rect.width); XCTAssertEqual(actual[i].rect.height, expected[i].rect.height);
                XCTAssertEqual(actual[i].baseline, expected[i].baseline);
                XCTAssertEqual(actual[i].sourceRange.start, expected[i].sourceRange.start); XCTAssertEqual(actual[i].sourceRange.end, expected[i].sourceRange.end);
            }
            if (benchmark && round < 2) continue;
            NSMutableDictionary *sample = [@{@"scenario": @(scenario.c_str()), @"reuse": @(reuse), @"round": @(benchmark ? round - 2 : round),
                @"projectionNanoseconds": @(p.fragmentProjectionNanoseconds), @"indexNanoseconds": @(p.interactionIndexNanoseconds),
                @"publicationNanoseconds": @(p.publicationNanoseconds), @"totalNanoseconds": @(p.totalNanoseconds),
                @"reusedBlockCount": @(p.reusedRenderObjectBlockCount), @"parsedBytes": @(p.parse.parsedBytes)} mutableCopy];
            for (const auto& entry : m.values()) sample[@(entry.first.c_str())] = @(entry.second);
            NSData *json = [NSJSONSerialization dataWithJSONObject:sample options:NSJSONWritingSortedKeys error:nil];
            fprintf(stdout, "MARKLINE_BUILD_STAGES %s\n", [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding].UTF8String);
        }
    }
}
#endif


#if defined(DEBUG) && DEBUG
- (void)testStreamPerformanceBaseline {
    XCTSkipUnless([NSProcessInfo.processInfo.environment[@"MARKLINE_RUN_BENCHMARKS"] isEqualToString:@"1"], @"Run scripts/benchmark_stream.rb to collect performance samples.");
    const auto paragraphs = [](size_t count) {
        std::string source;
        for (size_t index = 0; index < count; ++index) {
            source += "Paragraph " + std::to_string(index) + " has **bold**, `code`, [link](https://example.com), 中文 and العربية.\n\n";
        }
        return source;
    };
    std::string table = "| Name | Description |\n| --- | --- |\n";
    for (size_t index = 0; index < 16; ++index) table += "| Row " + std::to_string(index) + " | text **bold** and code |\n";
    const std::vector<std::pair<std::string, std::string>> workloads = {
        {"long_text", paragraphs(80)}, {"frequent_append", paragraphs(12)}, {"table", table + "\n"},
        {"attachments", paragraphs(12) + "![image](https://example.com/benchmark.png)\n\n"}, {"paint_only", paragraphs(30) + "> quote\n\n"}
    };
    auto factory = md::FactoryProvider::getInstance()->getGraphicsFactory();
    const auto colors = std::vector<std::shared_ptr<md::Color>>{factory->createColor(20, 80, 160), factory->createColor(160, 60, 20)};
    for (const auto& workload : workloads) {
        for (bool reuse : {false, true}) {
            md::ResourceSizeRegistry::shared().clear();
            auto param = std::make_shared<md::MLBuildParam>();
            param->maxWidth = 320.0;
            param->fontSize = 16.0;
            auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
            installIOSImageProvider(*builder);
            auto style = md::MLLayoutConfig::Instance().snapshot();
            style.linkForegroundColor = colors[0];
            builder->setLayoutStyle(style);
            md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), {}, {}, reuse);
            md::StreamRenderSession session;
            const auto build = [&](const md::StreamRenderRequest& request) {
                md::StreamPreparedDocument prepared;
                const auto result = session.render(request, [&](const std::string& content, uint64_t revision) {
                    prepared = context.prepare(content, revision, session);
                    return prepared.document;
                });
                XCTAssertTrue(result.published());
                if (result.published()) context.commit(prepared);
                return prepared;
            };
            auto initial = build(session.replace(workload.second + "Tail"));
            if (!initial.document) return;
            for (size_t round = 0; round < 12; ++round) {
                if (workload.first == "paint_only") {
                    style.linkForegroundColor = colors[(round + 1) % colors.size()];
                    builder->setLayoutStyle(style);
                }
                if (workload.first == "attachments") md::ResourceSizeRegistry::shared().publish("https://example.com/benchmark.png", {400.0, 200.0 + round * 4.0, 0.0});
                auto prepared = build(workload.first == "paint_only" ? session.replace(session.content()) : session.append(workload.first == "frequent_append" ? " x" : " more text"));
                if (!prepared.document) return;
                if (round < 2) continue;
                size_t transactions = 0, cacheHits = 0, retainedParagraphs = 0;
                std::function<void(const md::RenderNode&, bool)> count = [&](const md::RenderNode& node, bool retained) {
                    retained = retained || node.reusesCommittedLayout();
                    if (node.kind() == md::RenderNodeKind::Paragraph) {
                        const auto& result = static_cast<const md::ParagraphRenderNode&>(node).transactionResult();
                        if (result) {
                            if (retained) ++retainedParagraphs;
                            else { ++transactions; if (result->cacheHit) ++cacheHits; }
                        }
                    }
                    for (const auto* child : node.children()) if (child) count(*child, retained);
                };
                count(*prepared.document->getRenderTree()->layoutRoot(), false);
                const auto& p = prepared.profile;
                const auto ms = [](uint64_t ns) { return ns / 1000000.0; };
                NSDictionary *sample = @{
                    @"workload": @(workload.first.c_str()), @"render_reuse": @(reuse), @"sample": @(round - 2), @"input_bytes": @(p.parse.inputBytes),
                    @"parse_ms": @(ms(p.parse.parseNanoseconds)), @"parser_ms": @(ms(p.parse.parserNanoseconds)), @"ast_clone_ms": @(ms(p.parse.astCloneNanoseconds)), @"snapshot_ms": @(ms(p.parse.snapshotNanoseconds)),
                    @"build_ms": @(ms(p.renderObjectBuildNanoseconds)), @"render_clone_ms": @(ms(p.cloneNanoseconds)), @"measure_ms": @(ms(p.measureNanoseconds)), @"placement_ms": @(ms(p.placementNanoseconds)),
                    @"projection_ms": @(ms(p.fragmentProjectionNanoseconds)), @"interaction_index_ms": @(ms(p.interactionIndexNanoseconds)), @"publication_ms": @(ms(p.publicationNanoseconds)), @"baseline_commit_ms": @(ms(p.baselineCommitNanoseconds)), @"total_ms": @(ms(p.totalNanoseconds)),
                    @"reused_blocks": @(p.reusedRenderObjectBlockCount), @"paragraph_transactions": @(transactions), @"paragraph_cache_hits": @(cacheHits), @"retained_paragraphs": @(retainedParagraphs)
                };
                NSData *json = [NSJSONSerialization dataWithJSONObject:sample options:NSJSONWritingSortedKeys error:nil];
                XCTAssertNotNil(json);
                NSString *line = [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
                fprintf(stdout, "MARKLINE_BENCHMARK %s\n", line.UTF8String);
            }
        }
    }
    md::ResourceSizeRegistry::shared().clear();
}
#endif

@end


#import "ValueBridge.h"

static bool sameStyleColor(UIColor *left, UIColor *right) {
    CGFloat a[4], b[4];
    if (![left getRed:&a[0] green:&a[1] blue:&a[2] alpha:&a[3]] || ![right getRed:&b[0] green:&b[1] blue:&b[2] alpha:&b[3]]) return false;
    for (int index = 0; index < 4; ++index) if (std::abs(a[index] - b[index]) > 0.0001) return false;
    return true;
}

static void applyGlobalInstanceStyle(MarklineStyle *style) {
    [MarklineConfig setTableBorderWidth:style.tableBorderWidth];
    [MarklineConfig setTableBorderColor:style.tableBorderColor];
    [MarklineConfig setTableCellInsets:style.tableCellInsets];
    [MarklineConfig setQuoteLeftRuleWidth:style.quoteLeftRuleWidth];
    [MarklineConfig setQuoteLeftRuleBackgroundColor:style.quoteLeftRuleBackgroundColor];
    [MarklineConfig setQuoteContentInsets:style.quoteContentInsets];
    [MarklineConfig setQuoteForegroundColor:style.quoteForegroundColor];
    [MarklineConfig setLinkForegroundColor:style.linkForegroundColor];
    [MarklineConfig setCodeBackgroundColor:style.codeBackgroundColor];
    [MarklineConfig setCodeContentInsets:style.codeContentInsets];
    [MarklineConfig setShowsCodeBlockLineNumbers:style.showsCodeBlockLineNumbers];
    [MarklineConfig setListLeftPadding:style.listLeftPadding];
    [MarklineConfig setStrikeThroughBorderWidth:style.strikeThroughBorderWidth];
    [MarklineConfig setStrikeThroughColor:style.strikeThroughColor];
    [MarklineConfig setUnderlineBorderWidth:style.underlineBorderWidth];
    [MarklineConfig setUnderlineBottomPaddingFactor:style.underlineBottomPaddingFactor];
    [MarklineConfig setUnderlineColor:style.underlineColor];
}

static MarklineParam *instanceStyleParam(MarklineStyle *style, NSString *content = @"```text\nvalue\n```") {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = content;
    param.maxWidth = 200;
    param.fontSize = 16;
    param.layoutStyle = style;
    return param;
}

static bool hasInstanceStyleBackground(MarklineDocument *document, UIColor *color) {
    if (!document.document || !document.document->renderPlan()) return false;
    for (const auto& command : document.document->renderPlan()->commands) {
        if (command.payload.backgroundColor && sameStyleColor(md::ValueBridge::color(command.payload.backgroundColor), color)) return true;
    }
    return false;
}

@interface MarklineInstanceStyleXCTest : XCTestCase
@end

@implementation MarklineInstanceStyleXCTest
- (void)testDocumentOnlyViewInitializationRetainsCapturedParametersForRelayout {
    MarklineStyle *style = [MarklineStyle new];
    style.codeBackgroundColor = UIColor.redColor;
    NSString *source = @"Captured **text** stays independent of later parameter changes.";
    MarklineParam *param = instanceStyleParam(style, source);
    param.fontSize = 16;
    param.maxWidth = 320;
    param.foregroundColor = UIColor.redColor;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    param.content = @"Replacement";
    param.fontSize = 40;
    param.foregroundColor = UIColor.greenColor;
    style.codeBackgroundColor = UIColor.greenColor;
    MarklineParam *exported = document.param;
    exported.fontSize = 72;
    exported.layoutStyle.codeBackgroundColor = UIColor.blueColor;

    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    XCTAssertNotNil(view);
    MarklineParam *captured = [view valueForKey:@"param"];
    XCTAssertEqualObjects(captured.content, source);
    XCTAssertEqualWithAccuracy(captured.fontSize, 16, 0.01);
    XCTAssertEqualObjects(captured.foregroundColor, UIColor.redColor);
    XCTAssertEqualObjects(captured.layoutStyle.codeBackgroundColor, UIColor.redColor);
    XCTAssertTrue(view.document == document.document);

    view.frame = CGRectMake(0, 0, 180, document.height);
    XCTestExpectation *done = [self expectationWithDescription:@"relayout uses document parameters"];
    [view relayoutToWidth:180 completion:^(BOOL adopted) {
        XCTAssertTrue(adopted);
        MarklineParam *rebuilt = [view valueForKey:@"param"];
        XCTAssertEqualObjects(rebuilt.content, source);
        XCTAssertEqualWithAccuracy(rebuilt.fontSize, 16, 0.01);
        XCTAssertEqualWithAccuracy(rebuilt.maxWidth, 180, 0.01);
        XCTAssertEqualObjects(rebuilt.foregroundColor, UIColor.redColor);
        XCTAssertEqualObjects(rebuilt.layoutStyle.codeBackgroundColor, UIColor.redColor);
        XCTAssertEqualWithAccuracy(document.param.maxWidth, 320, 0.01);
        [done fulfill];
    }];
    [self waitForExpectations:@[done] timeout:10];
}

- (void)testIndependentEqualColorSnapshotsProduceNoPaintDamage {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.codeBackgroundColor = UIColor.redColor;
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style)];
    MarklineDocument *second = [MarklineEngine buildDocumentWithParam:instanceStyleParam([style copy])];
    XCTAssertNotNil(first);
    XCTAssertNotNil(second);
    XCTAssertTrue(first.document != second.document);
    XCTAssertEqual(second.document->renderPlan()->damageFrom(*first.document->renderPlan()).height, 0.0);
    style.codeBackgroundColor = UIColor.blueColor;
    MarklineDocument *changed = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style)];
    XCTAssertNotNil(changed);
    XCTAssertGreaterThan(changed.document->renderPlan()->damageFrom(*first.document->renderPlan()).height, 0.0);
}

- (void)testGlobalSnapshotRoundTripsEveryStyleField {
    MarklineStyle *original = [MarklineConfig snapshot];
    MarklineStyle *expected = [[MarklineStyle alloc] init];
    expected.tableBorderWidth = 2.0;
    expected.tableBorderColor = [UIColor colorWithRed:2.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    expected.tableCellInsets = UIEdgeInsetsMake(3, 4, 5, 6);
    expected.quoteLeftRuleWidth = 5.0;
    expected.quoteLeftRuleBackgroundColor = [UIColor colorWithRed:5.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    expected.quoteContentInsets = UIEdgeInsetsMake(6, 7, 8, 9);
    expected.quoteForegroundColor = [UIColor colorWithRed:7.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    expected.linkForegroundColor = [UIColor colorWithRed:8.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    expected.codeBackgroundColor = [UIColor colorWithRed:9.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    expected.codeContentInsets = UIEdgeInsetsMake(10, 11, 12, 13);
    expected.showsCodeBlockLineNumbers = NO;
    expected.listLeftPadding = 13.0;
    expected.strikeThroughBorderWidth = 14.0;
    expected.strikeThroughColor = [UIColor colorWithRed:14.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    expected.underlineBorderWidth = 16.0;
    expected.underlineBottomPaddingFactor = 17.0;
    expected.underlineColor = [UIColor colorWithRed:17.0 / 20.0 green:0.25 blue:0.75 alpha:1.0];
    @try {
        applyGlobalInstanceStyle(expected);
        MarklineStyle *actual = [MarklineConfig snapshot];
        XCTAssertEqual(actual.tableBorderWidth, expected.tableBorderWidth);
        XCTAssertTrue(sameStyleColor(actual.tableBorderColor, expected.tableBorderColor));
        XCTAssertTrue(UIEdgeInsetsEqualToEdgeInsets(actual.tableCellInsets, expected.tableCellInsets));
        XCTAssertEqual(actual.quoteLeftRuleWidth, expected.quoteLeftRuleWidth);
        XCTAssertTrue(sameStyleColor(actual.quoteLeftRuleBackgroundColor, expected.quoteLeftRuleBackgroundColor));
        XCTAssertTrue(UIEdgeInsetsEqualToEdgeInsets(actual.quoteContentInsets, expected.quoteContentInsets));
        XCTAssertTrue(sameStyleColor(actual.quoteForegroundColor, expected.quoteForegroundColor));
        XCTAssertTrue(sameStyleColor(actual.linkForegroundColor, expected.linkForegroundColor));
        XCTAssertTrue(sameStyleColor(actual.codeBackgroundColor, expected.codeBackgroundColor));
        XCTAssertTrue(UIEdgeInsetsEqualToEdgeInsets(actual.codeContentInsets, expected.codeContentInsets));
        XCTAssertEqual(actual.showsCodeBlockLineNumbers, expected.showsCodeBlockLineNumbers);
        XCTAssertEqual(actual.listLeftPadding, expected.listLeftPadding);
        XCTAssertEqual(actual.strikeThroughBorderWidth, expected.strikeThroughBorderWidth);
        XCTAssertTrue(sameStyleColor(actual.strikeThroughColor, expected.strikeThroughColor));
        XCTAssertEqual(actual.underlineBorderWidth, expected.underlineBorderWidth);
        XCTAssertEqual(actual.underlineBottomPaddingFactor, expected.underlineBottomPaddingFactor);
        XCTAssertTrue(sameStyleColor(actual.underlineColor, expected.underlineColor));
    } @finally {
        applyGlobalInstanceStyle(original);
    }
}

- (void)testConcurrentStylesReachNativePaintAndGeometryWithoutChangingGlobals {
    MarklineStyle *global = [MarklineConfig snapshot];
    std::vector<std::future<bool>> jobs;
    for (int index = 0; index < 8; ++index) {
        MarklineStyle *style = [global copy];
        style.codeBackgroundColor = index % 2 == 0 ? UIColor.redColor : UIColor.blueColor;
        style.codeContentInsets = UIEdgeInsetsMake(index * 3, 0, index * 3, 0);
        jobs.push_back(std::async(std::launch::async, [style, index] {
            @autoreleasepool {
                MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style)];
                if (!document || !hasInstanceStyleBackground(document, style.codeBackgroundColor)) return false;
                MarklineStyle *captured = document.param.layoutStyle;
                return captured.codeContentInsets.top == index * 3 && sameStyleColor(captured.codeBackgroundColor, style.codeBackgroundColor);
            }
        }));
    }
    for (auto& job : jobs) XCTAssertTrue(job.get());
    XCTAssertTrue(sameStyleColor([MarklineConfig snapshot].codeBackgroundColor, global.codeBackgroundColor));
    MarklineStyle *wide = [global copy];
    wide.codeContentInsets = UIEdgeInsetsMake(30, 0, 30, 0);
    MarklineStyle *compact = [global copy];
    compact.codeContentInsets = UIEdgeInsetsZero;
    XCTAssertGreaterThan([MarklineEngine buildDocumentWithParam:instanceStyleParam(wide)].height,
        [MarklineEngine buildDocumentWithParam:instanceStyleParam(compact)].height + 50);
}

- (void)testDefaultSnapshotSurvivesWidthRelayoutAndExternalParameterMutation {
    MarklineStyle *original = [MarklineConfig snapshot];
    @try {
        MarklineConfig.codeContentInsets = UIEdgeInsetsMake(6, 4, 8, 4);
        MarklineParam *param = instanceStyleParam(nil);
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document);
        XCTAssertEqual(document.param.layoutStyle.codeContentInsets.top, 6);
        MarklineParam *exposed = document.param;
        exposed.layoutStyle.codeContentInsets = UIEdgeInsetsMake(90, 0, 90, 0);
        XCTAssertEqual(document.param.layoutStyle.codeContentInsets.top, 6);
        MarklineView *view = [[MarklineView alloc] initWithDocument:document];
        param.fontSize = 40;
        MarklineConfig.codeContentInsets = UIEdgeInsetsMake(40, 4, 40, 4);
        view.frame = CGRectMake(0, 0, 180, document.height);
        XCTestExpectation *adopted = [self expectationWithDescription:@"width rebuild retains instance style"];
        [view relayoutToWidth:180 completion:^(BOOL current) {
            XCTAssertTrue(current);
            XCTAssertEqualWithAccuracy(view.intrinsicContentSize.height, document.height, 0.01);
            MarklineParam *captured = [view valueForKey:@"param"];
            XCTAssertEqual(captured.fontSize, 16);
            XCTAssertEqual(captured.layoutStyle.codeContentInsets.top, 6);
            [adopted fulfill];
        }];
        [self waitForExpectations:@[adopted] timeout:20];
    } @finally {
        applyGlobalInstanceStyle(original);
    }
}

- (void)testStreamCapturesGlobalStyleBeforeCallerAndGlobalChanges {
    MarklineStyle *original = [MarklineConfig snapshot];
    @try {
        MarklineConfig.codeContentInsets = UIEdgeInsetsMake(5, 0, 7, 0);
        MarklineParam *param = instanceStyleParam(nil);
        MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
        param.fontSize = 40;
        MarklineConfig.codeContentInsets = UIEdgeInsetsMake(40, 0, 40, 0);
        XCTestExpectation *published = [self expectationWithDescription:@"stream retains captured style"];
        [stream appendChunk:@"```text\nvalue\n```" completion:^(MarklineStreamUpdate *update) {
            XCTAssertTrue(update.isPublished);
            XCTAssertEqual(update.document.param.fontSize, 16);
            XCTAssertEqual(update.document.param.layoutStyle.codeContentInsets.top, 5);
            [published fulfill];
        }];
        [self waitForExpectations:@[published] timeout:20];
        [stream cancel];
    } @finally {
        applyGlobalInstanceStyle(original);
    }
}

- (void)testSourceLengthIsPreservedAcrossStreamBindingAndRelayout {
    const char bytes[] = {'A', 0, 'B'};
    NSString *source = [[NSString alloc] initWithBytes:bytes length:sizeof(bytes) encoding:NSUTF8StringEncoding];
    MarklineParam *param = instanceStyleParam([[MarklineStyle alloc] init], @"initial");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 180, 100);
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *published = [self expectationWithDescription:@"embedded NUL source remains complete"];
    [stream appendChunk:source completion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        XCTAssertEqualObjects(update.document.param.content, source);
        XCTAssertTrue([view applyStreamUpdate:update]);
        XCTAssertEqualObjects([[view valueForKey:@"param"] content], source);
        [view relayoutToWidth:180 completion:^(BOOL adopted) {
            XCTAssertTrue(adopted);
            XCTAssertEqualObjects([[view valueForKey:@"param"] content], source);
            [published fulfill];
        }];
    }];
    [self waitForExpectations:@[published] timeout:20];
    [stream cancel];
}

- (void)testInvalidInstanceMetricsAreNormalizedBeforeNativeLayout {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.tableBorderWidth = NAN;
    style.quoteLeftRuleWidth = -1;
    style.listLeftPadding = INFINITY;
    style.codeContentInsets = UIEdgeInsetsMake(NAN, -3, 4, 0);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style)];
    XCTAssertNotNil(document);
    XCTAssertGreaterThan(document.height, 0);
    XCTAssertLessThan(document.height, 1000);
}
@end

@interface MarklineStreamBaselineFailureXCTest : XCTestCase
@end

@interface MarklineAppearanceXCTest : XCTestCase
@end

static UIButton *selectionActionButton(UIView *root, NSString *identifier) {
    if ([root isKindOfClass:UIButton.class] && [root.accessibilityIdentifier isEqualToString:identifier]) return (UIButton *)root;
    for (UIView *child in root.subviews) {
        UIButton *result = selectionActionButton(child, identifier);
        if (result) return result;
    }
    return nil;
}

@interface MarklineLongSelectionXCTest : XCTestCase
@end

static UIImage *codeHostImage(UIView *host) {
    [host layoutIfNeeded];
    UIGraphicsBeginImageContextWithOptions(host.bounds.size, YES, 1);
    [host.layer renderInContext:UIGraphicsGetCurrentContext()];
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return image;
}

static NSData *codeHostColumn(UIImage *image, CGFloat width, CGFloat top, CGFloat logicalHeight) {
    // Exclude the fractional compositing edge shared with the moving body.
    const size_t columns = static_cast<size_t>(MAX(0, floor(width) - 1));
    const size_t rows = static_cast<size_t>(MAX(0, floor(logicalHeight) - ceil(top) - 1));
    CGImageRef bitmap = image.CGImage;
    const size_t pixelWidth = CGImageGetWidth(bitmap);
    const size_t pixelHeight = CGImageGetHeight(bitmap);
    const size_t stride = pixelWidth * 4;
    NSMutableData *raw = [NSMutableData dataWithLength:stride * pixelHeight];
    CGColorSpaceRef colors = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(raw.mutableBytes, pixelWidth, pixelHeight, 8, stride, colors, kCGImageAlphaPremultipliedLast);
    CGContextSetInterpolationQuality(context, kCGInterpolationNone);
    CGContextDrawImage(context, CGRectMake(0, 0, pixelWidth, pixelHeight), bitmap);
    CGContextRelease(context);
    CGColorSpaceRelease(colors);
    NSMutableData *data = [NSMutableData dataWithLength:columns * rows * 4];
    for (size_t row = 0; row < rows; ++row) {
        memcpy((uint8_t *)data.mutableBytes + row * columns * 4, (const uint8_t *)raw.bytes + (row + static_cast<size_t>(ceil(top))) * stride, columns * 4);
    }
    return data;
}

@interface MarklineCodeBlockPresentationXCTest : XCTestCase
@end

@implementation MarklineCodeBlockPresentationXCTest
- (void)testCodeUsesRetainedGlyphsAndKeepsUnicodeClusterGeometry {
    MarklineStyle *style = [MarklineStyle new];
    style.showsCodeBlockLineNumbers = NO;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, @"```text\nABC 中文 👩‍💻 é\n\n\t\n```\n")];
    XCTAssertTrue(document.document != nullptr);
    if (!document.document) return;
    const auto plan = document.document->renderPlan();
    size_t textCommands = 0;
    bool hasColor = false;
    for (const auto& command : plan->commands) {
        if (command.type != FrameRenderCommandType::DrawText) continue;
        ++textCommands;
        XCTAssertTrue(command.payload.hasRetainedGlyphPayload());
        if (!command.payload.retainedGlyphRun) continue;
        hasColor = hasColor || command.payload.textData().containsColorGlyphs;
        double advance = 0;
        for (const auto& glyph : command.payload.retainedGlyphRun->glyphs) advance += glyph.xAdvance;
        XCTAssertEqualWithAccuracy(command.payload.rect.width, advance, 1e-6);
        for (const auto& cluster : command.payload.retainedGlyphRun->clusters) {
            XCTAssertLessThanOrEqual(cluster.glyphEnd, command.payload.retainedGlyphRun->glyphs.size());
            XCTAssertLessThanOrEqual(cluster.utf8End, command.payload.retainedGlyphRun->textPaint.text.size());
        }
    }
    XCTAssertGreaterThan(textCommands, size_t(0));
    XCTAssertTrue(hasColor);
    XCTAssertEqual([document summaryWithLineLimit:0].lineCount, 3u);
    CountingGraphics graphics;
    const auto painted = graphics.paint(plan);
    XCTAssertTrue(painted.publishable);
    XCTAssertEqual(painted.directTextCommands, size_t(0));
    XCTAssertGreaterThan(painted.directGlyphCommands, size_t(0));
}

- (void)testPlainCodeCoalescesCommandsWithoutDiscardingClusters {
    MarklineStyle *style = [MarklineStyle new];
    style.showsCodeBlockLineNumbers = NO;
    NSString *line = [@"a" stringByPaddingToLength:256 withString:@"a" startingAtIndex:0];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, [NSString stringWithFormat:@"```text\n%@\n```", line])];
    XCTAssertTrue(document.document != nullptr);
    if (!document.document) return;
    size_t commands = 0, clusters = 0;
    for (const auto& command : document.document->renderPlan()->commands) {
        if (command.type != FrameRenderCommandType::DrawText) continue;
        ++commands;
        if (command.payload.retainedGlyphRun) clusters += command.payload.retainedGlyphRun->clusters.size();
    }
    XCTAssertEqual(commands, size_t(1));
    XCTAssertEqual(clusters, size_t(256));
}

- (void)testBlockContainerGroupingPreservesOrderAndLocalCoordinates {
    MarklineParam *param = instanceStyleParam(nil, @"Before\n\n```cpp\nint first = 1;\nreturn first;\n```\n\n| A | B |\n| --- | --- |\n| one | two |\n\n```text\nsecond block\n```\n\nAfter");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    auto plan = document.document->renderPlan();
    auto split = document.document->getBlockContainerRenderPlanSplit();
    XCTAssertEqual(split->containers.size(), 3u);
    std::unordered_set<std::string> identifiers;
    for (const auto& host : split->containers) {
        identifiers.insert(host.spec.identifier);
        size_t bodyIndex = 0, numberCount = 0;
        for (const auto& command : plan->commands) {
            if (command.blockContainerId != host.spec.identifier) continue;
            if (host.spec.pinnedLeadingWidth > 0 && command.payload.semantic == md::RenderSemantic::CodeLineNumber) { ++numberCount; continue; }
            XCTAssertLessThan(bodyIndex, host.renderPlan.commands.size());
            if (bodyIndex >= host.renderPlan.commands.size()) break;
            const auto& local = host.renderPlan.commands[bodyIndex++];
            XCTAssertEqual(local.fragmentId, command.fragmentId); XCTAssertEqual(local.type, command.type);
            XCTAssertEqual(local.payload.textData().text, command.payload.textData().text);
            XCTAssertEqualWithAccuracy(local.payload.rect.x, command.payload.rect.x - host.spec.frame.x, 0.00001);
            XCTAssertEqualWithAccuracy(local.payload.rect.y, command.payload.rect.y - host.spec.frame.y, 0.00001);
            if (command.payload.retainedGlyphRun) {
                XCTAssertTrue(local.payload.retainedGlyphRun != nullptr);
                if (local.payload.retainedGlyphRun) {
                    XCTAssertEqual(local.payload.retainedGlyphRun->glyphs.size(), command.payload.retainedGlyphRun->glyphs.size());
                    XCTAssertEqualWithAccuracy(local.payload.retainedGlyphRun->originX + local.payload.glyphOffsetX, command.payload.retainedGlyphRun->originX - host.spec.frame.x, 0.00001);
                    XCTAssertEqualWithAccuracy(local.payload.retainedGlyphRun->baselineY + local.payload.glyphOffsetY, command.payload.retainedGlyphRun->baselineY - host.spec.frame.y, 0.00001);
                }
            }
            XCTAssertTrue(local.blockContainerId.empty());
        }
        XCTAssertEqual(bodyIndex, host.renderPlan.commands.size());
        size_t actualNumbers = 0;
        for (const auto& command : host.pinnedPlan.commands) if (command.payload.semantic == md::RenderSemantic::CodeLineNumber) ++actualNumbers;
        XCTAssertEqual(actualNumbers, numberCount);
    }
    size_t mainIndex = 0;
    for (const auto& command : plan->commands) {
        if (identifiers.count(command.blockContainerId)) continue;
        XCTAssertLessThan(mainIndex, split->mainPlan.commands.size());
        if (mainIndex >= split->mainPlan.commands.size()) break;
        XCTAssertEqual(split->mainPlan.commands[mainIndex++].fragmentId, command.fragmentId);
    }
    XCTAssertEqual(mainIndex, split->mainPlan.commands.size());
}

- (void)testSoftWrapUsesVisualRowsButKeepsLogicalNumbersAndCompleteCode {
    NSString *body = @"int first = 123456789; // a long line that must wrap beyond the viewport\nint second = first + 42;\n";
    MarklineStyle *style = [[MarklineStyle alloc] init];
    MarklineParam *param = instanceStyleParam(style, [NSString stringWithFormat:@"```cpp\n%@```", body]);
    MarklineDocument *plain = [MarklineEngine buildDocumentWithParam:param];
    style.wrapsCodeBlockLines = YES;
    param.layoutStyle = style;
    MarklineDocument *wrapped = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(wrapped);
    XCTAssertGreaterThan(wrapped.height, plain.height);
    XCTAssertEqualObjects(wrapped.codeBlocks.firstObject.content, body);
    const auto split = wrapped.document->getBlockContainerRenderPlanSplit();
    const auto& host = split->containers.front();
    XCTAssertEqualWithAccuracy(host.spec.viewport.contentRect.width, host.spec.viewport.viewportRect.width, 0.1);
    size_t colored = 0;
    const size_t numbers = std::count_if(host.pinnedPlan.commands.begin(), host.pinnedPlan.commands.end(), [](const md::FrameRenderCommand& command) { return command.payload.semantic == md::RenderSemantic::CodeLineNumber; });
    std::set<double> rows;
    for (const auto& command : host.renderPlan.commands) {
#if defined(DEBUG) && DEBUG
        XCTAssertNotEqual(command.payload.semantic, md::RenderSemantic::CodeLineNumber);
#endif
        if (command.payload.textData().text.empty()) continue;
        rows.insert(command.payload.baseline);
        if (command.payload.hasForegroundColor) ++colored;
    }
    XCTAssertEqual(numbers, 2u);
    XCTAssertGreaterThan(rows.size(), 2u);
    XCTAssertGreaterThan(colored, 0u);
    XCTAssertTrue(wrapped.param.layoutStyle.wrapsCodeBlockLines);
    XCTAssertFalse(plain.param.layoutStyle.wrapsCodeBlockLines);
    MarklineView *view = [[MarklineView alloc] initWithDocument:wrapped];
    view.frame = CGRectMake(0, 0, 200, wrapped.height);
    [view layoutIfNeeded];
    XCTAssertTrue([view selectAllText]);
    XCTAssertEqualObjects([view.selectedText stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet], [body stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet]);
    [view cancelSelection];
    [UIImagePNGRepresentation(codeHostImage(view.blockContainers.allValues.firstObject)) writeToFile:@"/private/tmp/markline-soft-wrap-ios.png" atomically:YES];
}

- (void)testWrappedCodeMapsUnicodeAndCRLFToOriginalSourceBytes {
    NSString *source = @"```cpp\r\nfirst 中文 é 👩‍💻 repeated words repeated words\r\nsecond\t中文 repeated words\u2028return 42; 中文\tend\r\n```";
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.wrapsCodeBlockLines = YES;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, source)];
    XCTAssertNotNil(document);
    const std::string bytes = source.UTF8String;
    size_t count = 0, coloredReturn = 0;
    std::set<int> mappedBytes;
    for (const auto& fragment : document.document->getRenderTree()->queryIndex()) {
        if (fragment.blockContainerId.empty() || fragment.textData().text.empty() || fragment.semantic == md::RenderSemantic::CodeLineNumber) continue;
        XCTAssertTrue(fragment.sourceRange.isValid());
        if (!fragment.sourceRange.isValid()) continue;
        XCTAssertEqual(bytes.substr(fragment.sourceRange.start, fragment.sourceRange.end - fragment.sourceRange.start), fragment.textData().text);
        for (int offset = fragment.sourceRange.start; offset < fragment.sourceRange.end; ++offset) mappedBytes.insert(offset);
        if (fragment.sourceRange.start == static_cast<int>(bytes.find("return")) && fragment.hasForegroundColor) ++coloredReturn;
        ++count;
    }
    XCTAssertGreaterThan(count, 0u);
    // Fragment coalescing may change counts; every token must still map completely.
    for (const std::string token : {"first", "中文", "é", "👩‍💻", "second", "return", "42", "end"}) {
        for (size_t start = bytes.find(token); start != std::string::npos; start = bytes.find(token, start + token.size())) {
            for (size_t offset = start; offset < start + token.size(); ++offset) XCTAssertTrue(mappedBytes.count(static_cast<int>(offset)) > 0, @"Unmapped code byte %zu", offset);
        }
    }
    XCTAssertEqual(coloredReturn, 1u);
}

- (void)testWrappedCodePreservesIndentationBlankRowsAndNestedContainerSourceMaps {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.wrapsCodeBlockLines = YES;
    for (NSString *source in @[@"```text\n\tfirst repeated words repeated words repeated words\n\n   \nlast\n```", @"> ```text\r\n> \tfirst repeated words repeated words repeated words\r\n> last 中文\r\n> ```"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, source)];
        XCTAssertNotNil(document, @"%@", source);
        if (!document) continue;
        const std::string bytes = source.UTF8String;
        size_t first = 0, last = 0;
        for (const auto& fragment : md::textgeometry::collectUnits(*document.document->getRenderTree()->renderSnapshot())) {
            if (fragment.blockContainerId.empty() || fragment.text.empty()) continue;
            XCTAssertTrue(fragment.sourceRange.isValid());
            if (!fragment.sourceRange.isValid()) continue;
            // Blank-row padding maps to a logical row, not individual source spaces.
            if (fragment.text.find_first_not_of(" \t\r\n") == std::string::npos) continue;
            const auto original = bytes.substr(fragment.sourceRange.start, fragment.sourceRange.end - fragment.sourceRange.start);
            XCTAssertEqual(original, fragment.text);
            if (fragment.sourceRange.start == static_cast<int>(bytes.find("first"))) ++first;
            if (fragment.sourceRange.start == static_cast<int>(bytes.find("last"))) ++last;
        }
        XCTAssertGreaterThan(first, 0u);
        XCTAssertGreaterThan(last, 0u);
    }
}

- (void)testWrappedStreamingCodeMatchesFreshBuildAfterStablePrefixReuse {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.wrapsCodeBlockLines = YES;
    MarklineParam *param = instanceStyleParam(style, @"");
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    NSString *prefix = @"```cpp\nint stable = 123456789; // repeated words repeated words\n```\n\n";
    XCTestExpectation *done = [self expectationWithDescription:@"wrapped stream"];
    [stream appendChunk:prefix completion:^(MarklineStreamUpdate *first) {
        XCTAssertTrue(first.isPublished);
        [stream appendChunk:@"Later text.\n\n" completion:^(MarklineStreamUpdate *second) {
            XCTAssertTrue(second.isPublished);
            MarklineParam *freshParam = [param copy];
            freshParam.content = [prefix stringByAppendingString:@"Later text.\n\n"];
            MarklineDocument *fresh = [MarklineEngine buildDocumentWithParam:freshParam];
            XCTAssertEqual(second.document.height, fresh.height);
            XCTAssertEqualObjects(second.document.codeBlocks.firstObject.content, fresh.codeBlocks.firstObject.content);
            const auto reused = second.document.document->getBlockContainerRenderPlanSplit();
            const auto full = fresh.document->getBlockContainerRenderPlanSplit();
            XCTAssertEqual(reused->containers.front().renderPlan.commands.size(), full->containers.front().renderPlan.commands.size());
            [done fulfill];
        }];
    }];
    [self waitForExpectations:@[done] timeout:20];
    [stream cancel];
}

- (void)testWrappedIndivisibleEmojiRetainsNecessaryOverflowInANarrowViewport {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.wrapsCodeBlockLines = YES;
    MarklineParam *param = instanceStyleParam(style, @"```text\n👩‍💻\n```");
    param.maxWidth = 24;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(document);
    const auto& host = document.document->getBlockContainerRenderPlanSplit()->containers.front();
    XCTAssertGreaterThan(host.spec.viewport.contentRect.width, host.spec.viewport.viewportRect.width);
    size_t emoji = 0;
    for (const auto& command : host.renderPlan.commands) {
        if (command.payload.textData().text == "👩‍💻") ++emoji;
    }
    XCTAssertEqual(emoji, 1u);
}

- (void)testAppearanceUpdateCanReturnWrappedCodeToHorizontalScrolling {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.wrapsCodeBlockLines = YES;
    MarklineParam *param = instanceStyleParam(style, @"```text\nrepeated words repeated words repeated words repeated words\n```");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    MarklineParam *next = document.param;
    next.layoutStyle.wrapsCodeBlockLines = NO;
    XCTestExpectation *done = [self expectationWithDescription:@"disable soft wrap"];
    [view updateAppearanceWithParam:next completion:^(BOOL adopted) {
        XCTAssertTrue(adopted);
        XCTAssertLessThan(view.document->getDocumentHeight(), document.height);
        const auto& host = view.document->getBlockContainerRenderPlanSplit()->containers.front();
        XCTAssertTrue(host.spec.viewport.horizontallyScrollable());
        [done fulfill];
    }];
    [self waitForExpectations:@[done] timeout:20];
}

- (void)testCopiedCodeUsesParserIndentationAndLineEndingNormalization {
    MarklineParam *param = instanceStyleParam([[MarklineStyle alloc] init], @"```text\n\tfirst\r\n```");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertEqualObjects(document.codeBlocks.firstObject.content, @"    first\n");
}

- (void)testPinnedColumnRetainsPixelsAndBaselineWhileCodeScrolls {
    NSString *body = @"int first = 123456789; // a long line that must scroll beyond the viewport\nint second = first + 42;\n";
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.showsCodeBlockLanguage = YES;
    style.showsCodeBlockCopyButton = YES;
    MarklineParam *param = instanceStyleParam(style, [NSString stringWithFormat:@"```cpp\n%@```", body]);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    const auto split = document.document->getBlockContainerRenderPlanSplit();
    XCTAssertEqual(split->containers.size(), 1u);
    const auto& hostPlan = split->containers.front();
    XCTAssertGreaterThan(hostPlan.spec.pinnedLeadingWidth, 0);
    XCTAssertEqual(hostPlan.spec.headerHeight, 44);
    size_t numbers = 0;
    for (const auto& command : hostPlan.pinnedPlan.commands) {
        if (command.payload.semantic != md::RenderSemantic::CodeLineNumber) continue;
        ++numbers;
        auto duplicate = std::find_if(hostPlan.renderPlan.commands.begin(), hostPlan.renderPlan.commands.end(), [&](const md::FrameRenderCommand& item) {
            return item.payload.semantic == command.payload.semantic && item.payload.textData().text == command.payload.textData().text;
        });
        XCTAssertTrue(duplicate == hostPlan.renderPlan.commands.end(), @"Pinned numbers must not also paint in the scrolling body");
        auto original = std::find_if(document.document->renderPlan()->commands.begin(), document.document->renderPlan()->commands.end(), [&](const md::FrameRenderCommand& item) {
            return item.payload.semantic == command.payload.semantic && item.payload.textData().text == command.payload.textData().text;
        });
        XCTAssertTrue(original != document.document->renderPlan()->commands.end());
        if (original != document.document->renderPlan()->commands.end()) XCTAssertEqual(command.payload.baseline, original->payload.baseline - hostPlan.spec.frame.y);
    }
    XCTAssertEqual(numbers, 2u);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    [view layoutIfNeeded];
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    UIImage *before = codeHostImage(host);
    [UIImagePNGRepresentation(before) writeToFile:@"/private/tmp/markline-code-before.png" atomically:YES];
    NSData *column = codeHostColumn(before, host.pinnedLeadingWidth, host.codeHeaderHeight, host.bounds.size.height);
    const uint8_t *pixels = (const uint8_t *)column.bytes;
    bool varied = false;
    for (NSUInteger offset = 4; offset + 4 <= column.length; offset += 4) if (memcmp(pixels, pixels + offset, 4) != 0) { varied = true; break; }
    XCTAssertTrue(varied, @"fixed column must contain actual line-number ink");
    host.scrollView.contentOffset = CGPointMake(100, 0);
    UIImage *after = codeHostImage(host);
    [UIImagePNGRepresentation(after) writeToFile:@"/private/tmp/markline-code-after.png" atomically:YES];
    XCTAssertEqualObjects(codeHostColumn(after, host.pinnedLeadingWidth, host.codeHeaderHeight, host.bounds.size.height), column);
    XCTAssertEqual(host.pinnedContentView.frame.origin.x, 0);
    XCTAssertEqualWithAccuracy(host.pinnedContentView.frame.size.width, host.pinnedLeadingWidth, 0.01);
    [UIImagePNGRepresentation(after) writeToFile:@"/private/tmp/markline-code-block-ios.png" atomically:YES];
}

- (void)testPinnedCodeNumbersRedrawWhenOuterScrollRevealsTheBlock {
    MarklineParam *param = instanceStyleParam(nil, @"```cpp\nint first = 123456789; // long code that scrolls horizontally\nint second = first + 42;\n```\n");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 240, 400)];
    UIViewController *controller = [UIViewController new];
    window.rootViewController = controller;
    window.hidden = NO;
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 200, 150)];
    [controller.view addSubview:scroll];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 300, 200, document.height);
    scroll.contentSize = CGSizeMake(200, 300 + document.height + 150);
    [scroll addSubview:view];
    [view layoutIfNeeded];
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    XCTAssertNotNil(host.pinnedContentView);
    [host layoutIfNeeded];
    [host.pinnedContentView.layer display];
    XCTAssertFalse(host.pinnedContentView.layer.needsDisplay);
    scroll.contentOffset = CGPointMake(0, 300);
    XCTAssertTrue(host.pinnedContentView.layer.needsDisplay, @"The pinned gutter must be invalidated with the scrolling body");
    UIImage *image = codeHostImage(host);
    NSData *column = codeHostColumn(image, host.pinnedLeadingWidth, 0, host.bounds.size.height);
    const uint8_t *pixels = (const uint8_t *)column.bytes;
    bool varied = false;
    for (NSUInteger i = 4; i + 4 <= column.length; i += 4) if (memcmp(pixels, pixels + i, 4) != 0) { varied = true; break; }
    XCTAssertTrue(varied, @"Revealed gutter must contain visible line-number ink");
    [UIImagePNGRepresentation(image) writeToFile:@"/private/tmp/markline-code-revealed-gutter.png" atomically:YES];
    window.hidden = YES;
}

- (void)testOuterScrollingDoesNotRedrawOffscreenOrUnchangedBlockLayers {
#if MARKLINE_STREAM_PROFILING_ENABLED
    MarklineParam *param = instanceStyleParam(nil, @"```cpp\nint first = 123456789; // long code that scrolls horizontally\nint second = first + 42;\n```\n");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 240, 400)];
    window.rootViewController = [UIViewController new]; window.hidden = NO;
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 200, 150)];
    scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    [window.rootViewController.view addSubview:scroll];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 300, 200, document.height);
    scroll.contentSize = CGSizeMake(200, 600 + document.height); [scroll addSubview:view];
    [view layoutIfNeeded];
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    [host layoutIfNeeded]; [host updateVisiblePaintRect];
    [host.contentView.layer display]; [host.pinnedContentView.layer display];
    __block NSUInteger blockPaints = 0;
    md::diagnostics::setSamplePaintObserver(view, ^(bool mainHost, double milliseconds) { if (!mainHost) ++blockPaints; });
    @try {
        scroll.contentOffset = CGPointMake(0, 10);
        XCTAssertFalse(host.contentView.layer.needsDisplay); XCTAssertFalse(host.pinnedContentView.layer.needsDisplay);
        [host.contentView.layer displayIfNeeded]; [host.pinnedContentView.layer displayIfNeeded];
        XCTAssertEqual(blockPaints, 0u, @"Scrolling past an offscreen block must not schedule native paint");
        scroll.contentOffset = CGPointMake(0, 300);
        XCTAssertTrue(host.contentView.layer.needsDisplay); XCTAssertTrue(host.pinnedContentView.layer.needsDisplay);
        [host.contentView.layer displayIfNeeded]; [host.pinnedContentView.layer displayIfNeeded];
        XCTAssertEqual(blockPaints, 2u, @"Body and pinned gutter must paint when revealed");
        [host updateVisiblePaintRect];
        [host.contentView.layer displayIfNeeded]; [host.pinnedContentView.layer displayIfNeeded];
        XCTAssertEqual(blockPaints, 2u, @"The same visible rectangle must reuse existing layer pixels");
        host.scrollView.contentOffset = CGPointMake(100, 0);
        XCTAssertTrue(host.contentView.layer.needsDisplay); XCTAssertFalse(host.pinnedContentView.layer.needsDisplay);
        [host.contentView.layer displayIfNeeded];
        XCTAssertEqual(blockPaints, 3u, @"Horizontal scrolling redraws new body content without repainting the fixed gutter");
        UIImage *image = codeHostImage(host);
        XCTAssertGreaterThan(codeHostColumn(image, host.pinnedLeadingWidth, 0, host.bounds.size.height).length, 0u);
        const NSUInteger beforeHiding = blockPaints;
        scroll.contentOffset = CGPointZero;
        XCTAssertNil(host.contentView.layer.contents);
        XCTAssertNil(host.pinnedContentView.layer.contents);
        [host.contentView.layer displayIfNeeded]; [host.pinnedContentView.layer displayIfNeeded];
        XCTAssertEqual(blockPaints, beforeHiding, @"Offscreen pixels are released without an empty paint pass");
        scroll.contentOffset = CGPointMake(0, 300);
        [host.contentView.layer displayIfNeeded]; [host.pinnedContentView.layer displayIfNeeded];
        XCTAssertEqual(blockPaints, beforeHiding + 2, @"Released body and gutter repaint when scrolling back");
    } @finally { md::diagnostics::setSamplePaintObserver(view, nil); window.hidden = YES; }
#endif
}

- (void)testCompleteCopyPreservesBodyTabsUnicodeAndNewlineWithoutFencesOrNumbers {
    NSString *body = @"let\tname = \"中文\";\n\nreturn name;\n";
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.showsCodeBlockLanguage = YES;
    style.showsCodeBlockCopyButton = YES;
    MarklineParam *param = instanceStyleParam(style, [NSString stringWithFormat:@"```javascript\n%@```", body]);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertEqual(document.codeBlocks.count, 1u);
    MarklineCodeBlock *block = document.codeBlocks.firstObject;
    XCTAssertEqualObjects(block.language, @"javascript");
    XCTAssertEqualObjects(block.content, body);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    [view layoutIfNeeded];
    XCTAssertTrue([view copyCodeBlockWithIdentifier:block.identifier]);
    XCTAssertEqualObjects(UIPasteboard.generalPasteboard.string, body);
    XCTAssertFalse([view copyCodeBlockWithIdentifier:@"missing"]);
    BlockContainerView *host = view.blockContainers[block.identifier];
    UIPasteboard.generalPasteboard.string = @"sentinel";
    [host.codeCopyButton sendActionsForControlEvents:UIControlEventTouchUpInside];
    XCTAssertEqualObjects(UIPasteboard.generalPasteboard.string, body);
}

- (void)testPresentationFlagsAndNarrowWidthsProduceFinitePlans {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    MarklineParam *param = instanceStyleParam(style);
    MarklineDocument *base = [MarklineEngine buildDocumentWithParam:param];
    style.showsCodeBlockLanguage = YES;
    style.showsCodeBlockCopyButton = YES;
    param.layoutStyle = style;
    MarklineDocument *header = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertEqual(header.height - base.height, 44);
    const auto split = header.document->getBlockContainerRenderPlanSplit();
    XCTAssertGreaterThan(split->containers.front().spec.pinnedLeadingWidth, 0);
    XCTAssertFalse(split->containers.front().pinnedPlan.empty());
    const auto scrollingNumbers = std::count_if(split->containers.front().renderPlan.commands.begin(), split->containers.front().renderPlan.commands.end(), [](const md::FrameRenderCommand& command) { return command.payload.semantic == md::RenderSemantic::CodeLineNumber; });
    XCTAssertEqual(scrollingNumbers, 0);
    style.showsCodeBlockLineNumbers = NO;
    param.layoutStyle = style;
    MarklineDocument *noNumbers = [MarklineEngine buildDocumentWithParam:param];
    for (const auto& command : noNumbers.document->renderPlan()->commands) XCTAssertNotEqual(command.payload.semantic, md::RenderSemantic::CodeLineNumber);
    style.showsCodeBlockLineNumbers = YES;
    param.layoutStyle = style;
    param.maxWidth = 24;
    MarklineDocument *narrow = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertGreaterThan(narrow.height, 0);
    const auto& narrowHost = narrow.document->getBlockContainerRenderPlanSplit()->containers.front();
    XCTAssertGreaterThan(narrowHost.spec.pinnedLeadingWidth, 0);
    XCTAssertLessThanOrEqual(narrowHost.spec.pinnedLeadingWidth, 24);
    XCTAssertFalse(narrowHost.pinnedPlan.empty());
}

- (void)testHidingLineNumbersThroughAppearanceUpdateRemovesFixedColumn {
    MarklineParam *param = instanceStyleParam([[MarklineStyle alloc] init], @"```text\nA long line that can scroll across the viewport.\n```");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    [view layoutIfNeeded];
    XCTAssertGreaterThan(view.blockContainers.allValues.firstObject.pinnedLeadingWidth, 0);
    MarklineParam *next = document.param;
    next.layoutStyle.showsCodeBlockLineNumbers = NO;
    XCTestExpectation *done = [self expectationWithDescription:@"hide line numbers"];
    [view updateAppearanceWithParam:next completion:^(BOOL adopted) {
        XCTAssertTrue(adopted);
        [view layoutIfNeeded];
        BlockContainerView *host = view.blockContainers.allValues.firstObject;
        XCTAssertEqual(host.pinnedLeadingWidth, 0);
        XCTAssertTrue(host.pinnedContentView.hidden);
        XCTAssertEqual([[host.contentView valueForKey:@"pinnedLeadingInset"] doubleValue], 0);
        XCTAssertFalse([view copyCodeBlockWithIdentifier:@"invalid"]);
        [done fulfill];
    }];
    [self waitForExpectations:@[done] timeout:20];
}

- (void)testPublishedCodeMetadataSurvivesStreamingAndRetainedNodeCloning {
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.showsCodeBlockLanguage = YES;
    style.showsCodeBlockCopyButton = YES;
    MarklineParam *param = instanceStyleParam(style, @"");
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *done = [self expectationWithDescription:@"code metadata publication"];
    [stream appendChunk:@"```cpp\nint stable = 1;\n```\n\n" completion:^(MarklineStreamUpdate *first) {
        XCTAssertTrue(first.isPublished);
        NSString *body = first.document.codeBlocks.firstObject.content;
        [stream appendChunk:@"A later paragraph." completion:^(MarklineStreamUpdate *second) {
            XCTAssertTrue(second.isPublished);
            XCTAssertEqualObjects(second.document.codeBlocks.firstObject.content, body);
            const auto split = second.document.document->getBlockContainerRenderPlanSplit();
            XCTAssertGreaterThan(split->containers.front().pinnedPlan.directCommandCount, 0);
            XCTAssertTrue(split->containers.front().spec.showsCodeCopyButton);
            [done fulfill];
        }];
    }];
    [self waitForExpectations:@[done] timeout:20];
    [stream cancel];
}
@end

@interface MarklineImageLifecycleXCTest : XCTestCase
@property id<ImageDownloaderDelegate> previousDownloader;
@property MarklineDeferredImageDownloader *loader;
@end

@implementation MarklineImageLifecycleXCTest
- (void)setUp {
    [super setUp];
    self.previousDownloader = MarklineParam.imageDownloaderDelegate;
    self.loader = [[MarklineDeferredImageDownloader alloc] init];
    [MarklineEngine registerImageDownloader:self.loader];
}
- (void)tearDown {
    MarklineParam.imageDownloaderDelegate = self.previousDownloader;
    [super tearDown];
}
- (void)drainCallbacks {
    XCTestExpectation *done = [self expectationWithDescription:@"image callback main queue"];
    dispatch_async(dispatch_get_main_queue(), ^{ [done fulfill]; });
    [self waitForExpectations:@[done] timeout:5];
}
- (UIImage *)testImage:(UIColor *)color {
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(80, 40), NO, 1);
    [color setFill];
    UIRectFill(CGRectMake(0, 0, 80, 40));
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return image;
}
- (void)testNestedImageLayoutMountAndLoadedPixelsUseTheSameSize {
    for (const CGFloat width : {160.0, 320.0}) {
        for (const BOOL small : {NO, YES}) {
            MarklineParam *param = [MarklineParam new];
            param.maxWidth = width;
            param.fontSize = 16;
            param.content = [NSString stringWithFormat:@"## 二级引用\n\n> > 再增加一层缩进：\n> >\n> > <img src=\"https://example.com/nested-fit.png\" width=\"%d\" height=\"%d\" alt=\"嵌套图片\">\n\n后面的正文。", small ? 90 : 960, small ? 60 : 640];
            MarklineStyle *style = [MarklineStyle new];
            style.quoteLeftRuleWidth = 4;
            style.quoteContentInsets = UIEdgeInsetsMake(0, 8, 0, 0);
            param.layoutStyle = style;
            MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
            XCTAssertNotNil(document);
            if (!document) continue;
            const double expectedWidth = small ? 90 : width - 24;
            md::FrameRect imageRect;
            size_t imageCount = 0;
            for (const auto& command : document.document->renderPlan()->commands) {
                if (command.type != md::FrameRenderCommandType::DrawCustomView) continue;
                imageRect = command.payload.rect;
                XCTAssertEqualWithAccuracy(command.payload.platformView->getWidth(), expectedWidth, 0.01);
                XCTAssertEqualWithAccuracy(command.payload.platformView->getHeight(), expectedWidth * 2 / 3, 0.01);
                ++imageCount;
            }
            XCTAssertEqual(imageCount, 1u);
            XCTAssertEqualWithAccuracy(imageRect.x, 24, 0.01);
            XCTAssertEqualWithAccuracy(imageRect.width, expectedWidth, 0.01);
            XCTAssertEqualWithAccuracy(imageRect.height, expectedWidth * 2 / 3, 0.01);
            MarklineView *view = [[MarklineView alloc] initWithDocument:document];
            view.backgroundColor = UIColor.whiteColor;
            view.frame = CGRectMake(0, 0, width, document.height);
            UIGraphicsBeginImageContextWithOptions(view.bounds.size, YES, 1);
            [view paintDocumentInRect:view.bounds];
            UIGraphicsEndImageContext();
            ImageView_iOS *mounted = nil;
            for (UIView *child in view.subviews) if ([child isKindOfClass:ImageView_iOS.class]) mounted = (ImageView_iOS *)child;
            XCTAssertNotNil(mounted);
            XCTAssertTrue(CGRectEqualToRect(mounted.frame, CGRectMake(imageRect.x, imageRect.y, imageRect.width, imageRect.height)));
            XCTAssertLessThanOrEqual(CGRectGetMaxX(mounted.frame), width + 0.01);
            MarklineImageTestCompletion callback = self.loader.completions.lastObject;
            if (callback) callback([self testImage:UIColor.greenColor], nil);
            [self drainCallbacks];
            [mounted layoutIfNeeded];
            UIImageView *display = [mounted valueForKey:@"imageView"];
            XCTAssertNotNil(display.image);
            XCTAssertTrue(CGRectEqualToRect(display.frame, mounted.bounds));
            if (!small && width == 320) [UIImagePNGRepresentation(codeHostImage(view)) writeToFile:@"/private/tmp/markline-nested-image-fit-ios.png" atomically:YES];
        }
    }
}
- (ImageView_iOS *)imageView:(NSString *)url {
    auto data = std::make_shared<md::MLImageData>(md::MLImageData{url.UTF8String, "Image description", "", 160, 90});
    return [[ImageView_iOS alloc] initWithImageData:data buildParam:std::make_shared<md::MLBuildParam>()];
}
- (void)testBackgroundCompletionUsesAnIsolatedReceiverAndAcceptsOnlyOneTerminalResult {
    NSString *url = [@"https://example.com/loading-" stringByAppendingString:NSUUID.UUID.UUIDString];
    ImageView_iOS *view = [self imageView:url];
    UIImageView *display = [view valueForKey:@"imageView"];
    XCTAssertNotEqual(display, self.loader.receivers.firstObject);
    XCTAssertFalse([[view valueForKey:@"stateLabel"] isHidden]);
    XCTAssertEqualObjects([[view valueForKey:@"stateLabel"] text], @"Image description");
    UIImage *image = [self testImage:UIColor.greenColor];
    MarklineImageTestCompletion callback = self.loader.completions.firstObject;
    dispatch_sync(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{ callback(image, nil); callback(nil, [NSError errorWithDomain:@"test" code:1 userInfo:nil]); });
    [self drainCallbacks];
    XCTAssertEqual(display.image, image);
    XCTAssertTrue([[view valueForKey:@"retryButton"] isHidden]);
    XCTAssertFalse([[view valueForKey:@"activityIndicator"] isAnimating]);
    [UIImagePNGRepresentation(codeHostImage(view)) writeToFile:@"/private/tmp/markline-image-loaded-ios.png" atomically:YES];
}
- (void)testRetryCancelsTheOriginalLoaderAndIgnoresOldCallbacksAndDirectWrites {
    ImageView_iOS *view = [self imageView:[@"https://example.com/retry-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    UIImageView *oldReceiver = self.loader.receivers.lastObject;
    MarklineImageTestCompletion oldCallback = self.loader.completions.lastObject;
    oldCallback(nil, [NSError errorWithDomain:@"test" code:1 userInfo:nil]);
    [self drainCallbacks];
    UIButton *retry = [view valueForKey:@"retryButton"];
    XCTAssertFalse(retry.hidden);
    XCTAssertTrue([retry.currentTitle containsString:@"Image description"]);
    [UIImagePNGRepresentation(codeHostImage(view)) writeToFile:@"/private/tmp/markline-image-failed-ios.png" atomically:YES];
    MarklineDeferredImageDownloader *next = [[MarklineDeferredImageDownloader alloc] init];
    [MarklineEngine registerImageDownloader:next];
    [retry sendActionsForControlEvents:UIControlEventTouchUpInside];
    [retry sendActionsForControlEvents:UIControlEventTouchUpInside];
    XCTAssertEqual(next.receivers.count, 1u);
    XCTAssertTrue([self.loader.cancelled containsObject:oldReceiver]);
    oldReceiver.image = [self testImage:UIColor.redColor];
    oldCallback(oldReceiver.image, nil);
    [self drainCallbacks];
    XCTAssertNil([[view valueForKey:@"imageView"] image]);
    UIImage *current = [self testImage:UIColor.greenColor];
    next.completions.firstObject(current, nil);
    [self drainCallbacks];
    XCTAssertEqual([[view valueForKey:@"imageView"] image], current);
}
- (void)testRemovingAndRemountingAnImageInvalidatesTheOldRequest {
    ImageView_iOS *view = [self imageView:[@"https://example.com/remount-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    UIView *parent = [[UIView alloc] initWithFrame:view.bounds];
    [parent addSubview:view];
    [view prepareForDisplay];
    UIImageView *old = self.loader.receivers.lastObject;
    MarklineImageTestCompletion callback = self.loader.completions.lastObject;
    [view removeFromSuperview];
    XCTAssertTrue([self.loader.cancelled containsObject:old]);
    [parent addSubview:view];
    [view prepareForDisplay];
    XCTAssertNotEqual(self.loader.receivers.lastObject, old);
    callback([self testImage:UIColor.redColor], nil);
    [self drainCallbacks];
    XCTAssertNil([[view valueForKey:@"imageView"] image]);
    UIImage *current = [self testImage:UIColor.blueColor];
    self.loader.completions.lastObject(current, nil);
    [self drainCallbacks];
    XCTAssertEqual([[view valueForKey:@"imageView"] image], current);
}
- (void)testCancelledSuccessCannotPublishIntrinsicDimensions {
    NSString *url = [@"https://example.com/cancelled-" stringByAppendingString:NSUUID.UUID.UUIDString];
    ImageView_iOS *view = [self imageView:url];
    __block NSUInteger notifications = 0;
    id observer = [NSNotificationCenter.defaultCenter addObserverForName:MarklineImageIntrinsicSizeDidChangeNotification object:nil queue:nil usingBlock:^(NSNotification *notification) { if ([notification.object isEqual:url]) ++notifications; }];
    [view cancelImageLoad];
    self.loader.completions.lastObject([self testImage:UIColor.redColor], nil);
    [self drainCallbacks];
    XCTAssertEqual(notifications, 0u);
    XCTAssertNil([[view valueForKey:@"imageView"] image]);
    [view prepareForDisplay];
    self.loader.completions.lastObject([self testImage:UIColor.greenColor], nil);
    [self drainCallbacks];
    XCTAssertEqual(notifications, 1u);
    [NSNotificationCenter.defaultCenter removeObserver:observer];
}
- (void)testPublicDocumentReplacementAndViewDeallocationCancelMountedImages {
    NSString *url = [@"https://example.com/rebind-" stringByAppendingString:NSUUID.UUID.UUIDString];
    MarklineParam *param = instanceStyleParam(nil, [NSString stringWithFormat:@"![Description](%@)", url]);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    __weak MarklineView *weakView;
    @autoreleasepool {
        MarklineView *view = [[MarklineView alloc] initWithDocument:document];
        weakView = view;
        view.frame = CGRectMake(0, 0, 200, document.height);
        codeHostImage(view);
        XCTAssertGreaterThan(self.loader.receivers.count, 0u);
        UIImageView *receiver = self.loader.receivers.lastObject;
        MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Replacement text")];
        MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
        [update setValue:@1 forKey:@"revision"];
        [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"];
        [update setValue:next forKey:@"document"];
        XCTAssertTrue([view applyStreamUpdate:update]);
        XCTAssertTrue([self.loader.cancelled containsObject:receiver]);
    }
    XCTAssertNil(weakView);
    const NSUInteger requestsBeforeRelease = self.loader.receivers.count;
    __block UIImageView *pendingReceiver;
    @autoreleasepool {
        MarklineView *active = [[MarklineView alloc] initWithDocument:document];
        weakView = active;
        active.frame = CGRectMake(0, 0, 200, document.height);
        codeHostImage(active);
        pendingReceiver = self.loader.receivers.lastObject;
    }
    XCTAssertNil(weakView);
    XCTAssertGreaterThan(self.loader.receivers.count, requestsBeforeRelease);
    XCTAssertTrue([self.loader.cancelled containsObject:pendingReceiver]);
    self.loader.completions.lastObject([self testImage:UIColor.redColor], nil);
    [self drainCallbacks];
}
- (void)testUnchangedImageKeepsItsPendingRequestAcrossDocumentBindings {
    NSString *url = [@"https://example.com/stream-image-" stringByAppendingString:NSUUID.UUID.UUIDString];
    NSString *source = [NSString stringWithFormat:@"![Description](%@)\n\nFirst paragraph", url];
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
    MarklineView *view = [[MarklineView alloc] initWithDocument:first];
    view.frame = CGRectMake(0, 0, 200, first.height);
    codeHostImage(view);
    UIImageView *receiver = self.loader.receivers.lastObject;
    const NSUInteger count = self.loader.receivers.count;
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, [source stringByAppendingString:@" grows"] )];
    XCTAssertTrue([view bindDocument:next]);
    view.frame = CGRectMake(0, 0, 200, next.height);
    codeHostImage(view);
    XCTAssertEqual(self.loader.receivers.count, count);
    XCTAssertFalse([self.loader.cancelled containsObject:receiver]);
    UIImage *image = [self testImage:UIColor.greenColor];
    self.loader.completions.lastObject(image, nil);
    [self drainCallbacks];
    XCTAssertTrue([view bindDocument:next]);
    codeHostImage(view);
    XCTAssertEqual(self.loader.receivers.count, count);
    ImageView_iOS *mounted = nil;
    for (UIView *child in view.subviews) if ([child isKindOfClass:ImageView_iOS.class]) mounted = (ImageView_iOS *)child;
    XCTAssertNotNil(mounted);
    XCTAssertEqual([[mounted valueForKey:@"imageView"] image], image);
}

- (void)testLoadedImageUsesTheDocumentActivationPathRatherThanARetryGesture {
    MarklineParam *param = instanceStyleParam(nil, @"![Description](https://example.com/activation-image.png)");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    MarklineRejectingSelectionDelegate *delegate = [[MarklineRejectingSelectionDelegate alloc] init];
    view.delegate = delegate;
    view.frame = CGRectMake(0, 0, 200, document.height);
    codeHostImage(view);
    self.loader.completions.lastObject([self testImage:UIColor.blueColor], nil);
    [self drainCallbacks];
    XCTAssertTrue([view handleSingleTouchEvent:CGPointMake(50, 20)]);
    XCTAssertEqual(delegate.activateEventCount, 1u);
    ImageView_iOS *image;
    for (UIView *child in view.subviews) if ([child isKindOfClass:ImageView_iOS.class]) image = (ImageView_iOS *)child;
    XCTAssertNotNil(image);
    XCTAssertEqual(image.gestureRecognizers.count, 0u);
    XCTAssertTrue([[image valueForKey:@"retryButton"] isHidden]);
}
- (void)testRemovingAnAncestorFromAWindowCancelsAndReattachmentRestarts {
    ImageView_iOS *view = [self imageView:[@"https://example.com/window-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 320, 480)];
    UIView *parent = [[UIView alloc] initWithFrame:window.bounds];
    [parent addSubview:view];
    [window addSubview:parent];
    [view prepareForDisplay];
    UIImageView *old = self.loader.receivers.lastObject;
    [parent removeFromSuperview];
    XCTAssertTrue([self.loader.cancelled containsObject:old]);
    XCTAssertEqual(view.superview, parent);
    [window addSubview:parent];
    [view prepareForDisplay];
    XCTAssertNotEqual(self.loader.receivers.lastObject, old);
    [parent removeFromSuperview];
}
- (void)testLegacyDownloaderNeedsNoCancelMethodAndEmptyImagesRemainRetryable {
    MarklineLegacyImageDownloader *legacy = [[MarklineLegacyImageDownloader alloc] init];
    legacy.recorder = self.loader;
    [MarklineEngine registerImageDownloader:legacy];
    ImageView_iOS *view = [self imageView:[@"https://example.com/legacy-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    self.loader.completions.lastObject([[UIImage alloc] init], nil);
    [self drainCallbacks];
    UIButton *retry = [view valueForKey:@"retryButton"];
    XCTAssertFalse(retry.hidden);
    [retry sendActionsForControlEvents:UIControlEventTouchUpInside];
    UIImageView *receiver = self.loader.receivers.lastObject;
    MarklineImageTestCompletion callback = self.loader.completions.lastObject;
    [view cancelImageLoad];
    receiver.image = [self testImage:UIColor.redColor];
    callback(receiver.image, nil);
    [self drainCallbacks];
    XCTAssertNil([[view valueForKey:@"imageView"] image]);
    XCTAssertEqual(self.loader.cancelled.count, 0u);
}
- (void)testDefaultSDWebImageDownloaderLoadsARequestReceiverFromMemoryCache {
    NSString *url = [@"https://example.com/cached-image-" stringByAppendingString:NSUUID.UUID.UUIDString];
    UIImage *image = [self testImage:UIColor.greenColor];
    [SDImageCache.sharedImageCache storeImage:image forKey:url toDisk:NO completion:nil];
    [MarklineEngine registerImageDownloader:[[ImageDownloaderDefault alloc] init]];
    ImageView_iOS *view = [self imageView:url];
    NSPredicate *loaded = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) { return [(UIImageView *)[view valueForKey:@"imageView"] image] != nil; }];
    [self waitForExpectations:@[[[XCTNSPredicateExpectation alloc] initWithPredicate:loaded object:view]] timeout:10];
    XCTAssertEqual([[view valueForKey:@"imageView"] image], image);
    [view cancelImageLoad];
    [SDImageCache.sharedImageCache removeImageForKey:url fromDisk:NO withCompletion:nil];
}
- (void)testConcurrentLoaderRegistrationKeepsEachRequestsCancellationOwner {
    MarklineDeferredImageDownloader *first = [[MarklineDeferredImageDownloader alloc] init];
    MarklineDeferredImageDownloader *second = [[MarklineDeferredImageDownloader alloc] init];
    [MarklineEngine registerImageDownloader:first];
    auto running = std::make_shared<std::atomic<bool>>(true);
    dispatch_group_t group = dispatch_group_create();
    dispatch_group_async(group, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
        while (running->load()) {
            [MarklineEngine registerImageDownloader:first];
            [MarklineEngine registerImageDownloader:second];
        }
    });
    for (NSUInteger index = 0; index < 50; ++index) {
        ImageView_iOS *view = [self imageView:[NSString stringWithFormat:@"https://example.com/concurrent-loader-%lu", (unsigned long)index]];
        [view cancelImageLoad];
    }
    running->store(false);
    XCTAssertEqual(dispatch_group_wait(group, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)), 0);
    XCTAssertEqual(first.receivers.count + second.receivers.count, 50u);
    XCTAssertEqual(first.cancelled.count, first.receivers.count);
    XCTAssertEqual(second.cancelled.count, second.receivers.count);
    [MarklineEngine registerImageDownloader:self.loader];
}
@end

static std::vector<md::AccessibilityNode> readingNodes(MarklineDocument *document) {
    std::vector<md::AccessibilityNode> result;
    for (const auto& node : document.document->getAccessibilitySnapshot().nodes) if (!node.label.empty() && node.rect.width > 0 && node.rect.height > 0) result.push_back(node);
    return result;
}

@interface UIAccessibilityElement (MarklineReadingTests)
- (BOOL)performTextCopy:(UIAccessibilityCustomAction *)action;
@end

@interface MarklineAccessibilityReadingXCTest : XCTestCase
@end
@implementation MarklineAccessibilityReadingXCTest
- (void)testStyledParagraphIsOneLogicalReadingGroup {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Hello **bold** 中文 é שלום עולם.")];
    const auto nodes = readingNodes(document);
    XCTAssertEqual(nodes.size(), 1u);
    if (nodes.size() != 1) return;
    XCTAssertEqual(nodes.front().label, std::string("Hello bold 中文 é שלום עולם."));
    XCTAssertEqual(nodes.front().role, md::AccessibilityRole::Paragraph);
    XCTAssertTrue(nodes.front().supportsAction(md::AccessibilityAction::Copy));
}
- (void)testLinkBoundariesPreserveLogicalOrderAndActions {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Before [שלום עולם](https://example.com) after.")];
    const auto nodes = readingNodes(document);
    XCTAssertEqual(nodes.size(), 3u);
    if (nodes.size() != 3) return;
    XCTAssertEqual(nodes[0].label, std::string("Before "));
    XCTAssertEqual(nodes[1].label, std::string("שלום עולם"));
    XCTAssertEqual(nodes[2].label, std::string(" after."));
    XCTAssertEqual(nodes[1].role, md::AccessibilityRole::Link);
    XCTAssertGreaterThanOrEqual(nodes[1].targetIdentifier, 0);
}
- (void)testHeadingAndTaskExposeExplicitSemanticState {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"## Heading\n\n- [x] Ship release\n- [ ] Next task")];
    const auto nodes = readingNodes(document);
    size_t headings = 0, checked = 0, unchecked = 0;
    for (const auto& node : nodes) {
        if (node.role == md::AccessibilityRole::Heading) { ++headings; XCTAssertEqual(node.headingLevel, 2); XCTAssertEqual(node.label, std::string("Heading")); }
        if (node.role != md::AccessibilityRole::Task) continue;
        if (node.checked) { ++checked; XCTAssertEqual(node.label, std::string("Ship release")); }
        else { ++unchecked; XCTAssertEqual(node.label, std::string("Next task")); }
    }
    XCTAssertEqual(headings, 1u); XCTAssertEqual(checked, 1u); XCTAssertEqual(unchecked, 1u);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    BOOL header = NO;
    for (UIAccessibilityElement *element in view.accessibilityElements) if ((element.accessibilityTraits & UIAccessibilityTraitHeader) != 0) header = YES;
    XCTAssertTrue(header);
}
- (void)testCodeReadsCompleteBodyWithoutLineNumbersOrWrappedRowDuplication {
    MarklineStyle *style = [[MarklineStyle alloc] init]; style.wrapsCodeBlockLines = YES;
    NSString *body = @"int value = 123456789; // repeated words repeated words\n\nreturn value;\n";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, [NSString stringWithFormat:@"```cpp\n%@```", body])];
    const auto nodes = readingNodes(document);
    XCTAssertEqual(nodes.size(), 1u);
    if (nodes.size() != 1) return;
    XCTAssertEqual(nodes.front().role, md::AccessibilityRole::Code);
    XCTAssertEqual(nodes.front().label, std::string(body.UTF8String));
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    UIAccessibilityElement *element = view.accessibilityElements.firstObject;
    UIAccessibilityCustomAction *copy = element.accessibilityCustomActions.firstObject;
    XCTAssertNotNil(copy);
    XCTAssertTrue([(UIAccessibilityElement *)copy.target performTextCopy:copy]);
    XCTAssertEqualObjects(UIPasteboard.generalPasteboard.string, body);
}
- (void)testOldAccessibilityElementsCannotActOnAReplacementDocument {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"[Same](https://example.com/old)")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:first];
    UIAccessibilityElement *old = view.accessibilityElements.firstObject;
    MarklineRejectingSelectionDelegate *delegate = [[MarklineRejectingSelectionDelegate alloc] init]; view.delegate = delegate;
    XCTAssertTrue([old accessibilityActivate]);
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"[Same](https://example.com/new)")];
    MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
    [update setValue:@1 forKey:@"revision"]; [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"]; [update setValue:next forKey:@"document"];
    XCTAssertTrue([view applyStreamUpdate:update]);
    XCTAssertFalse([old accessibilityActivate]);
    XCTAssertEqual(delegate.activateEventCount, 1u);
    XCTAssertTrue([view.accessibilityElements.firstObject accessibilityActivate]);
    XCTAssertEqual(delegate.activateEventCount, 2u);
}
- (void)testCodeCopyControlHasOneReadingTargetAndSurvivesHorizontalScrolling {
    MarklineStyle *style = [[MarklineStyle alloc] init]; style.showsCodeBlockCopyButton = YES;
    NSString *body = @"int value = 123456789; // a long line repeated repeated repeated\n";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, [NSString stringWithFormat:@"```cpp\n%@```", body])];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height); [view layoutIfNeeded];
    UIAccessibilityElement *copy;
    size_t controls = 0;
    for (UIAccessibilityElement *element in view.accessibilityElements) if ([element.accessibilityIdentifier hasPrefix:@"markline.copy."]) { copy = element; ++controls; }
    XCTAssertEqual(controls, 1u);
    XCTAssertTrue((copy.accessibilityTraits & UIAccessibilityTraitButton) != 0);
    XCTAssertTrue([copy accessibilityActivate]);
    XCTAssertEqualObjects(UIPasteboard.generalPasteboard.string, body);
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    host.scrollView.contentOffset = CGPointMake(80, 0);
    XCTAssertTrue([view.accessibilityElements containsObject:copy]);
    XCTAssertEqual(copy.accessibilityFrameInContainerSpace.origin.y, host.frame.origin.y);
    XCTAssertFalse(host.codeCopyButton.isAccessibilityElement);
}
- (void)testFailedImageExposesRetryInsteadOfADuplicateImageTarget {
    id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
    MarklineDeferredImageDownloader *loader = [[MarklineDeferredImageDownloader alloc] init];
    [MarklineEngine registerImageDownloader:loader];
    @try {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"![Description](https://example.com/reading-retry.png)")];
        MarklineView *view = [[MarklineView alloc] initWithDocument:document];
        view.frame = CGRectMake(0, 0, 200, document.height); codeHostImage(view);
        ImageView_iOS *mounted = nil;
        for (UIView *child in view.subviews) if ([child isKindOfClass:ImageView_iOS.class]) mounted = (ImageView_iOS *)child;
        XCTAssertNotNil(mounted);
        XCTAssertGreaterThan(CGRectGetWidth(mounted.retryButton.frame), 0);
        XCTAssertGreaterThan(CGRectGetHeight(mounted.retryButton.frame), 0);
        UIAccessibilityElement *image = view.accessibilityElements.firstObject;
        XCTAssertTrue((image.accessibilityTraits & UIAccessibilityTraitImage) != 0);
        loader.completions.lastObject(nil, [NSError errorWithDomain:@"test" code:1 userInfo:nil]);
        XCTestExpectation *done = [self expectationWithDescription:@"failed image reading state"];
        dispatch_async(dispatch_get_main_queue(), ^{ [done fulfill]; });
        [self waitForExpectations:@[done] timeout:5];
        NSArray *elements = view.accessibilityElements;
        XCTAssertEqual(elements.count, 1u);
        UIAccessibilityElement *retry = elements.firstObject;
        XCTAssertTrue([retry.accessibilityIdentifier hasPrefix:@"markline.retry."]);
        XCTAssertTrue([retry.accessibilityLabel containsString:@"Description"]);
        XCTAssertFalse([image accessibilityActivate]);
        const auto requests = loader.receivers.count;
        XCTAssertTrue([retry accessibilityActivate]);
        XCTAssertFalse([retry accessibilityActivate]);
        XCTAssertEqual(loader.receivers.count, requests + 1);
    } @finally { MarklineParam.imageDownloaderDelegate = previous; }
}
- (void)testImageAlternativeTextDoesNotSpeakTheURLOrDecorativeImage {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"![Diagram](https://example.com/diagram.png)\n\n![](https://example.com/decorative.png)")];
    const auto nodes = readingNodes(document);
    XCTAssertEqual(nodes.size(), 1u);
    if (nodes.size() == 1) { XCTAssertEqual(nodes.front().role, md::AccessibilityRole::Image); XCTAssertEqual(nodes.front().label, std::string("Diagram")); }
}
@end

@implementation MarklineLongSelectionXCTest
- (void)testSelectAllUsesRenderedTextAcrossCodeTableAndRTLAndCanCancel {
    MarklineParam *param = instanceStyleParam(nil, @"[Guide](https://example.com) **bold** &amp; text\n\n```cpp\nint value = 42;\n```\n\n| A | B |\n|---|---|\n| one | two |\n\nשלום עולם");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    XCTAssertTrue([view selectAllText]);
    NSString *text = view.selectedText;
    for (NSString *part in @[@"Guide", @"bold", @"&", @"int value = 42;", @"one", @"two", @"שלום עולם"]) XCTAssertTrue([text containsString:part], @"%@", text);
    for (NSString *part in @[@"https://example.com", @"```", @"**", @"&amp;", @"|---|"]) XCTAssertFalse([text containsString:part], @"%@", text);
    const auto selection = document.document->selectionUpdate();
    XCTAssertTrue(selection.active());
    XCTAssertEqual(selection.state, md::SelectionState::Selected);
    XCTAssertTrue(selection.snapshot.startPosition.valid());
    XCTAssertTrue(selection.snapshot.endPosition.valid());
    XCTAssertTrue(std::any_of(selection.snapshot.fragments.begin(), selection.snapshot.fragments.end(), [](const md::SelectionFragment& f) { return !f.blockContainerId.empty(); }));
    [view cancelSelection];
    XCTAssertEqualObjects(view.selectedText, @"");
    XCTAssertFalse(document.document->selectionUpdate().active());
    XCTAssertFalse(view.selectView.hasSelection);
}

- (void)testSelectAllCanBeRejectedAndEmptyDocumentsRemainUnselected {
    MarklineParam *param = instanceStyleParam(nil, @"selection policy");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    MarklineRejectingSelectionDelegate *delegate = [[MarklineRejectingSelectionDelegate alloc] init];
    delegate.disposition = MarklineEventDispositionPreventDefault;
    view.delegate = delegate;
    XCTAssertFalse([view selectAllText]);
    XCTAssertFalse(document.document->selectionUpdate().active());
    param.content = @"";
    MarklineDocument *empty = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *emptyView = [[MarklineView alloc] initWithDocument:empty];
    XCTAssertFalse([emptyView selectAllText]);
}

- (void)testCustomMenuCapturesVisibleTextAndCancelsBeforeCallingHost {
    MarklineParam *param = instanceStyleParam(nil, @"Translate **this text**.");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, 160);
    view.selectionActions = @[[[MarklineSelectionAction alloc] initWithIdentifier:@"translate" title:@"Translate selection"]];
    __block NSUInteger calls = 0;
    view.selectionActionHandler = ^(NSString *identifier, NSString *text) {
        ++calls;
        XCTAssertEqualObjects(identifier, @"translate");
        XCTAssertEqualObjects(text, @"Translate this text.");
        XCTAssertEqualObjects(view.selectedText, @"");
    };
    XCTAssertTrue([view selectAllText]);
    UIButton *button = selectionActionButton(view, @"translate");
    XCTAssertNotNil(button);
    XCTAssertNotNil(selectionActionButton(view, @"markline.copy"));
    XCTAssertNotNil(selectionActionButton(view, @"markline.selectAll"));
    XCTAssertNotNil(selectionActionButton(view, @"markline.cancel"));
    [button sendActionsForControlEvents:UIControlEventTouchUpInside];
    [button sendActionsForControlEvents:UIControlEventTouchUpInside];
    XCTAssertEqual(calls, 1u);
    view.selectionActionHandler = nil;
}

- (void)testMenuStaysWithinTheScrolledViewport {
    MarklineParam *param = instanceStyleParam(nil, [@"A paragraph of text for a long document.\n\n" stringByPaddingToLength:3000 withString:@"A paragraph of text for a long document.\n\n" startingAtIndex:0]);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 200, 180)];
    UIWindow *preview = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 240, 240)];
    UIViewController *controller = [[UIViewController alloc] init];
    controller.view.backgroundColor = UIColor.whiteColor;
    preview.rootViewController = controller;
    [controller.view addSubview:scroll];
    preview.hidden = NO;
    XCTestExpectation *appeared = [self expectationWithDescription:@"preview appearance completed"];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [appeared fulfill]; });
    [self waitForExpectations:@[appeared] timeout:5];
    scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    [scroll addSubview:view];
    scroll.contentSize = view.bounds.size;
    scroll.contentOffset = CGPointMake(0, 300);
    XCTAssertTrue([view selectAllText]);
    UIButton *button = selectionActionButton(view, @"markline.copy");
    UIView *menu = button.superview.superview;
    XCTAssertFalse(menu.hidden);
    CGRect visible = [view convertRect:scroll.bounds fromView:scroll];
    XCTAssertTrue(CGRectContainsRect(visible, menu.frame));
    [preview layoutIfNeeded];
    for (NSString *identifier in @[@"markline.copy", @"markline.selectAll", @"markline.cancel"]) {
        UIButton *item = selectionActionButton(view, identifier);
        [item setNeedsLayout];
        [item layoutIfNeeded];
        XCTAssertGreaterThan(item.titleLabel.bounds.size.width, 0);
    }
    [menu.layer removeAllAnimations];
    menu.alpha = 1;
    UIGraphicsBeginImageContextWithOptions(preview.bounds.size, YES, 2);
    [preview.layer renderInContext:UIGraphicsGetCurrentContext()];
    [UIImagePNGRepresentation(UIGraphicsGetImageFromCurrentImageContext()) writeToFile:@"/private/tmp/markline-selection-ios.png" atomically:YES];
    UIGraphicsEndImageContext();
    [view cancelSelection];
    preview.hidden = YES;
}

- (void)testVerticalEdgeScrollingExtendsSelectionAndStopsOnCancel {
    MarklineParam *param = instanceStyleParam(nil, [@"One two three four five six seven eight.\n\n" stringByPaddingToLength:4000 withString:@"One two three four five six seven eight.\n\n" startingAtIndex:0]);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 200, 180)];
    scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    [scroll addSubview:view];
    scroll.contentSize = view.bounds.size;
    [view beginSelectionGestureAtViewPoint:CGPointMake(4, 8) preferCurrentSelectionHost:NO];
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point": @(CGPointMake(4, 8))}];
    [view.selectView fireEvent:MarklineSelectEventChangeSelection info:@{@"point": @(CGPointMake(100, 178))}];
    const int before = document.document->selectionUpdate().snapshot.sourceRange.end;
    [view updateSelectionAutoScrollAtViewPoint:CGPointMake(100, 178) event:MarklineSelectEventChangeSelection];
    XCTAssertGreaterThan([[view valueForKey:@"selectionAutoScrollVelocityY"] doubleValue], 0);
    for (int frame = 0; frame < 30; ++frame) [view handleSelectionAutoScroll:nil];
    XCTAssertGreaterThan(scroll.contentOffset.y, 100);
    XCTAssertGreaterThan(document.document->selectionUpdate().snapshot.sourceRange.end, before);
    MarklineMagnifierView *magnifier = [view.selectView valueForKey:@"magnifier"];
    XCTAssertEqual(magnifier.sourceImage.size.width, 100);
    XCTAssertEqual(magnifier.sourceImage.size.height, 100);
    CGFloat oldY = scroll.contentOffset.y;
    CGPoint top = [view convertPoint:CGPointMake(100, scroll.bounds.origin.y + 1) fromView:scroll];
    [view updateSelectionAutoScrollAtViewPoint:top event:MarklineSelectEventChangeSelection];
    for (int frame = 0; frame < 10; ++frame) [view handleSelectionAutoScroll:nil];
    XCTAssertLessThan(scroll.contentOffset.y, oldY);
    [view cancelSelection];
    XCTAssertNil([view valueForKey:@"selectionAutoScrollLink"]);
    XCTAssertEqual([[view valueForKey:@"selectionAutoScrollVelocityY"] doubleValue], 0);
    oldY = scroll.contentOffset.y;
    [view handleSelectionAutoScroll:nil];
    XCTAssertEqual(scroll.contentOffset.y, oldY);
    scroll.contentOffset = CGPointMake(0, scroll.contentSize.height - scroll.bounds.size.height);
    CGPoint bottom = CGPointMake(100, scroll.contentOffset.y + 178);
    [view updateSelectionAutoScrollAtViewPoint:bottom event:MarklineSelectEventChangeSelection];
    XCTAssertEqual([[view valueForKey:@"selectionAutoScrollVelocityY"] doubleValue], 0);
}
@end

@implementation MarklineAppearanceXCTest
- (void)testBackgroundSubmissionCopiesParametersAndRejectsAnUnrebuiltDocument {
    MarklineParam *param = instanceStyleParam(nil, @"Background appearance submission");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.relayoutHandler = ^(MarklineParam *next, MarklineRelayoutCompletion completion) {
        XCTAssertTrue(NSThread.isMainThread);
        XCTAssertEqual(next.fontSize, 24);
        completion(document);
    };
    XCTestExpectation *done = [self expectationWithDescription:@"unchanged handler document rejected"];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        MarklineParam *next = document.param;
        next.fontSize = 24;
        [view updateAppearanceWithParam:next completion:^(BOOL adopted) {
            XCTAssertTrue(NSThread.isMainThread);
            XCTAssertFalse(adopted);
            XCTAssertEqual([[view valueForKey:@"param"] fontSize], 16);
            [done fulfill];
        }];
        next.fontSize = 48;
    });
    [self waitForExpectations:@[done] timeout:20];
}

- (void)testExplicitCodePaletteSurvivesAppearanceUpdates {
    NSString *source = @"| Name | Value |\n| --- | --- |\n| Body | Text |\n\n```cpp\nint value = 42; // comment\n```";
    MarklineStyle *style = [[MarklineStyle alloc] init];
    style.showsCodeBlockLanguage = YES;
    style.showsCodeBlockCopyButton = YES;
    MarklineDocument *initial = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, source)];
    XCTAssertNotNil(initial);
    MarklineView *view = [[MarklineView alloc] initWithDocument:initial];
    view.frame = CGRectMake(0, 0, 200, initial.height);
    for (NSNumber *darkValue in @[@YES, @NO]) {
        const BOOL dark = darkValue.boolValue;
        MarklineParam *next = [initial.param copy];
        next.foregroundColor = dark ? UIColor.whiteColor : UIColor.blackColor;
        next.backgroundColor = dark ? UIColor.blackColor : UIColor.whiteColor;
        next.layoutStyle.codeBackgroundColor = dark ? UIColor.blackColor : UIColor.whiteColor;
        next.layoutStyle.codePlainColor = dark ? 0xff00ffff : 0xffff00ff;
        next.layoutStyle.codeKeywordColor = next.layoutStyle.codePlainColor;
        next.layoutStyle.codeTypeColor = next.layoutStyle.codePlainColor;
        next.layoutStyle.codeNumberColor = next.layoutStyle.codePlainColor;
        next.layoutStyle.codeCommentColor = next.layoutStyle.codePlainColor;
        next.layoutStyle.codeLineNumberColor = 0xff00ff00;
        next.layoutStyle.tableBackgroundColor = dark ? 0xff1c1e23 : 0xffffffff;
        next.layoutStyle.tableHeaderBackgroundColor = dark ? 0xff323946 : 0xfff3f4f6;
        XCTestExpectation *done = [self expectationWithDescription:@"explicit host palette adopted"];
        [view updateAppearanceWithParam:next completion:^(BOOL adopted) {
            XCTAssertTrue(adopted);
            MarklineParam *actual = [view valueForKey:@"param"];
            XCTAssertEqualObjects(actual.content, source);
            XCTAssertEqual(actual.layoutStyle.codePlainColor, next.layoutStyle.codePlainColor);
            auto document = view.document;
            size_t colored = 0;
            size_t numbers = 0;
            size_t cells = 0;
            for (const auto& command : document->renderPlan()->commands) {
                if (command.payload.hasTablePaintPayload) {
                    const auto expected = command.payload.semantic == md::RenderSemantic::TableHeader
                        ? next.layoutStyle.tableHeaderBackgroundColor : next.layoutStyle.tableBackgroundColor;
                    XCTAssertEqual(command.payload.tableBackgroundRGBA, expected); ++cells;
                }
                if (command.payload.semantic == md::RenderSemantic::CodeLineNumber) {
                    XCTAssertEqual(command.payload.foregroundRGBA, 0xff00ff00u); ++numbers;
                }
                if (command.type == md::FrameRenderCommandType::DrawText && command.payload.codeTokenKind == md::CodeTokenKind::Plain && command.payload.semantic == md::RenderSemantic::CodeBlock) {
                    XCTAssertEqual(command.payload.foregroundRGBA, next.layoutStyle.codePlainColor); ++colored;
                }
            }
            XCTAssertGreaterThan(colored, 0u);
            XCTAssertGreaterThan(numbers, 0u);
            XCTAssertEqual(cells, 4u);
            [done fulfill];
        }];
        [self waitForExpectations:@[done] timeout:20];
    }
}

- (void)testAppearanceUpdateKeepsSourceAndWidthAndInvalidatesSelection {
    const char bytes[] = {'A', 0, 'B', ' ', 't', 'e', 'x', 't'};
    NSString *source = [[NSString alloc] initWithBytes:bytes length:sizeof(bytes) encoding:NSUTF8StringEncoding];
    MarklineParam *param = instanceStyleParam([[MarklineStyle alloc] init], source);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    [view beginSelectionGestureAtViewPoint:CGPointMake(4, 8) preferCurrentSelectionHost:NO];
    document.document->createSelectionEvent(4, 8, 4, 8, md::SelectionPhase::Start);
    XCTAssertTrue(document.document->selectionUpdate().active());
    MarklineParam *updated = document.param;
    updated.content = @"must not replace source";
    updated.maxWidth = 9;
    updated.fontSize = 32;
    updated.foregroundColor = UIColor.whiteColor;
    updated.backgroundColor = UIColor.blackColor;
    updated.layoutStyle.linkForegroundColor = UIColor.redColor;
    XCTestExpectation *done = [self expectationWithDescription:@"appearance adopted"];
    [view updateAppearanceWithParam:updated completion:^(BOOL adopted) {
        XCTAssertTrue(NSThread.isMainThread);
        XCTAssertTrue(adopted);
        MarklineParam *captured = [view valueForKey:@"param"];
        XCTAssertEqual(captured.fontSize, 32);
        XCTAssertEqual(captured.maxWidth, 200);
        XCTAssertEqualObjects(captured.content, source);
        XCTAssertEqualObjects(captured.backgroundColor, UIColor.blackColor);
        XCTAssertGreaterThan(view.intrinsicContentSize.height, document.height);
        XCTAssertFalse(document.document->selectionUpdate().active());
        [done fulfill];
    }];
    updated.fontSize = 48;
    [self waitForExpectations:@[done] timeout:20];
}

- (void)testWidthChangeCarriesPendingAppearanceAndRejectsOldResult {
    MarklineParam *param = instanceStyleParam(nil, @"A paragraph used to verify appearance and width are rebuilt together.");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    NSMutableArray<MarklineParam *> *requests = [NSMutableArray array];
    NSMutableArray<MarklineRelayoutCompletion> *results = [NSMutableArray array];
    view.relayoutHandler = ^(MarklineParam *request, MarklineRelayoutCompletion completion) {
        [requests addObject:[request copy]];
        [results addObject:[completion copy]];
    };
    MarklineParam *updated = document.param;
    updated.fontSize = 28;
    updated.layoutStyle.codeContentInsets = UIEdgeInsetsMake(10, 0, 10, 0);
    XCTestExpectation *old = [self expectationWithDescription:@"old appearance rejected"];
    XCTestExpectation *latest = [self expectationWithDescription:@"latest width accepted"];
    [view updateAppearanceWithParam:updated completion:^(BOOL adopted) { XCTAssertFalse(adopted); [old fulfill]; }];
    view.frame = CGRectMake(0, 0, 160, document.height);
    [view relayoutToWidth:160 completion:^(BOOL adopted) { XCTAssertTrue(adopted); [latest fulfill]; }];
    XCTAssertEqual(requests.count, 2u);
    XCTAssertEqual(requests.lastObject.fontSize, 28);
    XCTAssertEqual(requests.lastObject.layoutStyle.codeContentInsets.top, 10);
    results[1]([MarklineEngine buildDocumentWithParam:requests[1]]);
    results[0]([MarklineEngine buildDocumentWithParam:requests[0]]);
    [self waitForExpectations:@[old, latest] timeout:20];
    XCTAssertEqual([[view valueForKey:@"param"] fontSize], 28);
    XCTAssertEqual(view.intrinsicContentSize.width, 160);
}

- (void)testLatestAppearanceWinsAndDuplicateHandlerCompletionIsIgnored {
    MarklineParam *param = instanceStyleParam(nil, @"Latest appearance wins.");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    NSMutableArray<MarklineParam *> *requests = [NSMutableArray array];
    NSMutableArray<MarklineRelayoutCompletion> *results = [NSMutableArray array];
    view.relayoutHandler = ^(MarklineParam *request, MarklineRelayoutCompletion completion) {
        [requests addObject:[request copy]];
        [results addObject:[completion copy]];
    };
    XCTestExpectation *old = [self expectationWithDescription:@"first rejected"];
    XCTestExpectation *latest = [self expectationWithDescription:@"second accepted once"];
    MarklineParam *updated = document.param;
    updated.fontSize = 20;
    [view updateAppearanceWithParam:updated completion:^(BOOL adopted) { XCTAssertFalse(adopted); [old fulfill]; }];
    updated.fontSize = 30;
    [view updateAppearanceWithParam:updated completion:^(BOOL adopted) { XCTAssertTrue(adopted); [latest fulfill]; }];
    MarklineDocument *accepted = [MarklineEngine buildDocumentWithParam:requests[1]];
    results[1](accepted);
    results[1](accepted);
    results[0]([MarklineEngine buildDocumentWithParam:requests[0]]);
    [self waitForExpectations:@[old, latest] timeout:20];
    XCTAssertEqual([[view valueForKey:@"param"] fontSize], 30);
}

- (void)testStreamReplacementRejectsAnOutstandingAppearanceBuild {
    MarklineParam *param = instanceStyleParam(nil, @"Old document");
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    __block MarklineParam *request;
    __block MarklineRelayoutCompletion result;
    view.relayoutHandler = ^(MarklineParam *next, MarklineRelayoutCompletion completion) { request = next; result = completion; };
    XCTestExpectation *stale = [self expectationWithDescription:@"stream supersedes appearance"];
    [view updateAppearanceWithParam:document.param completion:^(BOOL adopted) { XCTAssertFalse(adopted); [stale fulfill]; }];
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    XCTestExpectation *published = [self expectationWithDescription:@"new stream publication"];
    [stream appendChunk:@"New stream document" completion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue([view applyStreamUpdate:update]);
        result([MarklineEngine buildDocumentWithParam:request]);
        [published fulfill];
    }];
    [self waitForExpectations:@[published, stale] timeout:20];
    XCTAssertEqualObjects([[view valueForKey:@"param"] content], @"New stream document");
    [stream cancel];
}

- (void)testCustomElementAppearanceRebuildsWithCapturedProviderAndPreservesFailedUpdates {
    MarklineParam *param = instanceStyleParam(nil, @"Custom <badge>element</badge> contract");
    param.customElements = customTag(@"badge", ^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
        return [[MarklinePreparedCustomElement alloc] initWithWidth:40 height:context.fontSize depth:4 markdownRect:CGRectZero accessibilityText:request.body factory:^UIView *(CGSize size, CGRect rect) {
            return [[UIView alloc] initWithFrame:(CGRect){CGPointZero, size}];
        }];
    });
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    MarklineParam *updated = document.param; updated.fontSize = 30;
    XCTestExpectation *rebuilt = [self expectationWithDescription:@"captured providers rebuild automatically"];
    [view updateAppearanceWithParam:updated completion:^(BOOL adopted) { XCTAssertTrue(adopted); [rebuilt fulfill]; }];
    [self waitForExpectations:@[rebuilt] timeout:20];
    XCTAssertEqual([[view valueForKey:@"param"] fontSize], 30);
    XCTAssertEqual(document.param.fontSize, 16);
    const CGFloat height = view.intrinsicContentSize.height;
    view.relayoutHandler = ^(MarklineParam *, MarklineRelayoutCompletion completion) { completion(nil); };
    updated.fontSize = 40;
    XCTestExpectation *failed = [self expectationWithDescription:@"failed rebuild preserves document"];
    [view updateAppearanceWithParam:updated completion:^(BOOL adopted) { XCTAssertFalse(adopted); [failed fulfill]; }];
    [self waitForExpectations:@[failed] timeout:20];
    XCTAssertEqual([[view valueForKey:@"param"] fontSize], 30);
    XCTAssertEqual(view.intrinsicContentSize.height, height);
    XCTAssertNil([view valueForKey:@"pendingAppearance"]);
}

@end

@implementation MarklineStreamBaselineFailureXCTest
- (void)testBaselineAllocationFailurePreservesPublicationAndPreviousBaseline {
    class AllocationFailureNode : public md::SyntaxNode {
    public:
        using md::SyntaxNode::SyntaxNode;
        std::shared_ptr<md::SyntaxNode> cloneShallow() const override { throw std::bad_alloc(); }
    };
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320;
    param->fontSize = 16;
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    int errors = 0;
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), {}, [&](const std::string&, const std::string& message) {
        XCTAssertEqual(message, std::string("baseline: commit-failed"));
        ++errors;
        throw std::runtime_error("host error callback also failed");
    });
    md::StreamRenderSession session;
    md::StreamPreparedDocument prepared;
    const auto render = [&](const md::StreamRenderRequest& request) {
        return session.render(request, [&](const std::string& content, uint64_t revision) {
            prepared = context.prepare(content, revision, session);
            return prepared.document;
        });
    };
    XCTAssertTrue(render(session.replace("Stable paragraph.\n\nTail")).published());
    XCTAssertTrue(context.commit(prepared));
    const auto result = render(session.append(" grows"));
    XCTAssertTrue(result.published());
    prepared.parsedDocument.root->mChildren.back()->addChild(std::make_shared<AllocationFailureNode>("probe"));
    XCTAssertFalse(context.commit(prepared));
    XCTAssertEqual(errors, 1);
    XCTAssertTrue(session.publishedDocument() == result.document());
    XCTAssertEqual(result.document()->getSourceContent(), std::string("Stable paragraph.\n\nTail grows"));
    XCTAssertFalse(context.commit(prepared));
    XCTAssertEqual(errors, 1);
    XCTAssertTrue(render(session.append(" again")).published());
    XCTAssertEqual(prepared.profile.parse.mode, md::StreamParseMode::Incremental);
    XCTAssertEqual(prepared.profile.parse.reusedAstBlockCount, size_t(1));
    XCTAssertTrue(context.commit(prepared));
}
@end

@interface MarklineHeadingXCTest : XCTestCase
@end
@implementation MarklineHeadingXCTest
- (void)testStreamedOutlineMatchesFullBuildAndOldPublicationStaysUnchanged {
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:instanceStyleParam(nil, @"")];
    NSString *prefix = @"# Stable\n\n## Tail";
    __block MarklineDocument *first;
    XCTestExpectation *initial = [self expectationWithDescription:@"initial outline"];
    [stream appendChunk:prefix completion:^(MarklineStreamUpdate *update) { first = update.document; [initial fulfill]; }];
    [self waitForExpectations:@[initial] timeout:10];
    XCTAssertEqualObjects([first.headings valueForKey:@"identifier"], (@[@"stable"]));
    NSString *suffix = @" grows\n\n## Stable";
    __block MarklineDocument *next;
    XCTestExpectation *appended = [self expectationWithDescription:@"appended outline"];
    [stream appendChunk:suffix completion:^(MarklineStreamUpdate *update) { next = update.document; [appended fulfill]; }];
    [self waitForExpectations:@[appended] timeout:10];
    MarklineDocument *full = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, [prefix stringByAppendingString:suffix])];
    XCTAssertNotNil(next);
    XCTAssertEqualObjects([next.headings valueForKey:@"identifier"], (@[@"stable", @"tail-grows"]));
    XCTestExpectation *finished = [self expectationWithDescription:@"finished outline"];
    __block MarklineDocument *final;
    [stream finishWithCompletion:^(MarklineStreamUpdate *update) { final = update.document; [finished fulfill]; }];
    [self waitForExpectations:@[finished] timeout:10];
    XCTAssertEqualObjects([final.headings valueForKey:@"identifier"], (@[@"stable", @"tail-grows", @"stable-1"]));
    XCTAssertEqualObjects([final.headings valueForKey:@"title"], [full.headings valueForKey:@"title"]);
    for (NSUInteger i = 0; i < MIN(next.headings.count, full.headings.count); ++i) {
        XCTAssertTrue(CGRectEqualToRect(next.headings[i].rect, full.headings[i].rect));
        XCTAssertEqual(next.headings[i].sourceStart, full.headings[i].sourceStart);
    }
    XCTAssertEqualObjects([first.headings valueForKey:@"identifier"], (@[@"stable"]));
    XCTAssertEqualObjects([next.headings valueForKey:@"identifier"], (@[@"stable", @"tail-grows"]));
    [stream cancel];
}
- (void)testOutlineUsesDecodedLogicalTextAndSourceBytes {
    NSString *source = @"前文\n\n# **快速**开始 &amp; `API` [指南](https://example.com)\n\n## שלום עולם\n\nSetext title\n---\n\n```md\n# Not a heading\n```";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
    NSArray<MarklineHeading *> *headings = document.headings;
    XCTAssertEqual(headings.count, 3u);
    if (headings.count != 3) return;
    XCTAssertEqualObjects(headings[0].title, @"快速开始 & API 指南");
    XCTAssertEqualObjects(headings[0].identifier, @"快速开始-api-指南");
    XCTAssertEqual(headings[0].level, 1);
    XCTAssertEqualObjects(headings[1].title, @"שלום עולם");
    XCTAssertEqual(headings[1].level, 2);
    XCTAssertEqualObjects(headings[2].title, @"Setext title");
    const std::string bytes(source.UTF8String);
    XCTAssertEqual(headings[0].sourceStart, (NSInteger)bytes.find("快速"));
    XCTAssertGreaterThan(headings[0].sourceEnd, headings[0].sourceStart);
    XCTAssertGreaterThan(headings[0].rect.size.height, 0);
    XCTAssertGreaterThan(headings[1].rect.origin.y, headings[0].rect.origin.y);
    MarklineDocument *imageHeading = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"# ![Diagram](https://example.com/outline.png) title")];
    XCTAssertEqualObjects(imageHeading.headings.firstObject.title, @"Diagram title");
    XCTAssertEqualObjects(imageHeading.headings.firstObject.identifier, @"diagram-title");
}
- (void)testDuplicateAndNaturallySuffixedAnchorsStayUnique {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"# API\n\n# API\n\n# API-1\n\n# API\n\n# !!!\n\n# é\n\n# é")];
    NSArray *ids = [document.headings valueForKey:@"identifier"];
    XCTAssertEqualObjects(ids, (@[@"api", @"api-1", @"api-1-1", @"api-2", @"section", @"é", @"é-1"]));
}
- (void)testNestedHeadingGeometryAndWidthRelayoutKeepIdentifiers {
    NSString *source = @"> ## A long nested heading that wraps across multiple lines\n\n> Content\n\n### Final";
    MarklineParam *param = instanceStyleParam(nil, source); param.maxWidth = 100;
    MarklineDocument *narrow = [MarklineEngine buildDocumentWithParam:param];
    param.maxWidth = 400;
    MarklineDocument *wide = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertEqual(narrow.headings.count, 2u);
    XCTAssertEqualObjects([narrow.headings valueForKey:@"identifier"], [wide.headings valueForKey:@"identifier"]);
    XCTAssertGreaterThan(narrow.headings.firstObject.rect.origin.x, 0);
    XCTAssertGreaterThan(narrow.headings.firstObject.rect.size.height, wide.headings.firstObject.rect.size.height);
}
- (void)testScrollResolvesEncodedAnchorAndClampsAtTheDocumentEnd {
    NSMutableString *source = [NSMutableString stringWithString:@"# Top\n\n"];
    for (int i = 0; i < 30; ++i) [source appendString:@"A paragraph before the destination.\n\n"];
    [source appendString:@"## 中文终点\n\nEnd."];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 200, 220)];
    scroll.contentInset = UIEdgeInsetsMake(12, 0, 18, 0);
    UIView *wrapper = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height + 40)];
    view.frame = CGRectMake(0, 40, 200, document.height); [wrapper addSubview:view]; [scroll addSubview:wrapper];
    scroll.contentSize = wrapper.bounds.size;
    XCTAssertTrue([view scrollToAnchor:@"#%E4%B8%AD%E6%96%87%E7%BB%88%E7%82%B9" animated:NO]);
    XCTAssertEqualWithAccuracy(scroll.contentOffset.y, scroll.contentSize.height - scroll.bounds.size.height + 18, 0.1);
    XCTAssertFalse([view scrollToAnchor:@"#missing" animated:NO]);
    XCTAssertTrue([view scrollToAnchor:@"top" animated:NO]);
    XCTAssertEqualWithAccuracy(scroll.contentOffset.y, view.frame.origin.y + document.headings.firstObject.rect.origin.y - 12, 0.1);
    NSString *nulAnchor = [@"top" stringByAppendingString:[NSString stringWithFormat:@"%Cbad", (unichar)0]];
    XCTAssertFalse([view scrollToAnchor:nulAnchor animated:NO]);
    XCTAssertTrue([view selectAllText]);
    MarklineRejectingSelectionDelegate *delegate = [[MarklineRejectingSelectionDelegate alloc] init];
    __block BOOL replaced = NO;
    delegate.eventObserver = ^(MarklineView *target, MarklineEvent *event) {
        if (replaced || event.type != MarklineEventTypeSelection || ((MarklineSelectionEvent *)event).phase != MarklineSelectionPhaseCancel) return;
        replaced = YES;
        MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"# Replacement")];
        MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
        [update setValue:@1 forKey:@"revision"]; [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"]; [update setValue:next forKey:@"document"];
        XCTAssertTrue([target applyStreamUpdate:update]);
    };
    view.delegate = delegate;
    XCTAssertFalse([view scrollToAnchor:@"top" animated:NO]);
    XCTAssertTrue(replaced);
}
- (void)testReplacementDoesNotResolveRemovedAnchorsAndDetachedViewCannotScroll {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"# Removed")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:first];
    XCTAssertFalse([view scrollToAnchor:@"removed" animated:NO]);
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"## Current")];
    MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
    [update setValue:@1 forKey:@"revision"]; [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"]; [update setValue:next forKey:@"document"];
    XCTAssertTrue([view applyStreamUpdate:update]);
    XCTAssertFalse([view scrollToAnchor:@"removed" animated:NO]);
    XCTAssertEqualObjects(next.headings.firstObject.identifier, @"current");
    XCTAssertEqualObjects(first.headings.firstObject.identifier, @"removed");
    XCTAssertEqual([MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"plain")].headings.count, 0u);
}
@end

@interface MarklineSearchXCTest : XCTestCase
@end
@implementation MarklineSearchXCTest
- (void)testConcurrentQueriesOfOnePublishedDocumentStayIndependent {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Alpha alpha Straße STRASSE é é")];
    XCTestExpectation *done = [self expectationWithDescription:@"concurrent queries"];
    dispatch_group_t group = dispatch_group_create();
    auto failures = std::make_shared<std::atomic<int>>(0);
    for (int worker = 0; worker < 4; ++worker) dispatch_group_async(group, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            for (int round = 0; round < 20; ++round) for (NSString *query in @[@"alpha", @"strasse", @"é"]) {
                if ([document findText:query caseSensitive:NO limit:100].count != 2) ++*failures;
            }
        }
    });
    dispatch_group_notify(group, dispatch_get_main_queue(), ^{ [done fulfill]; });
    [self waitForExpectations:@[done] timeout:10];
    XCTAssertEqual(failures->load(), 0);
    XCTAssertFalse(document.document->selectionUpdate().snapshot.valid());
}
- (void)testCodeHighlightTracksHorizontalScrollingAndDoesNotPaintTheFixedGutter {
    md::Font_iOS codeFont("monospace", md::Font::PLAIN, 14);
    CFStringRef face = CTFontCopyPostScriptName(codeFont.nativeFont());
    XCTAssertTrue([(__bridge NSString *)face hasPrefix:@"Menlo"]);
    CFRelease(face);
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```cpp\nprefix prefix prefix prefix prefix prefix prefix target\n```")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 240, 160)];
    UIViewController *controller = [[UIViewController alloc] init];
    window.rootViewController = controller;
    [controller.view addSubview:view]; window.hidden = NO;
    XCTestExpectation *ready = [self expectationWithDescription:@"visible code search preview"];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [ready fulfill]; });
    [self waitForExpectations:@[ready] timeout:5];
    NSData *before = UIImagePNGRepresentation(codeHostImage(view));
    XCTAssertEqual([view highlightText:@"target" caseSensitive:YES limit:100], 1u);
    XCTAssertEqualObjects(before, UIImagePNGRepresentation(codeHostImage(view)));
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    host.scrollView.contentOffset = CGPointMake(MAX(0, host.scrollView.contentSize.width - host.scrollView.bounds.size.width), 0);
    [host.contentView.layer displayIfNeeded];
    [view clearSearchHighlights];
    UIImage *scrolled = codeHostImage(view);
    [view highlightText:@"target" caseSensitive:YES limit:100];
    UIImage *highlighted = codeHostImage(view);
    XCTAssertNotEqualObjects(UIImagePNGRepresentation(scrolled), UIImagePNGRepresentation(highlighted));
    XCTAssertEqualObjects(codeHostColumn(scrolled, host.pinnedLeadingWidth, 0, view.bounds.size.height), codeHostColumn(highlighted, host.pinnedLeadingWidth, 0, view.bounds.size.height));
    XCTAssertTrue([UIImagePNGRepresentation(highlighted) writeToFile:@"/private/tmp/markline-search-ios-preview.png" atomically:YES]);
    window.hidden = YES;
}
- (void)testRenderedSearchCrossesInlineStylesButDoesNotSearchLinkMetadata {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"[Guide](https://example.com \"title words\") **bold** &amp; plain")];
    NSArray *matches = [document findText:@"Guide bold & plain" caseSensitive:YES limit:100];
    XCTAssertEqual(matches.count, 1u);
    XCTAssertEqualObjects(((MarklineSelectionSnapshot *)matches.firstObject).selectedText, @"Guide bold & plain");
    XCTAssertEqual([document findText:@"example.com" caseSensitive:YES limit:100].count, 0u);
    XCTAssertEqual([document findText:@"title words" caseSensitive:YES limit:100].count, 0u);
    XCTAssertEqual([document findText:@"&amp;" caseSensitive:YES limit:100].count, 0u);
}
- (void)testCanonicalUnicodeCaseFoldingAndGraphemeBoundaries {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Straße STRASSE σς ΣΣ é é 👩‍💻")];
    NSArray *folded = [document findText:@"strasse" caseSensitive:NO limit:100];
    XCTAssertEqual(folded.count, 2u);
    XCTAssertEqualObjects(((MarklineSelectionSnapshot *)folded.firstObject).selectedText, @"Straße");
    XCTAssertEqual([document findText:@"σσ" caseSensitive:NO limit:100].count, 2u);
    XCTAssertEqual([document findText:@"é" caseSensitive:YES limit:100].count, 2u);
    XCTAssertEqual([document findText:@"́" caseSensitive:YES limit:100].count, 0u);
    XCTAssertEqual([document findText:@"👩" caseSensitive:YES limit:100].count, 0u);
    XCTAssertEqual([document findText:@"👩‍💻" caseSensitive:YES limit:100].count, 1u);
    const std::string nul("A\0B", 3);
    XCTAssertEqual(md::normalizeUtf8(nul, md::UnicodeNormalizationForm::NFC), nul);
    XCTAssertEqual(md::caseFoldUtf8(nul), std::string("a\0b", 3));
    MarklineDocument *overlap = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"sß")];
    NSArray<MarklineSelectionSnapshot *> *matches = [overlap findText:@"ss" caseSensitive:NO limit:100];
    XCTAssertEqual(matches.count, 1u);
    XCTAssertEqualObjects(matches.firstObject.selectedText, @"ß");
}
- (void)testWrappedCodeAndRTLResultsKeepBlockContainerAndSourceGeometry {
    MarklineStyle *style = [[MarklineStyle alloc] init]; style.wrapsCodeBlockLines = YES;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, @"שלום עולם\n\n```cpp\nalpha beta gamma repeated repeated repeated\nreturn alpha;\n```")];
    NSArray<MarklineSelectionSnapshot *> *matches = [document findText:@"alpha" caseSensitive:YES limit:100];
    XCTAssertEqual(matches.count, 2u);
    for (MarklineSelectionSnapshot *match in matches) {
        XCTAssertGreaterThan(match.sourceRange.length, 0u);
        XCTAssertGreaterThan(match.fragments.count, 0u);
        for (MarklineSelectionRect *rect in match.fragments) { XCTAssertGreaterThan(rect.rect.size.height, 0); XCTAssertGreaterThan(rect.blockContainerIdentifier.length, 0u); }
    }
    XCTAssertEqual([document findText:@"שלום עולם" caseSensitive:YES limit:100].count, 1u);
    XCTAssertEqual([document findText:@"```" caseSensitive:YES limit:100].count, 0u);
    XCTAssertEqual([document findText:@"1" caseSensitive:YES limit:100].count, 0u);
}
- (void)testTableMatchesDoNotCrossCellBoundaries {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"| Left | Right |\n|---|---|\n| Alpha | Beta |\n| Alpha | Gamma |")];
    XCTAssertEqual([document findText:@"Alpha" caseSensitive:YES limit:100].count, 2u);
    XCTAssertEqual([document findText:@"Alpha Beta" caseSensitive:YES limit:100].count, 0u);
}
- (void)testLimitsAndHighlightStateDoNotChangeSelectionAndClearOnReplacement {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"one one one")];
    XCTestExpectation *queried = [self expectationWithDescription:@"worker search"];
    __block NSArray<MarklineSelectionSnapshot *> *backgroundMatches;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        backgroundMatches = [document findText:@"one" caseSensitive:YES limit:100];
        [queried fulfill];
    });
    [self waitForExpectations:@[queried] timeout:10];
    XCTAssertEqual([document findText:@"one" caseSensitive:YES limit:2].count, 2u);
    XCTAssertEqual([document findText:@"one" caseSensitive:YES limit:0].count, 0u);
    XCTAssertEqual([document findText:@"" caseSensitive:YES limit:100].count, 0u);
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    XCTAssertEqual(view.searchMatches.count, 0u);
    XCTAssertTrue([view applySearchResults:backgroundMatches fromDocument:document]);
    XCTAssertEqual(view.searchMatches.count, 3u);
    XCTAssertTrue([view selectAllText]);
    NSString *selection = view.selectedText;
    XCTAssertEqual([view highlightText:@"one" caseSensitive:YES limit:2], 2u);
    view.activeSearchResultIndex = 1;
    XCTAssertEqualObjects(view.selectedText, selection);
    XCTAssertEqual(view.activeSearchResultIndex, 1);
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"replacement")];
    MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
    [update setValue:@1 forKey:@"revision"]; [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"]; [update setValue:next forKey:@"document"];
    XCTAssertTrue([view applyStreamUpdate:update]);
    XCTAssertFalse([view applySearchResults:backgroundMatches fromDocument:document]);
    XCTAssertEqual(view.searchMatches.count, 0u);
    XCTAssertEqual(view.activeSearchResultIndex, -1);
    XCTAssertEqual([document findText:@"one" caseSensitive:YES limit:100].count, 3u);
}
- (void)testHighlightPixelsAndEmphasisAreRemovedWithoutRebuildingTheDocument {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Find alpha and alpha.")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.frame = CGRectMake(0, 0, 200, document.height);
    NSData *before = UIImagePNGRepresentation(codeHostImage(view));
    XCTAssertEqual([view highlightText:@"alpha" caseSensitive:YES limit:100], 2u);
    NSData *highlighted = UIImagePNGRepresentation(codeHostImage(view));
    XCTAssertNotEqualObjects(before, highlighted);
    view.activeSearchResultIndex = 0;
    XCTAssertNotEqualObjects(highlighted, UIImagePNGRepresentation(codeHostImage(view)));
    [view clearSearchHighlights];
    XCTAssertEqualObjects(before, UIImagePNGRepresentation(codeHostImage(view)));
}
@end

@interface MarklinePlaybackView (PlaybackTests)
- (void)advancePlayback:(NSTimeInterval)elapsed;
@end

static MarklineStreamUpdate *playbackUpdate(MarklineDocument *document, uint64_t revision, BOOL final = NO) {
    MarklineStreamUpdate *update = [MarklineStreamUpdate new];
    [update setValue:document forKey:@"document"];
    [update setValue:@(revision) forKey:@"revision"];
    [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"];
    [update setValue:@(final) forKey:@"final"];
    return update;
}

#import "MLPerformanceViewController.h"
@interface MLPerformanceViewController (PlaybackDemoTest)
- (void)togglePlaybackPause;
- (void)showAllPlayback;
- (void)resetStreaming;
- (void)consumeUpdate:(MarklineStreamUpdate *)update fromStream:(MarklineStream *)stream;
- (void)scrollToLatestContent;
- (CGFloat)latestContentOffsetY;
- (void)advanceFollowing:(NSTimeInterval)elapsed;
- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView;
- (void)scrollViewDidEndDragging:(UIScrollView *)scrollView willDecelerate:(BOOL)decelerate;
- (void)scrollViewDidEndDecelerating:(UIScrollView *)scrollView;
@end

@interface MarklineColdImagePlaybackDemo : MLPerformanceViewController
@property (nonatomic, copy) NSString *imageURL;
@end
@implementation MarklineColdImagePlaybackDemo
- (NSString *)streamingSource {
    return [[super streamingSource] stringByReplacingOccurrencesOfString:@"https://www.markdownguide.org/assets/images/san-juan-mountains.jpg" withString:self.imageURL];
}
@end

static NSString *MLSearchDemoTestSource(void) {
    return @"# Markline 文档\n\n"
        @"共享排版内核负责字形、换行与基线，平台负责画布和原生控件。\n\n"
        @"阅读 **排版原理** 与 [Guide](https://example.com/source-only \"metadata-only\")。\n\n"
        @"Guide 记录构建参数、布局结果和文档生命周期。\n\n"
        @"## 多语言\n\nStraße 与 STRASSE；组合重音 é；中文和 العربية 123。\n\n"
        @"## 阶段\n\n| 内容 | 参考 |\n| --- | --- |\n| 字体与换行 | Guide |\n| 片段与索引 | 排版结果 |\n\n"
        @"## 代码\n\n```kotlin\nval title = \"Guide\"\nval paragraph = \"排版\"\n```\n\n"
        @"文档发布后，绘制和交互使用同一版排版结果。";
}


@interface MLSearchViewController (SearchDemoTest)
- (void)searchDocument;
- (void)scheduleSearch;
@end

@interface MarklineSearchDemoXCTest : XCTestCase
@property (nonatomic, strong) UIWindow *window;
@property (nonatomic, strong) UIWindow *previousWindow;
@property (nonatomic, strong) MLSearchViewController *controller;
@end

@implementation MarklineSearchDemoXCTest
- (void)setUp {
    [super setUp];
    self.continueAfterFailure = NO;
    self.previousWindow = UIApplication.sharedApplication.keyWindow;
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = MLSearchDemoTestSource();
    param.fontSize = 16;
    self.controller = [[MLSearchViewController alloc] initWithParam:param];
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:self.controller];
    [self.window makeKeyAndVisible];
    [self.window layoutIfNeeded];
    NSPredicate *ready = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [object valueForKey:@"document"] != nil && [[[object valueForKey:@"statusLabel"] text] isEqualToString:@"0 处匹配"];
    }];
    [self waitForExpectations:@[[self expectationForPredicate:ready evaluatedWithObject:self.controller handler:nil]] timeout:15];
}

- (void)tearDown {
    [self.controller beginAppearanceTransition:NO animated:NO];
    [self.controller endAppearanceTransition];
    self.window.hidden = YES;
    self.window.rootViewController = nil;
    self.controller = nil;
    self.window = nil;
    [self.previousWindow makeKeyWindow];
    self.previousWindow = nil;
    [super tearDown];
}

- (void)query:(NSString *)text {
    UISearchBar *bar = [self.controller valueForKey:@"searchBar"];
    bar.text = text;
    [bar.delegate searchBar:bar textDidChange:text];
}

- (void)waitForMatches:(NSUInteger)count {
    NSPredicate *ready = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        MarklineView *view = [object valueForKey:@"marklineView"];
        NSString *status = [[object valueForKey:@"statusLabel"] text];
        return view.searchMatches.count == count && [status isEqualToString:[NSString stringWithFormat:@"%lu 处匹配", (unsigned long)count]];
    }];
    [self waitForExpectations:@[[self expectationForPredicate:ready evaluatedWithObject:self.controller handler:nil]] timeout:10];
}

- (void)testSearchHighlightsBodyLinkTableAndCodeAndClears {
    [self query:@"Guide"];
    [self waitForMatches:4];
    MarklineView *view = [self.controller valueForKey:@"marklineView"];
    for (MarklineSelectionSnapshot *match in view.searchMatches) XCTAssertEqualObjects(match.selectedText, @"Guide");
    XCTAssertEqual(view.activeSearchResultIndex, 0);
    [self.window layoutIfNeeded];
    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithBounds:self.window.bounds];
    UIImage *image = [renderer imageWithActions:^(UIGraphicsImageRendererContext *context) {
        [self.window drawViewHierarchyInRect:self.window.bounds afterScreenUpdates:YES];
    }];
    XCTAssertTrue([UIImagePNGRepresentation(image) writeToFile:@"/private/tmp/markline-search-ios.png" atomically:YES]);
    [self query:@"source-only"];
    [self waitForMatches:0];
    [self query:@"排版"];
    [self waitForMatches:5];
    UISearchBar *bar = [self.controller valueForKey:@"searchBar"];
    [bar.delegate searchBarCancelButtonClicked:bar];
    [self waitForMatches:0];
    XCTAssertEqualObjects(bar.text, @"");
    XCTAssertEqual(view.activeSearchResultIndex, -1);
}

- (void)testCaseSensitivityAndRapidInput {
    [self query:@"strasse"];
    [self waitForMatches:2];
    UISwitch *toggle = [self.controller valueForKey:@"caseSwitch"];
    toggle.on = YES;
    [toggle sendActionsForControlEvents:UIControlEventValueChanged];
    [self waitForMatches:0];
    [self query:@"Guide"];
    [self query:@"source-only"];
    [self query:@"STRASSE"];
    [self waitForMatches:1];
    MarklineView *view = [self.controller valueForKey:@"marklineView"];
    XCTAssertEqualObjects(view.searchMatches.firstObject.selectedText, @"STRASSE");
}

- (void)testCompletedOldQueryCannotReplaceNewInput {
    [self query:@"Guide"];
    [self.controller searchDocument];
    NSOperationQueue *worker = [self.controller valueForKey:@"worker"];
    [worker waitUntilAllOperationsAreFinished];
    [self query:@"source-only"];
    XCTestExpectation *delivered = [self expectationWithDescription:@"old callback discarded"];
    dispatch_async(dispatch_get_main_queue(), ^{
        MarklineView *view = [self.controller valueForKey:@"marklineView"];
        XCTAssertEqual(view.searchMatches.count, 0u);
        [delivered fulfill];
    });
    [self waitForExpectations:@[delivered] timeout:5];
    [self waitForMatches:0];
}

- (void)testLeavingPageDiscardsCompletedQuery {
    [self query:@"Guide"];
    [self.controller searchDocument];
    NSOperationQueue *worker = [self.controller valueForKey:@"worker"];
    [worker waitUntilAllOperationsAreFinished];
    [self.controller beginAppearanceTransition:NO animated:NO];
    [self.controller endAppearanceTransition];
    XCTestExpectation *delivered = [self expectationWithDescription:@"offscreen callback discarded"];
    dispatch_async(dispatch_get_main_queue(), ^{
        MarklineView *view = [self.controller valueForKey:@"marklineView"];
        XCTAssertEqual(view.searchMatches.count, 0u);
        [delivered fulfill];
    });
    [self waitForExpectations:@[delivered] timeout:5];
}

- (void)testWidthChangeRebuildsAndSearchesNewDocument {
    [self query:@"Guide"];
    [self waitForMatches:4];
    MarklineDocument *previous = [self.controller valueForKey:@"document"];
    NSArray *matches = [[self.controller valueForKey:@"marklineView"] searchMatches];
    CGRect frame = self.window.frame;
    frame.size.width -= 80;
    self.window.frame = frame;
    [self.window layoutIfNeeded];
    NSPredicate *rebuilt = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [object valueForKey:@"document"] != previous;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:rebuilt evaluatedWithObject:self.controller handler:nil]] timeout:10];
    [self waitForMatches:4];
    MarklineDocument *current = [self.controller valueForKey:@"document"];
    XCTAssertEqualWithAccuracy(current.param.maxWidth, previous.param.maxWidth - 80, 0.5);
    MarklineView *view = [self.controller valueForKey:@"marklineView"];
    XCTAssertFalse([view applySearchResults:matches fromDocument:previous]);
    XCTAssertEqual(view.searchMatches.count, 4u);
}

- (void)testSearchUsesAnIndependentSnapshotOfCurrentContent {
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = @"# 当前页面\n\n当前文章独有关键词。";
    param.fontSize = 19;
    MLSearchViewController *controller = [[MLSearchViewController alloc] initWithParam:param];
    param.content = @"后来切换的另一篇文档";
    param.fontSize = 12;
    [self.controller beginAppearanceTransition:NO animated:NO];
    [self.controller endAppearanceTransition];
    self.controller = controller;
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:controller];
    [self.window layoutIfNeeded];
    NSPredicate *ready = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [object valueForKey:@"document"] != nil;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:ready evaluatedWithObject:controller handler:nil]] timeout:15];
    [self query:@"独有关键词"];
    [self waitForMatches:1];
    [self query:@"Guide"];
    [self waitForMatches:0];
    MarklineDocument *document = [controller valueForKey:@"document"];
    XCTAssertEqual(document.param.fontSize, 19);
    XCTAssertEqualObjects(document.param.content, @"# 当前页面\n\n当前文章独有关键词。");
}

- (void)testSampleListSearchButtonOpensDemo {
    MLDetailViewController *detail = [[MLDetailViewController alloc] init];
    detail.plistName = @"markline_extended_grammar.plist";
    UINavigationController *navigation = [[UINavigationController alloc] initWithRootViewController:detail];
    self.window.rootViewController = navigation;
    [detail loadViewIfNeeded];
    UIBarButtonItem *button = detail.navigationItem.rightBarButtonItem;
    XCTAssertFalse(button.enabled);
    NSPredicate *loaded = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        MLDetailViewController *controller = object;
        return controller.navigationItem.rightBarButtonItem.enabled;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:loaded evaluatedWithObject:detail handler:nil]] timeout:15];
    XCTAssertEqualObjects(button.accessibilityLabel, @"正文搜索");
    XCTAssertTrue([UIApplication.sharedApplication sendAction:button.action to:button.target from:button forEvent:nil]);
    XCTAssertTrue([navigation.topViewController isKindOfClass:MLSearchViewController.class]);
    NSArray<MLTableViewCellModel *> *models = [detail valueForKey:@"dataSource"];
    NSMutableArray<NSString *> *contents = [NSMutableArray array];
    for (MLTableViewCellModel *model in models) [contents addObject:model.rawString];
    MarklineParam *source = [navigation.topViewController valueForKey:@"sourceParam"];
    XCTAssertEqualObjects(source.content, [contents componentsJoinedByString:@"\n\n"]);
    XCTAssertEqual(source.fontSize, models.firstObject.param.fontSize);
    XCTAssertEqualObjects(source.fontName, models.firstObject.param.fontName);
    XCTAssertEqualObjects(source.allowedCustomHTMLTags, models.firstObject.param.allowedCustomHTMLTags);
    XCTAssertGreaterThan(source.customElements.count, 0u);
    NSPredicate *shown = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [object transitionCoordinator] == nil;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:shown evaluatedWithObject:navigation handler:nil]] timeout:5];
}
@end

static NSUInteger MLPlaybackParamCopies = 0;
@interface MLPlaybackCountingParam : MarklineParam
@end
@implementation MLPlaybackCountingParam
- (id)copyWithZone:(NSZone *)zone { ++MLPlaybackParamCopies; return [super copyWithZone:zone]; }
@end

@interface MarklinePlaybackXCTest : XCTestCase
@end
@implementation MarklinePlaybackXCTest
- (void)testPlaybackAssignmentHandlesNonMonotonicSourceAndVisualRows {
    md::LeafRenderNode root({}, md::RenderNodeKind::Document);
    root.setRect({0, 0, 320, 60});
    const double tops[] = {40, 0, 20, 20};
    for (int index = 0; index < 4; ++index) {
        auto child = std::make_unique<md::LeafRenderNode>(md::IntrinsicSize{}, md::RenderNodeKind::Text);
        child->setRect({index == 3 ? 10.0 : 0.0, tops[index], 10, 16});
        md::FrameRenderItem item;
        item.type = md::FrameTypeText;
        item.sourceRange = {index, index + 1};
        item.editTextData().text = std::string(1, char('A' + index));
        item.rect = {0, 0, 10, 16};
        item.baseline = 12;
        child->setLocalRenderItems({item});
        root.appendChild(std::move(child));
    }
    const auto snapshot = md::RenderSnapshot::build(root);
    const auto plan = md::PlaybackPlan::build(*snapshot);
    const char *prefixes[] = {"", "B", "B\nC", "B\nCD", "B\nCD\nA"};
    for (int progress = 0; progress <= 4; ++progress) {
        const auto frame = plan.frame(progress);
        XCTAssertEqual(frame.total, 4.0);
        XCTAssertTrue(frame.text == prefixes[progress]);
    }
    XCTAssertEqual(plan.advance(0, 3), 3.0);
    md::LeafRenderNode empty({}, md::RenderNodeKind::Document);
    empty.setRect({0, 0, 320, 0});
    const auto blank = md::PlaybackPlan::build(*md::RenderSnapshot::build(empty));
    XCTAssertTrue(blank.frame(0).complete);
    XCTAssertEqual(blank.advance(0, 10), 0.0);
}

- (void)testPendingSourceRetainsPlaybackAfterOriginalDocumentIsReleased {
    std::shared_ptr<md::RenderDocument> original;
    {
        MarklineParam *param = [MarklineParam new];
        param.maxWidth = 320; param.fontSize = 16; param.fontName = @"System";
        auto builder = [MarklineEngine buildDocumentBuilderWithParam:param];
        auto runtime = [MarklineEngine paragraphLayoutRuntimeWithParam:param];
        md::StreamDocumentBuildContext context(builder, runtime, {}, {}, true, true);
        md::StreamRenderSession session;
        const auto request = session.replace(u8"Visible 正文 🇨🇳\n\n![pending(");
        md::StreamPreparedDocument prepared;
        auto result = session.render(request, [&](const std::string& content, uint64_t revision) {
            prepared = context.prepare(content, revision, session);
            return prepared.document;
        });
        XCTAssertTrue(result.published());
        if (!result.published()) return;
        original = result.document();
    }
    const auto before = original->playbackFrame(INFINITY);
    const auto snapshot = original->getRenderTree()->renderSnapshot();
    const auto end = original->getPresentationSourceEnd();
    auto pending = original->withPendingSource(original->getSourceContent() + "more", end);
    XCTAssertTrue(pending != nullptr);
    if (!pending) return;
    XCTAssertTrue(pending->getRenderTree()->renderSnapshot() == snapshot);
    std::weak_ptr<md::RenderDocument> owner = original;
    original.reset();
    XCTAssertTrue(owner.expired());
    const auto after = pending->playbackFrame(INFINITY);
    XCTAssertEqual(before.total, after.total);
    XCTAssertEqual(before.sourceEnd, after.sourceEnd);
    XCTAssertEqual(before.contentHeight, after.contentHeight);
    XCTAssertTrue(before.text == after.text);
    XCTAssertEqual(before.clips.size(), after.clips.size());
    XCTAssertEqual(pending->advancePlaybackProgress(0, after.total), after.total);
    XCTAssertFalse(pending->withPendingSource("changed prefix" + pending->getSourceContent(), end) != nullptr);
}

- (void)testStreamPreparesPlaybackForNewAndPendingSourceDocuments {
    for (bool enabled : {false, true}) {

    MarklineParam *param = [MarklineParam new];
    param.maxWidth = 320; param.fontSize = 16; param.fontName = @"System";
    auto builder = [MarklineEngine buildDocumentBuilderWithParam:param];
    auto runtime = [MarklineEngine paragraphLayoutRuntimeWithParam:param];
    md::StreamDocumentBuildContext context(builder, runtime, {}, {}, true, enabled);
    md::StreamRenderSession session;
    for (const auto& chunk : {std::string(u8"正文 Alpha 🇨🇳"), std::string("\n\n![pending")}) {
        const auto request = session.append(chunk);
        md::StreamPreparedDocument prepared;
        auto result = session.render(request, [&](const std::string& content, uint64_t revision) {
            prepared = context.prepare(content, revision, session);
            return prepared.document;
        });
        XCTAssertTrue(result.published());
        if (!result.published()) return;
#if defined(DEBUG) && DEBUG
        if (enabled) XCTAssertGreaterThan(prepared.profile.playbackPreparationNanoseconds, uint64_t(0));
        else XCTAssertEqual(prepared.profile.playbackPreparationNanoseconds, uint64_t(0));
#endif
        context.commit(prepared);
        const auto ready = result.document()->playbackFrame(INFINITY, -1, false);
        XCTAssertTrue(ready.complete);
        XCTAssertGreaterThan(ready.total, 0.0);
        const auto content = result.document()->playbackFrame(INFINITY);
        XCTAssertNotEqual(content.text.find(u8"正文"), std::string::npos);
    }
    }
}

- (void)testIncrementalPlaybackMatchesFullBuildAcrossStableBlocksAndInvalidation {
    MarklineParam *param = [MarklineParam new];
    param.maxWidth = 320; param.fontSize = 16; param.fontName = @"System";
    auto builder = [MarklineEngine buildDocumentBuilderWithParam:param];
    auto runtime = [MarklineEngine paragraphLayoutRuntimeWithParam:param];
    md::StreamDocumentBuildContext context(builder, runtime, {}, {}, true, true);
    md::StreamRenderSession session;
    const std::vector<std::string> sources = {
        u8"Stable **正文** é 🇨🇳\n\nTail",
        u8"Stable **正文** é 🇨🇳\n\nTail grows\n\n```text\ne",
        u8"Stable **正文** é 🇨🇳\n\nTail grows\n\n```text\néX\n👨‍👩‍👧‍👦 end\n```\n\n| A | B |\n|---|---|\n| first | last |\n",
        u8"Stable **正文** é 🇨🇳\n\nTail grows\n\n```text\néX\n👨‍👩‍👧‍👦 end\n```\n\n| A | B |\n|---|---|\n| first | last |\n\nNext e",
        u8"Stable **正文** é 🇨🇳\n\nTail grows\n\n```text\néX\n👨‍👩‍👧‍👦 end\n```\n\n| A | B |\n|---|---|\n| first | last |\n\nNext é done",
        "Replacement\n\nNew tail"
    };
    std::weak_ptr<md::RenderDocument> previous;
    for (size_t step = 0; step < sources.size(); ++step) {
        if (step == 4) builder->buildParam()->maxWidth = 210;
        const auto request = step == 0 || step == sources.size() - 1 ? session.replace(sources[step]) : session.append(sources[step].substr(sources[step - 1].size()));
        md::StreamPreparedDocument prepared;
        auto result = session.render(request, [&](const std::string& content, uint64_t revision) {
            prepared = context.prepare(content, revision, session);
            return prepared.document;
        });
        XCTAssertTrue(result.published());
        if (!result.published()) return;
        const auto document = result.document();
        const auto snapshot = document->getRenderTree()->renderSnapshot();
        const auto full = md::PlaybackPlan::build(*snapshot);
        const auto end = full.frame(INFINITY);
        const auto compareRects = [&](const std::vector<md::FrameRect>& a, const std::vector<md::FrameRect>& b) {
            XCTAssertEqual(a.size(), b.size());
            for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
                XCTAssertEqual(a[i].x, b[i].x); XCTAssertEqual(a[i].y, b[i].y);
                XCTAssertEqual(a[i].width, b[i].width); XCTAssertEqual(a[i].height, b[i].height);
            }
        };
        for (double progress = 0; progress <= end.total + 1; progress += 0.5) {
            for (int resume : {-1, end.sourceEnd / 2}) {
                const auto actual = document->playbackFrame(progress, resume, true, -1);
                const auto expected = full.frame(progress, resume, true, -1);
                XCTAssertEqual(actual.total, expected.total);
                XCTAssertEqual(actual.progress, expected.progress);
                XCTAssertEqual(actual.nextProgress, expected.nextProgress);
                XCTAssertEqual(actual.complete, expected.complete);
                XCTAssertEqual(actual.sourceEnd, expected.sourceEnd);
                XCTAssertEqual(actual.contentHeight, expected.contentHeight);
                XCTAssertEqual(actual.rowTop, expected.rowTop);
                XCTAssertTrue(actual.text == expected.text);
                XCTAssertTrue(actual.activeBlockContainerId == expected.activeBlockContainerId);
                compareRects(actual.clips, expected.clips); compareRects(actual.chromeClips, expected.chromeClips);
                XCTAssertEqual(actual.visualUnits.size(), expected.visualUnits.size());
                for (size_t i = 0; i < std::min(actual.visualUnits.size(), expected.visualUnits.size()); ++i) {
                    const auto& unit = actual.visualUnits[i]; const auto& baseline = expected.visualUnits[i];
                    compareRects({unit.rect}, {baseline.rect});
                    XCTAssertEqual(unit.sourceStart, baseline.sourceStart); XCTAssertEqual(unit.sourceEnd, baseline.sourceEnd);
                    XCTAssertEqual(unit.progress, baseline.progress); XCTAssertEqual(unit.rightToLeft, baseline.rightToLeft);
                    XCTAssertTrue(unit.blockContainerId == baseline.blockContainerId);
                    XCTAssertTrue(unit.progress <= actual.progress);
                }
                const int suffix = end.sourceEnd / 2;
                const auto filtered = document->playbackFrame(progress, resume, false, suffix);
                size_t expectedCount = 0;
                for (const auto& unit : expected.visualUnits) if (unit.sourceEnd > suffix) ++expectedCount;
                XCTAssertEqual(filtered.visualUnits.size(), expectedCount);

            }
            XCTAssertEqual(document->advancePlaybackProgress(progress, 1.5), full.advance(progress, 1.5));
        }
        XCTAssertTrue(context.commit(prepared));
        XCTAssertTrue(previous.expired(), @"Shared playback rows must not retain the old document");
        previous = document;
    }
}

- (void)testNativeStreamPlaybackPreparationOptionPreservesContent {
    for (NSNumber *enabled in @[@NO, @YES]) {
        MarklineParam *param = [MarklineParam new];
        param.maxWidth = 320; param.fontSize = 16;
        MarklineStream *stream = [[MarklineStream alloc] initWithParam:param renderObjectReuseEnabled:YES schedulingPolicy:MarklineStreamSchedulingPolicyAdaptive preparesPlayback:enabled.boolValue];
        XCTAssertEqual(stream.preparesPlayback, enabled.boolValue);
        XCTestExpectation *done = [self expectationWithDescription:@"stream prepared"];
        [stream replaceContent:@"正文 **Bold** 🇨🇳" completion:^(MarklineStreamUpdate *update) {
            XCTAssertTrue(update.isPublished);
            if (update.document) {
                const auto frame = update.document.document->playbackFrame(INFINITY);
                XCTAssertTrue(frame.complete);
                XCTAssertNotEqual(frame.text.find(u8"正文"), std::string::npos);
            }
            [done fulfill];
        }];
        [self waitForExpectations:@[done] timeout:10];
        [stream cancel];
    }
}

- (void)testSampleMenuContainsOnlyTheRetainedDemos {
    MLViewController *controller = [MLViewController new];
    [controller loadViewIfNeeded];
    NSArray<NSString *> *titles = @[@"Markline 扩展语法", @"Markline 生产样例集", @"Markline 流式渲染", @"Markline QA 聊天", @"大消息测试", @"文字性能对比（三个口径）", @"业务组合卡片", @"大消息流式统计"];
    XCTAssertEqual([controller tableView:controller.tableView numberOfRowsInSection:0], titles.count);
    for (NSUInteger row = 0; row < titles.count; ++row) {
        UITableViewCell *cell = [controller tableView:controller.tableView cellForRowAtIndexPath:[NSIndexPath indexPathForRow:row inSection:0]];
        XCTAssertEqualObjects(cell.textLabel.text, titles[row]);
    }
}
- (void)testLargeMessageEntryBuildsTheWholeGalleryInOneRow {
    MLViewController *menu = [MLViewController new];
    UINavigationController *navigation = [[UINavigationController alloc] initWithRootViewController:menu];
    [menu loadViewIfNeeded];
    [menu tableView:menu.tableView didSelectRowAtIndexPath:[NSIndexPath indexPathForRow:4 inSection:0]];
    MLDetailViewController *detail = (MLDetailViewController *)navigation.topViewController;
    XCTAssertTrue([detail isKindOfClass:MLDetailViewController.class]);
    XCTAssertEqualObjects(detail.title, @"大消息测试");
    XCTAssertTrue(detail.combinesSamples);
    [detail loadViewIfNeeded];
    NSPredicate *ready = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [[object valueForKey:@"dataSource"] count] == 1;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:ready evaluatedWithObject:detail handler:nil]] timeout:20];
    NSString *path = [NSBundle.mainBundle pathForResource:@"markline_production_gallery" ofType:@"plist"];
    NSArray<NSString *> *samples = [NSArray arrayWithContentsOfFile:path];
    NSString *expected = [samples componentsJoinedByString:@"\n\n"];
    MLTableViewCellModel *model = [[detail valueForKey:@"dataSource"] firstObject];
    XCTAssertGreaterThan(samples.count, 20u);
    XCTAssertEqual([detail tableView:detail.tableView numberOfRowsInSection:0], 1);
    XCTAssertEqualObjects(model.rawString, expected);
    XCTAssertEqualObjects(model.document.param.content, expected);
    XCTAssertNotNil(model.document);
    if (!model.document) return;
    XCTAssertTrue(model.document.document->renderPlan()->validate().ready());
    XCTAssertGreaterThan(model.document.height, UIScreen.mainScreen.bounds.size.height * 5);
    XCTAssertTrue(model.document.document->getSourceContent() == std::string(expected.UTF8String));
    MLTableViewCell *cell = [[MLTableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil];
    cell.model = model;
    cell.frame = CGRectMake(0, 0, model.param.maxWidth + 32, model.height);
    [cell layoutIfNeeded];
    MarklineView *body = [cell valueForKey:@"marklineView"];
    XCTAssertEqualWithAccuracy(body.bounds.size.width, model.param.maxWidth, 0.01);
    XCTAssertGreaterThanOrEqual(body.bounds.size.height, model.document.height - 1);
}
- (void)testLargeMessageSelectionScrollsAtViewportEdgesAndStopsOnRelease {
    MLDetailViewController *detail = [MLDetailViewController new];
    detail.plistName = @"markline_production_gallery.plist";
    detail.combinesSamples = YES;
    [detail loadViewIfNeeded];
    detail.tableView.frame = CGRectMake(0, 0, UIScreen.mainScreen.bounds.size.width, 220);
    detail.tableView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    NSPredicate *ready = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [[object valueForKey:@"dataSource"] count] == 1;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:ready evaluatedWithObject:detail handler:nil]] timeout:20];
    [detail.tableView layoutIfNeeded];
    MLTableViewCell *cell = [detail.tableView cellForRowAtIndexPath:[NSIndexPath indexPathForRow:0 inSection:0]];
    MarklineView *view = [cell valueForKey:@"marklineView"];
    XCTAssertNotNil(view);
    if (!view) return;
    [view beginSelectionGestureAtViewPoint:CGPointMake(4, 8) preferCurrentSelectionHost:NO];
    [view.selectView fireEvent:MarklineSelectEventStartSelection info:@{@"point": @(CGPointMake(4, 8))}];
    XCTAssertTrue(detail.tableView.scrollEnabled);
    XCTAssertFalse(detail.tableView.panGestureRecognizer.enabled);
    const int before = view.document->selectionUpdate().snapshot.sourceRange.end;
    CGPoint bottom = [view convertPoint:CGPointMake(CGRectGetMidX(detail.tableView.bounds), CGRectGetMaxY(detail.tableView.bounds) - 2) fromView:detail.tableView];
    [view.selectView fireEvent:MarklineSelectEventChangeSelection info:@{@"point": @(bottom)}];
    [view updateSelectionAutoScrollAtViewPoint:bottom event:MarklineSelectEventChangeSelection];
    XCTAssertGreaterThan([[view valueForKey:@"selectionAutoScrollVelocityY"] doubleValue], 0);
    for (int frame = 0; frame < 30; ++frame) [view handleSelectionAutoScroll:nil];
    XCTAssertGreaterThan(detail.tableView.contentOffset.y, 100);
    XCTAssertGreaterThan(view.document->selectionUpdate().snapshot.sourceRange.end, before);
    const CGFloat oldY = detail.tableView.contentOffset.y;
    CGPoint top = [view convertPoint:CGPointMake(CGRectGetMidX(detail.tableView.bounds), CGRectGetMinY(detail.tableView.bounds) + 2) fromView:detail.tableView];
    [view updateSelectionAutoScrollAtViewPoint:top event:MarklineSelectEventChangeSelection];
    XCTAssertLessThan([[view valueForKey:@"selectionAutoScrollVelocityY"] doubleValue], 0);
    for (int frame = 0; frame < 10; ++frame) [view handleSelectionAutoScroll:nil];
    XCTAssertLessThan(detail.tableView.contentOffset.y, oldY);
    [view.selectView fireEvent:MarklineSelectEventFinishSelection info:@{@"point": @(top)}];
    [view endSelectionGesture];
    XCTAssertNil([view valueForKey:@"selectionAutoScrollLink"]);
    XCTAssertTrue(detail.tableView.panGestureRecognizer.enabled);
    const CGFloat stoppedY = detail.tableView.contentOffset.y;
    [view handleSelectionAutoScroll:nil];
    XCTAssertEqual(detail.tableView.contentOffset.y, stoppedY);
    XCTAssertTrue(view.selectView.hasSelection);
    [view cancelSelection];
    XCTAssertFalse(view.selectView.hasSelection);
    XCTAssertTrue(detail.tableView.panGestureRecognizer.enabled);
}
- (void)testStreamDemoBuildsImageAndNativeBadgeAcrossChunks {
    id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
    [MarklineEngine registerImageDownloader:[MarklineDeferredImageDownloader new]];
    MLPerformanceViewController *controller = [MLPerformanceViewController new];
    @try {
        [controller loadViewIfNeeded];
        controller.view.frame = CGRectMake(0, 0, 393, 852);
        [controller.view layoutIfNeeded];
        MarklineStream *stream = [controller valueForKey:@"stream"];
            // This offscreen fixture stages every revision before manually advancing playback.
            // Backpressure itself is covered by the window/blocked-demand tests.
            ((MarklinePlaybackView *)[controller valueForKey:@"marklineView"]).buildDemandHandler = nil;
            [stream setBuildDemand:YES];
        NSArray<NSString *> *chunks = [controller valueForKey:@"chunks"];
        for (NSString *chunk in chunks) {
            XCTestExpectation *built = [self expectationWithDescription:@"demo chunk with attachments"];
            [stream appendChunk:chunk completion:^(MarklineStreamUpdate *update) {
                XCTAssertTrue(update.isPublished);
                [controller consumeUpdate:update fromStream:stream];
                [built fulfill];
            }];
            [self waitForExpectations:@[built] timeout:10];
        }
        XCTestExpectation *finished = [self expectationWithDescription:@"demo final attachments"];
        [stream finishWithCompletion:^(MarklineStreamUpdate *update) {
            XCTAssertTrue(update.isPublished);
            [controller consumeUpdate:update fromStream:stream];
            [finished fulfill];
        }];
        [self waitForExpectations:@[finished] timeout:10];
        [controller showAllPlayback];
        [controller.view layoutIfNeeded];
        MarklinePlaybackView *view = [controller valueForKey:@"marklineView"];
        XCTAssertTrue(view.isPlaybackComplete);
        const auto plan = view.contentView.document->getMainRenderPlan();
        bool foundImage = false;
        for (const auto& command : plan->commands) {
            if (!command.payload.resourceSizing) continue;
            if (command.payload.resourceSizing->url.find("san-juan-mountains.jpg") == std::string::npos) continue;
            foundImage = true;
            XCTAssertEqualWithAccuracy(command.payload.rect.x, 0.0, 0.01);
            XCTAssertEqualWithAccuracy(command.payload.rect.width, 240.0, 0.01);
            XCTAssertEqualWithAccuracy(command.payload.rect.height, 160.0, 0.01);
        }
        XCTAssertTrue(foundImage);
        codeHostImage(view);
        NSMutableArray<UIView *> *pending = [NSMutableArray arrayWithObject:view];
        UIView *badge = nil;
        while (pending.count) {
            UIView *child = pending.lastObject;
            [pending removeLastObject];
            if ([child.accessibilityIdentifier isEqualToString:@"stream-demo-badge"]) badge = child;
            [pending addObjectsFromArray:child.subviews];
        }
        XCTAssertNotNil(badge);
        UILabel *badgeLabel = (UILabel *)badge.subviews.firstObject;
        XCTAssertTrue([badgeLabel isKindOfClass:UILabel.class]);
        XCTAssertEqualObjects(badgeLabel.text, @"原生状态标签");
        XCTAssertEqualWithAccuracy(badge.bounds.size.width, 104.0, 0.01);
        XCTAssertEqualWithAccuracy(badge.bounds.size.height, 24.0, 0.01);
        MarklineParam *param = [controller valueForKey:@"param"];
        MarklineCustomElementProvider *provider = param.customElements.firstObject.provider;
        md::CustomElementRequest rawRequest;
        auto request = [[MarklineCustomElementRequest alloc] initWithCoreRequest:rawRequest];
        md::CustomElementLayoutContext rawContext;
        auto context = [[MarklineCustomElementContext alloc] initWithCoreContext:rawContext];
        MarklinePreparedCustomElement *product = provider.prepare(request, context);
        double width = product.width, ascent = product.height, descent = product.depth;
        UIView *baselineHost = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 200, 200)];
        UILabel *probe = [UILabel new];
        probe.font = badgeLabel.font;
        probe.text = badgeLabel.text;
        probe.translatesAutoresizingMaskIntoConstraints = NO;
        [baselineHost addSubview:probe];
        [NSLayoutConstraint activateConstraints:@[
            [probe.leadingAnchor constraintEqualToAnchor:baselineHost.leadingAnchor],
            [probe.widthAnchor constraintEqualToConstant:width],
            [probe.heightAnchor constraintEqualToConstant:badgeLabel.bounds.size.height],
            [probe.firstBaselineAnchor constraintEqualToAnchor:baselineHost.topAnchor constant:100]
        ]];
        [baselineHost layoutIfNeeded];
        XCTAssertGreaterThan(descent, 0.0);
        XCTAssertEqualWithAccuracy(ascent + descent, 24.0, 0.01);
        XCTAssertEqualWithAccuracy(CGRectGetMinY(probe.frame) + ascent - CGRectGetMinY(badgeLabel.frame), 100.0, 0.5);
        [controller resetStreaming];
        MarklinePlaybackView *reset = [controller valueForKey:@"marklineView"];
        XCTAssertFalse(reset.isPlaying);
        XCTAssertEqual(reset.contentView.document->getSourceContent(), std::string("流式输出准备中…"));
    } @finally {
        [(MarklineStream *)[controller valueForKey:@"stream"] cancel];
        [(MarklinePlaybackView *)[controller valueForKey:@"marklineView"] releaseContent];
        [MarklineEngine registerImageDownloader:previous];
    }
}
- (void)testStreamDemoControlsAndLatestPendingResult {
    MLPerformanceViewController *controller = [MLPerformanceViewController new];
    [controller loadViewIfNeeded];
    controller.view.frame = CGRectMake(0, 0, 393, 852);
    [controller.view layoutIfNeeded];
    MarklinePlaybackView *view = [controller valueForKey:@"marklineView"];
    XCTAssertTrue(view.playbackEnabled);
    NSArray<NSString *> *chunks = [controller valueForKey:@"chunks"];
    XCTAssertGreaterThan(chunks.firstObject.length, 200u);
    NSString *fixture = [NSString stringWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"markline_streaming" ofType:@"md"] encoding:NSUTF8StringEncoding error:nil];
    XCTAssertGreaterThan(fixture.length, 2000u);
    XCTAssertEqualObjects([chunks componentsJoinedByString:@""], fixture);
    XCTAssertTrue([fixture containsString:@"## 五、持续增长的正文"]);
    [controller togglePlaybackPause];
    XCTAssertTrue(view.playbackPaused);
    MarklineStream *stream = [controller valueForKey:@"stream"];
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First")];
    MarklineDocument *last = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First latest pending text")];
    [controller consumeUpdate:playbackUpdate(first, 1) fromStream:stream];
    [controller consumeUpdate:playbackUpdate(last, 2, YES) fromStream:stream];
    XCTAssertTrue(view.isPlaying);
    XCTAssertTrue([((UILabel *)[controller valueForKey:@"playbackStatus"]).text containsString:@"接收完成"]);
    [controller showAllPlayback];
    XCTAssertTrue(view.isPlaybackComplete);
    XCTAssertEqual(view.contentView.document->getSourceContent(), last.document->getSourceContent());
    [controller resetStreaming];
    MarklinePlaybackView *reset = [controller valueForKey:@"marklineView"];
    XCTAssertFalse(reset.playbackPaused);
    XCTAssertFalse([((UILabel *)[controller valueForKey:@"playbackStatus"]).text containsString:@"接收完成"]);
}
- (void)testIndependentRelayoutPreservesPendingAndRefreshesRevealedGeometry {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First")];
    MarklineDocument *latest = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First latest content repeated long enough to occupy several lines before the end.")];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)]; view.playbackEnabled = YES;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO]; [view layoutIfNeeded];
    [view applyStreamUpdate:playbackUpdate(latest, 2, YES) replacingContent:NO];
    [view advancePlayback:0.05];
    NSString *visible = view.accessibilityLabel;
    CGFloat previousHeight = view.displayHeight;
    MarklineParam *param = [first.param copy]; param.fontSize = 30;
    XCTestExpectation *done = [self expectationWithDescription:@"playback relayout current source"];
    [view.contentView updateAppearanceWithParam:param completion:^(BOOL adopted) { XCTAssertTrue(adopted); [done fulfill]; }];
    [self waitForExpectations:@[done] timeout:10];
    XCTAssertTrue(view.isPlaying); XCTAssertFalse(view.isPlaybackComplete); XCTAssertNotNil(view.contentView.layer.mask);
    XCTAssertEqual(view.contentView.document->getSourceContent(), first.document->getSourceContent());
    XCTAssertEqualObjects(view.accessibilityLabel, visible);
    XCTAssertGreaterThan(view.displayHeight, previousHeight);
    [view showAll];
    XCTAssertTrue(view.isPlaybackComplete);
    XCTAssertEqual(view.contentView.document, latest.document);
}
- (void)testFinalCompletionIsSeparateFromNetworkAndFiresOnlyOnce {
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Still revealing")];
    __block int completed = 0; view.playbackCompletionHandler = ^{ ++completed; };
    [view applyStreamUpdate:playbackUpdate(document, 1) replacingContent:NO];
    [view showAll]; XCTAssertFalse(view.isPlaybackComplete); XCTAssertEqual(completed, 0);
    [view applyStreamUpdate:playbackUpdate(document, 2, YES) replacingContent:NO];
    XCTAssertTrue(view.isPlaybackComplete); XCTAssertEqual(completed, 1);
    [view showAll]; [view advancePlayback:1]; XCTAssertEqual(completed, 1);
}
- (void)testMixedMetricsAndAttachmentsNeverShrinkVisibleHeight {
    for (NSString *source in @[@"Hello <sup>2</sup> and <sub>3</sub> text\n\nNext", @"![Diagram](https://example.com/image.png)\n\nTail", @"**Bold** [link](https://example.com) &amp; é 👨‍👩‍👧‍👦\n\nNext"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        const double total = document.document->playbackFrame(INFINITY).total;
        double previous = 0;
        for (double i = 0; i <= total; ++i) {
            const auto frame = document.document->playbackFrame(i);
            XCTAssertGreaterThanOrEqual(frame.contentHeight + 0.01, previous);
            previous = frame.contentHeight;
        }
    }
}
- (void)testPixelsAdvanceAndFinishedOutputMatchesImmediateRendering {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFGHIJKLMNO\n\nHidden tail")];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height)];
    view.playbackEnabled = YES; [view bindDocument:document]; view.playbackRate = 10;
    [view advancePlayback:0.1]; NSData *first = UIImagePNGRepresentation(codeHostImage(view));
    [view advancePlayback:0.1]; NSData *second = UIImagePNGRepresentation(codeHostImage(view));
    XCTAssertNotEqualObjects(first, second);
    XCTAssertTrue([second writeToFile:@"/private/tmp/markline-playback-ios-preview.png" atomically:YES]);
    [view showAll]; NSData *full = UIImagePNGRepresentation(codeHostImage(view));
    MarklinePlaybackView *immediate = [[MarklinePlaybackView alloc] initWithFrame:view.frame]; [immediate bindDocument:document];
    XCTAssertEqualObjects(full, UIImagePNGRepresentation(codeHostImage(immediate)));
}
- (void)testPreparedDocumentCanBePlayedIndependentlyByTwoViews {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFG\n\nSecond")];
    auto work = std::async(std::launch::async, [document] { return [document preparePlayback]; });
    XCTAssertTrue(work.get());
    MarklinePlaybackView *a = [MarklinePlaybackView new], *b = [MarklinePlaybackView new];
    a.playbackEnabled = YES; b.playbackEnabled = YES; [a bindDocument:document]; [b bindDocument:document];
    a.playbackRate = 10; b.playbackRate = 10;
    [a advancePlayback:0.1]; [b advancePlayback:0.15]; [b advancePlayback:0.1];
    XCTAssertEqualObjects(a.accessibilityLabel, @"AB"); XCTAssertEqualObjects(b.accessibilityLabel, @"ABC");
    XCTAssertEqual(a.contentView.document, b.contentView.document);
}
- (void)testRowPlaybackRestoresCodeAndTablePixelsAtCompletion {
    for (NSString *source in @[@"```text\nalpha\n\nomega\n```", @"| A | B |\n|---|---|\n| C | D |\n| E | F |", @"> quoted **words** and a link\n\nNext paragraph"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height)];
        view.playbackEnabled = YES; [view bindDocument:document]; view.playbackRate = 40;
        [view advancePlayback:0.1];
        XCTAssertGreaterThan(codeHostImage(view).size.height, 0);
        [view showAll];
        MarklinePlaybackView *immediate = [[MarklinePlaybackView alloc] initWithFrame:view.frame]; [immediate bindDocument:document];
        XCTAssertEqualObjects(UIImagePNGRepresentation(codeHostImage(view)), UIImagePNGRepresentation(codeHostImage(immediate)));
    }
}
- (void)testSwitchPreservesConfiguredContentView {
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES;
    MarklineDocument *a = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First")];
    MarklineDocument *b = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First second")];
    [view applyStreamUpdate:playbackUpdate(a, 1) replacingContent:NO];
    MarklineView *content = view.contentView;
    content.selectionActions = @[[[MarklineSelectionAction alloc] initWithIdentifier:@"custom" title:@"Custom"]];
    [view applyStreamUpdate:playbackUpdate(b, 2) replacingContent:NO]; [view showAll];
    XCTAssertEqual(view.contentView, content); XCTAssertEqual(content.selectionActions.count, 1u);
}
- (void)testClustersKeepUnicodeAndPublishedGeometryIntact {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"A é 👨‍👩‍👧‍👦 שלום")];
    const auto before = document.document->publicationSnapshot();
    auto first = document.document->playbackFrame(1);
    XCTAssertEqual(first.text, "A"); XCTAssertFalse(first.complete);
    auto full = document.document->playbackFrame(INFINITY);
    XCTAssertTrue(full.complete); XCTAssertNotEqual(full.text.find("👨‍👩‍👧‍👦"), std::string::npos);
    for (double i = 0; i < full.total; ++i) {
        const auto frame = document.document->playbackFrame(i);
        XCTAssertNotNil([[NSString alloc] initWithBytes:frame.text.data() length:frame.text.size() encoding:NSUTF8StringEncoding]);
        XCTAssertEqual(frame.text.find("�"), std::string::npos);
        if (frame.text.find("👨") != std::string::npos) XCTAssertNotEqual(frame.text.find("👨‍👩‍👧‍👦"), std::string::npos);
        XCTAssertFalse(!frame.text.empty() && frame.text.back() == 'e');
    }
    XCTAssertEqual(before, document.document->publicationSnapshot());
}
- (void)testCodeAndTableMasksAdvanceWithoutRepaintingTheBlock {
#if MARKLINE_STREAM_PROFILING_ENABLED
    NSUInteger fixture = 0;
    for (NSString *source in @[@"```text\nabcdefghijklmnop\nqrstuvwxyz\n```", @"| abcdefghijklmnop | qrstuvwxyz |\n|---|---|\n| next | row |\n"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        const auto publication = document.document->publicationSnapshot();
        MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height)];
        view.playbackEnabled = YES; view.playbackRate = 10; [view bindDocument:document];
        [view advancePlayback:0.1];
        UIImage *first = codeHostImage(view);
        XCTAssertTrue(([UIImagePNGRepresentation(first) writeToFile:[NSString stringWithFormat:@"/private/tmp/markline-block-%lu-first.png", (unsigned long)fixture] atomically:YES]));
        __block NSUInteger paints = 0;
        md::diagnostics::setSamplePaintObserver(view.contentView, ^(bool mainHost, double milliseconds) { if (!mainHost) ++paints; });
        @try {
            [view advancePlayback:0.1];
            UIImage *second = codeHostImage(view);
            XCTAssertNotEqualObjects(UIImagePNGRepresentation(first), UIImagePNGRepresentation(second));
            XCTAssertTrue(([UIImagePNGRepresentation(second) writeToFile:[NSString stringWithFormat:@"/private/tmp/markline-block-%lu-second.png", (unsigned long)fixture] atomically:YES]));
            for (int glyph = 0; glyph < 5; ++glyph) { [view advancePlayback:0.1]; (void)codeHostImage(view); }
            XCTAssertEqual(paints, 0u, @"Mask-only glyph advances must reuse the block's rendered layers");
            XCTAssertEqual(document.document->publicationSnapshot(), publication);
            [view showAll];
            XCTAssertTrue(([UIImagePNGRepresentation(codeHostImage(view)) writeToFile:[NSString stringWithFormat:@"/private/tmp/markline-block-%lu-full.png", (unsigned long)fixture] atomically:YES]));
        } @finally { md::diagnostics::setSamplePaintObserver(view.contentView, nil); }
        ++fixture;
    }
#endif
}

- (void)testCodeAndTablePlaybackKeepsUnicodeClustersAndScrollableCompletedRows {
    for (NSString *source in @[@"```text\né👨‍👩‍👧‍👦中文שלום\nabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\nlast\n```", @"| é👨‍👩‍👧‍👦中文שלום | abcdefghijklmnopqrstuvwxyz |\n|---|---|\n| last | row |\n"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        const auto publication = document.document->publicationSnapshot();
        const auto complete = document.document->playbackFrame(INFINITY);
        int previousSource = 0;
        for (double progress = 1; progress < complete.total; ++progress) {
            const auto frame = document.document->playbackFrame(progress);
            XCTAssertNotNil([[NSString alloc] initWithBytes:frame.text.data() length:frame.text.size() encoding:NSUTF8StringEncoding]);
            if (frame.text.find("👨") != std::string::npos) XCTAssertNotEqual(frame.text.find("👨‍👩‍👧‍👦"), std::string::npos);
            XCTAssertTrue(frame.text.empty() || frame.text.compare(0, std::string("é").size(), "é") == 0, @"source %@ progress %g text [%s]", source, progress, frame.text.c_str());
            XCTAssertGreaterThanOrEqual(frame.sourceEnd, previousSource); previousSource = frame.sourceEnd;
        }
        XCTAssertEqual(document.document->publicationSnapshot(), publication);
    }
}

- (void)testPlaybackForegroundRetainsCompletedCodeColumnsAfterHorizontalScroll {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil,
        @"```text\nabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\nnext line remains partly hidden\n```")];
    const auto first = document.document->playbackFrame(1);
    double progress = 1;
    auto frame = first;
    while (!frame.complete && frame.rowTop <= first.rowTop + 0.01) frame = document.document->playbackFrame(++progress);
    XCTAssertFalse(frame.complete);
    XCTAssertGreaterThan(frame.clips.front().width, 200.0);
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height)];
    view.playbackEnabled = YES; [view bindDocument:document]; view.playbackRate = 10;
    for (int step = 0; step < 120 && ![view.accessibilityLabel containsString:@"\nn"]; ++step) [view advancePlayback:0.1];
    XCTAssertTrue(view.isPlaying); [view layoutIfNeeded];
    BlockContainerView *host = view.contentView.blockContainers.allValues.firstObject;
    host.scrollView.contentOffset = CGPointMake(160, 0); [host updateVisiblePaintRect];
    const CGRect completedRow = CGRectMake(0, 0, 200, floor(first.contentHeight));
    const auto crop = [&](UIImage *image) {
        CGImageRef pixels = CGImageCreateWithImageInRect(image.CGImage, completedRow);
        NSData *data = UIImagePNGRepresentation([UIImage imageWithCGImage:pixels]);
        CGImageRelease(pixels);
        return data;
    };
    NSData *partial = crop(codeHostImage(view));
    [partial writeToFile:@"/private/tmp/markline-overflow-partial.png" atomically:YES];
    [view showAll];
    NSData *full = crop(codeHostImage(view));
    [full writeToFile:@"/private/tmp/markline-overflow-full.png" atomically:YES];
    // Transparent foreground compositing changes antialiased edge rounding.
    // Compare pixel error rather than PNG bytes here; the completion tests
    // separately require exact pixels after the normal paint path is restored.
    NSData *a = codeHostColumn([UIImage imageWithData:partial], 200, 0, completedRow.size.height);
    NSData *b = codeHostColumn([UIImage imageWithData:full], 200, 0, completedRow.size.height);
    XCTAssertEqual(a.length, b.length);
    double error = 0;
    for (NSUInteger i = 0; i < a.length; ++i) if (i % 4 != 3)
        error += std::abs(int(((const uint8_t *)a.bytes)[i]) - int(((const uint8_t *)b.bytes)[i]));
    XCTAssertLessThan(error / (a.length * 0.75), 2.0, @"Completed scrollable columns must remain painted");
}

- (void)testCodeAppendKeepsAnExtendedCombiningClusterVisible {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\ne")];
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\néX\n```")];
    const auto shown = first.document->playbackFrame(INFINITY);
    const auto resumed = next.document->playbackFrame(0, shown.sourceEnd);
    XCTAssertEqual(resumed.text, "é", @"shown %s source %d resumed [%s] progress %g", shown.text.c_str(), shown.sourceEnd, resumed.text.c_str(), resumed.progress);
    XCTAssertEqual(resumed.text.find("X"), std::string::npos);
}

- (void)testBuildDemandLeadTimeCountsVisibleUnitsInsteadOfHiddenTail {
    NSString *body = [@"W" stringByPaddingToLength:240 withString:@"W" startingAtIndex:0];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil,
        [NSString stringWithFormat:@"```text\n%@\n```", body])];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 200, 400)];
    window.rootViewController = [UIViewController new]; window.hidden = NO;
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 200)];
    [window.rootViewController.view addSubview:view];
    __block BOOL needed = YES;
    view.playbackEnabled = YES; view.playbackRate = 10;
    view.buildDemandHandler = ^(BOOL value) { needed = value; };
    @try {
        [view bindDocument:document];
        XCTAssertFalse(needed);
        XCTAssertGreaterThan(document.document->playbackFrame(0).total, 200);
        view.playbackRate = 60;
        XCTAssertTrue(needed, @"Hidden source must not postpone the half-second prefetch window");
    } @finally { view.buildDemandHandler = nil; [view releaseContent]; window.hidden = YES; }
}

- (void)testOffscreenCodeAndTableUnitsDoNotConsumePlaybackBudget {
    NSString *longWord = [@"W" stringByPaddingToLength:240 withString:@"W" startingAtIndex:0];
    for (NSString *source in @[[NSString stringWithFormat:@"```text\n%@\nNEXT\n```\n\nAfter", longWord],
                              [NSString stringWithFormat:@"| ABCDEFGHIJKLMNOPQRSTUVWX | %@ |\n|---|---|\n| NEXT | Tail |\n", longWord]]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        const auto publication = document.document->publicationSnapshot();
        const auto split = document.document->getBlockContainerRenderPlanSplit();
        XCTAssertTrue(split && !split->containers.empty());
        const auto& spec = split->containers.front().spec;
        XCTAssertGreaterThan(spec.viewport.contentRect.width, spec.viewport.viewportRect.width);
        const double total = document.document->playbackFrame(INFINITY).total;
        double progress = 0;
        md::PlaybackFrame frame;
        int visibleSteps = 0;
        do {
            const double next = document.document->advancePlaybackProgress(progress, 1);
            XCTAssertGreaterThan(next, progress);
            progress = next; ++visibleSteps;
            frame = document.document->playbackFrame(progress);
        } while (!frame.complete && frame.text.find("NEXT") == std::string::npos && visibleSteps < 60);
        XCTAssertLessThan(visibleSteps, 60, @"A hidden 240-character tail must not add seconds of idle playback");
        XCTAssertGreaterThan(progress, 240.0);
        XCTAssertNotEqual(frame.text.find("NEXT"), std::string::npos);
        XCTAssertEqual(document.document->playbackFrame(INFINITY).total, total);
        XCTAssertEqual(document.document->publicationSnapshot(), publication);
    }
}

- (void)testPlaybackViewportChangesKeepPartialGlyphsAndPreserveSourceProgress {
    NSString *body = [@"W" stringByPaddingToLength:240 withString:@"W" startingAtIndex:0];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil,
        [NSString stringWithFormat:@"```text\n%@\n```\n\nAfter", body])];
    const auto split = document.document->getBlockContainerRenderPlanSplit();
    const auto& spec = split->containers.front().spec;
    const auto units = md::textgeometry::collectUnits(*document.document->getRenderTree()->renderSnapshot());
    const auto& glyph = units.front().rect;
    std::vector<md::PlaybackViewport> partial{{spec.identifier, glyph.x + glyph.width / 2, glyph.x + glyph.width + 1}};
    XCTAssertEqual(document.document->advancePlaybackProgress(0, 0, partial), 0);
    const auto first = document.document->playbackFrame(document.document->advancePlaybackProgress(0, 1, partial));
    XCTAssertTrue(first.text.find("W") == 0);
    std::vector<md::PlaybackViewport> scrolled{{spec.identifier, spec.frame.x + 400 + spec.pinnedLeadingWidth, spec.frame.x + 600}};
    const double skipped = document.document->advancePlaybackProgress(0, 0, scrolled);
    XCTAssertGreaterThan(skipped, 20);
    XCTAssertLessThan(skipped, 240);
    XCTAssertEqualWithAccuracy(document.document->advancePlaybackProgress(skipped, 1, scrolled), skipped + 1, 0.0001);
    const double back = document.document->advancePlaybackProgress(skipped, 0);
    XCTAssertGreaterThanOrEqual(back, skipped);
    std::vector<md::PlaybackViewport> hidden{{spec.identifier, spec.frame.x + 100000, spec.frame.x + 100200}};
    const auto ready = document.document->playbackFrame(document.document->advancePlaybackProgress(0, 0, hidden));
    XCTAssertEqual(ready.text.find("After"), std::string::npos);
    XCTAssertNotEqual(ready.text.find(std::string(240, 'W')), std::string::npos);
    XCTAssertFalse(ready.complete);
}

- (void)testNativePlaybackUsesCurrentHorizontalScrollOffset {
    NSString *body = [@"W" stringByPaddingToLength:240 withString:@"W" startingAtIndex:0];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil,
        [NSString stringWithFormat:@"```text\n%@\nNEXT\n```", body])];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height)];
    view.playbackEnabled = YES; view.playbackRate = 10; [view bindDocument:document]; [view layoutIfNeeded];
    BlockContainerView *host = view.contentView.blockContainers.allValues.firstObject;
    host.scrollView.contentOffset = CGPointMake(400, 0);
    [view advancePlayback:0.1];
    XCTAssertGreaterThan(view.accessibilityLabel.length, 20u);
    NSString *shown = view.accessibilityLabel;
    view.playbackPaused = YES; host.scrollView.contentOffset = CGPointZero;
    [view advancePlayback:0.1]; XCTAssertEqualObjects(view.accessibilityLabel, shown);
    view.playbackPaused = NO; [view advancePlayback:0.1];
    XCTAssertTrue([view.accessibilityLabel hasPrefix:shown]);
    [view showAll];
    MarklinePlaybackView *immediate = [[MarklinePlaybackView alloc] initWithFrame:view.frame]; [immediate bindDocument:document];
    XCTAssertEqualObjects(UIImagePNGRepresentation(codeHostImage(view)), UIImagePNGRepresentation(codeHostImage(immediate)));
}

- (void)testCodeAndTableRevealClustersWithIndependentRowChrome {
    for (NSString *source in @[@"```text\nalpha\n\nomega\n```", @"| alpha | beta |\n|---|---|\n| gamma | delta |\n"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        const auto first = document.document->playbackFrame(1), second = document.document->playbackFrame(2);
        XCTAssertEqual(first.text, "a");
        XCTAssertEqual(second.text, "al");
        XCTAssertFalse(first.complete);
        XCTAssertFalse(first.activeBlockContainerId.empty());
        XCTAssertEqual(first.chromeClips.size(), 1u);
        XCTAssertGreaterThan(first.chromeClips.front().width, first.clips.back().width);
        XCTAssertEqualWithAccuracy(first.contentHeight, second.contentHeight, 0.01);
        XCTAssertEqual(first.text.find("beta"), std::string::npos);
    }
}
- (void)testCodePlaybackAppendPreservesRevealedRowsWithAndWithoutLineNumbers {
    for (NSNumber *lineNumbers in @[@NO, @YES]) {
        MarklineStyle *style = [MarklineStyle new];
        style.showsCodeBlockLineNumbers = lineNumbers.boolValue;
        MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, @"```text\nalpha\nbeta\n")];
        MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, @"```text\nalpha\nbeta\ngamma\n```\n\nAfter code.")];
        XCTAssertTrue(first.document && next.document);
        if (!first.document || !next.document) return;
        for (double progress : {2.0, 5.0}) {
            const auto shown = first.document->playbackFrame(progress);
            const auto resumed = next.document->playbackFrame(0, shown.sourceEnd);
            XCTAssertEqual(resumed.text, shown.text);
            XCTAssertEqualWithAccuracy(resumed.progress, progress, 0.01);
            XCTAssertGreaterThanOrEqual(resumed.contentHeight + 0.01, shown.contentHeight);
            XCTAssertEqual(resumed.text.find("gamma"), std::string::npos);
        }
    }
}
- (void)testCodeAndTableUseTheProsePlaybackRate {
    for (NSString *source in @[@"```text\nabcdefghijklmnop\n```", @"| abcdefghijklmnop | other |\n|---|---|\n| tail | tail |\n"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        MarklinePlaybackView *view = [MarklinePlaybackView new];
        view.playbackEnabled = YES; [view bindDocument:document];
        XCTAssertEqual(view.playbackRate, 60.0);
        [view advancePlayback:0.05];
        XCTAssertGreaterThan(view.displayHeight, 0.0);
        XCTAssertEqualObjects(view.accessibilityLabel, @"abcd");
        [view advancePlayback:0.05];
        XCTAssertEqualObjects(view.accessibilityLabel, @"abcdefg");
        [view bindDocument:document]; view.playbackRate = 120.0;
        [view advancePlayback:0.05];
        XCTAssertEqualObjects(view.accessibilityLabel, @"abcdefg");
    }
    MarklineDocument *image = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"![Image](https://example.com/row-pacing.png)")];
    XCTAssertEqual(image.document->playbackFrame(INFINITY).total, 4.0);
}
- (void)testCodePlaybackKeepsAnAlreadyVisibleGrowingLastRow {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\nbet")];
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\nbeta grows\nnext row\n```\n")];
    XCTAssertTrue(first.document && next.document);
    if (!first.document || !next.document) return;
    const auto shown = first.document->playbackFrame(INFINITY);
    const auto resumed = next.document->playbackFrame(0, shown.sourceEnd);
    XCTAssertEqualWithAccuracy(resumed.progress, shown.progress, 0.01);
    XCTAssertNotEqual(resumed.text.find("bet"), std::string::npos);
    XCTAssertEqual(resumed.text.find("beta grows"), std::string::npos);
    XCTAssertEqual(resumed.text.find("next row"), std::string::npos);
    XCTAssertGreaterThanOrEqual(resumed.contentHeight + 0.01, shown.contentHeight);
}
- (void)testClosingCodeFenceDoesNotReplayCodeOrRevealFollowingParagraph {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\n\nbeta\n")];
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\n\nbeta\n```\n\nHidden tail")];
    XCTAssertTrue(first.document && next.document);
    if (!first.document || !next.document) return;
    const auto shown = first.document->playbackFrame(INFINITY);
    const auto resumed = next.document->playbackFrame(0, shown.sourceEnd);
    XCTAssertEqual(resumed.text, shown.text);
    XCTAssertEqualWithAccuracy(resumed.progress, shown.progress, 0.01);
    XCTAssertEqual(resumed.text.find("Hidden tail"), std::string::npos);
}
- (void)testPlaybackViewDoesNotCollapseCodeWhenInstallingAnAppend {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\nbeta\n")];
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\nbeta\ngamma\n```\n\nHidden tail")];
    XCTAssertNotNil(first);
    XCTAssertNotNil(next);
    if (!first || !next) return;
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    view.playbackEnabled = YES;
    view.playbackRate = 10000;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view advancePlayback:0.15];
    const CGFloat shownHeight = view.displayHeight;
    XCTAssertFalse(view.isPlaying);
    [view applyStreamUpdate:playbackUpdate(next, 2) replacingContent:NO];
    XCTAssertTrue(view.isPlaying);
    XCTAssertGreaterThanOrEqual(view.displayHeight + 0.01, shownHeight);
    XCTAssertTrue([view.accessibilityLabel containsString:@"beta"]);
    XCTAssertFalse([view.accessibilityLabel containsString:@"gamma"]);
}
- (void)testPlaybackAppendKeepsTheCompletedParagraphSpacingUntilNewRowsAppear {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First paragraph.\n\n")];
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First paragraph.\n\nSecond paragraph with more words.")];
    XCTAssertNotNil(first);
    XCTAssertNotNil(next);
    if (!first || !next) return;
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    view.playbackEnabled = YES;
    view.playbackRate = 10000;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view advancePlayback:0.15];
    XCTAssertFalse(view.isPlaying);
    const CGFloat completedHeight = view.displayHeight;
    XCTAssertEqualWithAccuracy(completedHeight, first.height, 0.01);
    __block CGFloat previousHeight = completedHeight;
    view.playbackChangeHandler = ^(BOOL playing, CGFloat height) {
        XCTAssertGreaterThanOrEqual(height + 0.01, previousHeight);
        previousHeight = height;
    };
    [view applyStreamUpdate:playbackUpdate(next, 2) replacingContent:NO];
    XCTAssertTrue(view.isPlaying);
    XCTAssertGreaterThanOrEqual(view.displayHeight + 0.01, completedHeight);
    XCTAssertFalse([view.accessibilityLabel containsString:@"Second"]);
    [view advancePlayback:0.15];
    XCTAssertFalse(view.isPlaying);
    XCTAssertEqualWithAccuracy(view.displayHeight, next.height, 0.01);
    view.playbackChangeHandler = nil;
    MarklineDocument *replacement = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Replacement")];
    [view applyStreamUpdate:playbackUpdate(replacement, 3) replacingContent:YES];
    XCTAssertGreaterThan(view.displayHeight, 0);
    [view showAll];
    view.playbackEnabled = NO;
    view.playbackEnabled = YES;
    XCTAssertGreaterThan(view.displayHeight, 0);
    [view releaseContent];
}
- (void)testMountParameterCopiesAndInitializationCosts {
    MLPlaybackCountingParam *param = [MLPlaybackCountingParam new];
    NSMutableString *text = [NSMutableString string];
    for (int i = 0; i < 210; ++i) [text appendString:@"Mixed 中文 and emoji 😀. **Bold text**. "];
    param.content = text;
    XCTAssertNotNil([param.content dataUsingEncoding:NSUTF8StringEncoding]);
    param.maxWidth = 320; param.fontSize = 16;
    const double started = CACurrentMediaTime();
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
    [document preparePlayback];
    const double buildMs = (CACurrentMediaTime() - started) * 1000;
    XCTAssertNotNil(document); XCTAssertGreaterThan(document.height, 0);
    XCTAssertGreaterThan(document.rawContent.length, 5000u);
    MLPlaybackParamCopies = 0;
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 320, 480)];
    view.playbackEnabled = YES;
    const double mountStarted = CACurrentMediaTime();
    [view bindDocument:document]; [view layoutIfNeeded];
    const double firstMountMs = (CACurrentMediaTime() - mountStarted) * 1000;
    const NSUInteger firstCopies = MLPlaybackParamCopies;
    MLPlaybackParamCopies = 0;
    const double rebindStarted = CACurrentMediaTime();
    for (int i = 0; i < 100; ++i) [view bindDocument:document];
    const double rebindMs = (CACurrentMediaTime() - rebindStarted) * 10;
    const NSUInteger rebindCopies = MLPlaybackParamCopies / 100;
    XCTAssertEqual(firstCopies, 2u); XCTAssertEqual(rebindCopies, 2u);
    NSLog(@"ML_MOUNT_PROBE buildMs=%.3f firstMountMs=%.3f rebindMeanMs=%.3f firstCopies=%lu rebindCopies=%lu", buildMs, firstMountMs, rebindMs, (unsigned long)firstCopies, (unsigned long)rebindCopies);
    MarklineParam *bound = [view.contentView valueForKey:@"param"];
    bound.fontSize = 32;
    XCTAssertEqual(document.param.fontSize, 16);
    [view releaseContent];
}
#if MARKLINE_STREAM_PROFILING_ENABLED
- (void)testRevealDiagnosticsSeparateLastUnitFromFadeCompletion {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDE")];
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    view.playbackEnabled = YES; view.textFadeEnabled = YES; view.playbackRate = 100;
    NSMutableArray<NSNumber *> *events = [NSMutableArray array];
    [view ml_setLifecycleObserver:^(MLPlaybackDiagnosticEvent event, uint64_t revision) { [events addObject:@(event)]; }];
    [view applyStreamUpdate:playbackUpdate(document, 1, YES) replacingContent:YES];
    NSArray *firstEvents = [events filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"self == %d", MLPlaybackDiagnosticFirstUnitRevealed]];
    XCTAssertEqual(firstEvents.count, 1u);
    XCTAssertLessThan([events indexOfObject:@(MLPlaybackDiagnosticInstalled)], [events indexOfObject:@(MLPlaybackDiagnosticFirstUnitRevealed)]);
    [view advancePlayback:0.1];
    XCTAssertTrue([events containsObject:@(MLPlaybackDiagnosticFinalUnitRevealed)]);
    XCTAssertFalse([events containsObject:@(MLPlaybackDiagnosticPresentationCompleted)]);
    [view advancePlayback:0.31];
    XCTAssertTrue([events containsObject:@(MLPlaybackDiagnosticPresentationCompleted)]);
    XCTAssertLessThan([events indexOfObject:@(MLPlaybackDiagnosticFinalUnitRevealed)], [events indexOfObject:@(MLPlaybackDiagnosticPresentationCompleted)]);
    [view bindDocument:document]; [view showAll];
    NSArray *finalEvents = [events filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"self == %lu", (unsigned long)MLPlaybackDiagnosticFinalUnitRevealed]];
    XCTAssertEqual(finalEvents.count, 2u);
    [view releaseContent];
}
#endif
- (void)testPlaybackCarriesUnusedBudgetIntoPendingPublication {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"AB")];
    MarklineDocument *last = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFGHIJKLMNOPQRST")];
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    view.playbackEnabled = YES; view.playbackRate = 60;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view applyStreamUpdate:playbackUpdate(last, 2, YES) replacingContent:NO];
    [view advancePlayback:0.1];
    XCTAssertEqualObjects(view.accessibilityLabel, @"ABCDEFG");
    XCTAssertTrue(view.isPlaying);
    [view releaseContent];
}
- (void)testPlaybackHandoffDoesNotSpendBudgetAfterCallbackPauses {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"AB")];
    MarklineDocument *last = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFGHIJKLMNOPQRST")];
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES; view.textFadeEnabled = YES;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view applyStreamUpdate:playbackUpdate(last, 2, YES) replacingContent:NO];
    view.playbackChangeHandler = ^(BOOL playing, CGFloat height) { if (playing) view.playbackPaused = YES; };
    [view advancePlayback:0.1];
    XCTAssertTrue(view.playbackPaused);
    XCTAssertEqualObjects(view.accessibilityLabel, @"AB");
    view.playbackChangeHandler = nil;
    [view releaseContent];
}
- (void)testPlaybackHandoffDoesNotAdvanceAReboundIdenticalDocument {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"AB")];
    MarklineDocument *last = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFGHIJKLMNOPQRST")];
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES; view.textFadeEnabled = YES;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view applyStreamUpdate:playbackUpdate(last, 2, YES) replacingContent:NO];
    __block BOOL rebound = NO;
    view.playbackChangeHandler = ^(BOOL playing, CGFloat height) {
        if (playing && !rebound) { rebound = YES; [view bindDocument:last]; }
    };
    [view advancePlayback:0.1];
    XCTAssertTrue(rebound); XCTAssertEqualObjects(view.accessibilityLabel, @"A");
    view.playbackChangeHandler = nil; [view releaseContent];
}
- (void)testPlaybackPrimesOneClusterBeforeAnyClockTick {
    for (NSString *source in @[@"éxyz", @"👨‍👩‍👧‍👦xyz", @"```text\nalpha\n```", @"| alpha | beta |\n|---|---|\n| x | y |\n"]) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        const auto zero = document.document->playbackFrame(0);
        XCTAssertEqual(zero.progress, 0); XCTAssertTrue(zero.text.empty());
        const auto first = document.document->playbackFrame(zero.nextProgress);
        NSString *expected = [[NSString alloc] initWithBytes:first.text.data() length:first.text.size() encoding:NSUTF8StringEncoding];
        MarklinePlaybackView *view = [MarklinePlaybackView new];
        view.playbackEnabled = YES; view.textFadeEnabled = YES; view.playbackPaused = YES;
        [view bindDocument:document];
        XCTAssertEqualObjects(view.accessibilityLabel, @"");
        view.playbackPaused = NO;
        XCTAssertEqualObjects(view.accessibilityLabel, expected);
        XCTAssertFalse(view.isFading); XCTAssertTrue(view.isPlaying);
        view.playbackPaused = YES;
        [view advancePlayback:1];
        XCTAssertEqualObjects(view.accessibilityLabel, expected);
        [view releaseContent];
    }
}
- (void)testDefaultIsImmediateAndEnablingIsExplicit {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First\n\nSecond")];
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    [view bindDocument:document];
    XCTAssertFalse(view.isPlaying); XCTAssertEqualWithAccuracy(view.displayHeight, document.height, 0.01);
    view.playbackEnabled = YES;
    XCTAssertTrue(view.isPlaying); XCTAssertEqualObjects(view.accessibilityLabel, @"F");
    [view showAll]; XCTAssertFalse(view.isPlaying); XCTAssertNil(view.contentView.layer.mask);
}
- (void)testLatestPendingReplacesIntermediateResultsWithoutLosingText {
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES;
    MarklineDocument *a = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First")];
    MarklineDocument *b = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First second")];
    MarklineDocument *c = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First second third")];
    XCTAssertTrue([view applyStreamUpdate:playbackUpdate(a, 1) replacingContent:NO]);
    XCTAssertTrue([view applyStreamUpdate:playbackUpdate(b, 2) replacingContent:NO]);
    XCTAssertTrue([view applyStreamUpdate:playbackUpdate(c, 3, YES) replacingContent:NO]);
    XCTAssertEqual(view.contentView.document, a.document); XCTAssertFalse(view.isPlaybackComplete);
    view.playbackRate = 10000; [view advancePlayback:0.15];
    XCTAssertEqual(view.contentView.document, c.document);
    XCTAssertFalse([view.accessibilityLabel hasPrefix:@"FirstFirst"]);
    [view showAll]; XCTAssertTrue(view.isPlaybackComplete);
    XCTAssertEqual(view.contentView.document, c.document);
}
- (void)testPauseAndDelayedTicksDoNotCreateUnboundedCatchup {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFGHIJKLMNO")];
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES; view.playbackPaused = YES; [view bindDocument:document];
    view.playbackRate = 10;
    [view advancePlayback:30]; XCTAssertEqual(view.displayHeight, 0);
    view.playbackPaused = NO; [view advancePlayback:30];
    XCTAssertEqualObjects(view.accessibilityLabel, @"AB"); XCTAssertTrue(view.isPlaying);
    view.playbackRate = NAN; XCTAssertEqual(view.playbackRate, 60);
}
- (void)testHeightNotificationsAreNotSentForEveryCharacter {
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES;
    [view bindDocument:[MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABCDEFGHIJKLMNO")]];
    view.playbackRate = 10;
    __block int notifications = 0;
    view.playbackChangeHandler = ^(BOOL playing, CGFloat height) { ++notifications; };
    [view advancePlayback:0.1]; CGFloat height = view.displayHeight;
    [view advancePlayback:0.1];
    XCTAssertEqualWithAccuracy(view.displayHeight, height, 0.01); XCTAssertEqual(notifications, 0);
}
- (void)testReplaceAndStaleResultsCannotResumeAnOldPendingDocument {
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES;
    MarklineDocument *a = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Old")];
    MarklineDocument *b = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Old pending")];
    MarklineDocument *c = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Replacement")];
    [view applyStreamUpdate:playbackUpdate(a, 1) replacingContent:NO];
    [view applyStreamUpdate:playbackUpdate(b, 2) replacingContent:NO];
    [view applyStreamUpdate:playbackUpdate(c, 3) replacingContent:YES];
    XCTAssertEqual(view.contentView.document, c.document);
    XCTAssertFalse([view applyStreamUpdate:playbackUpdate(b, 2) replacingContent:NO]);
    [view showAll]; XCTAssertEqual(view.contentView.document, c.document);
}
- (void)testPlaybackSkipsPresentationUntilTheNextVisibleUnit {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Visible prefix with enough trailing content")];
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    view.playbackEnabled = YES; view.playbackRate = 1;
    [view bindDocument:document];
    CAShapeLayer *mask = (CAShapeLayer *)view.contentView.layer.mask;
    CGPathRef initialPath = mask.path ? CGPathRetain(mask.path) : nullptr;
    for (int i = 0; i < 10; ++i) [view advancePlayback:0.01];
    XCTAssertEqual(view.contentView.layer.mask, mask);
    XCTAssertEqual(mask.path, initialPath);
    if (initialPath) CGPathRelease(initialPath);
    XCTAssertEqualObjects(view.accessibilityLabel, @"V");
    for (int i = 0; i < 10; ++i) [view advancePlayback:0.1];
    XCTAssertGreaterThan(view.accessibilityLabel.length, 0u);
    XCTAssertLessThan(view.accessibilityLabel.length, 40u);
    [view showAll]; XCTAssertNil(view.accessibilityLabel);
}
- (void)testPlaybackBlocksTouchAndHiddenAccessibility {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"[Visible link](https://example.com)\n\nHidden tail")];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, document.height)];
    view.playbackEnabled = YES; [view bindDocument:document];
    [view advancePlayback:0.05]; [view layoutIfNeeded];
    XCTAssertTrue(view.contentView.accessibilityElementsHidden); XCTAssertTrue(view.isAccessibilityElement);
    XCTAssertFalse([view.accessibilityLabel containsString:@"Hidden"]);
    XCTAssertEqual([view hitTest:CGPointMake(1, 1) withEvent:nil], view);
    [view showAll]; XCTAssertFalse(view.contentView.accessibilityElementsHidden);
}
- (void)testWidthChangeEndsPlaybackWithoutStaleClipping {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Long text before another paragraph.\n\nTail")];
    MarklinePlaybackView *view = [MarklinePlaybackView new]; view.playbackEnabled = YES; [view bindDocument:document];
    view.frame = CGRectMake(0, 0, 90, 200); [view layoutIfNeeded];
    XCTAssertFalse(view.isPlaying); XCTAssertNil(view.contentView.layer.mask);
}
- (void)testImageSizeNotificationDoesNotFlushPlaybackWhenCustomRelayoutIsUnavailable {
    NSString *url = @"https://example.com/playback-cold-image.png";
    NSString *source = [NSString stringWithFormat:@"First paragraph still typing.\n\n![Image](%@)\n\nHidden tail", url];
    MarklineParam *param = instanceStyleParam(nil, source);
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:param];
    param.content = [source stringByAppendingString:@"\n\nLatest pending paragraph"];
    MarklineDocument *latest = [MarklineEngine buildDocumentWithParam:param];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)];
    view.playbackEnabled = YES;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view advancePlayback:0.05];
    [view applyStreamUpdate:playbackUpdate(latest, 2, YES) replacingContent:NO];
    [view layoutIfNeeded];
    NSString *visible = view.accessibilityLabel;
    CGFloat height = view.displayHeight;
    [NSNotificationCenter.defaultCenter postNotificationName:MarklineImageIntrinsicSizeDidChangeNotification object:url];
    XCTestExpectation *settled = [self expectationWithDescription:@"rejected image relayout settled"];
    dispatch_async(dispatch_get_main_queue(), ^{ [settled fulfill]; });
    [self waitForExpectations:@[settled] timeout:5];
    XCTAssertTrue(view.isPlaying);
    XCTAssertFalse(view.isPlaybackComplete);
    XCTAssertEqual(view.contentView.document, first.document);
    XCTAssertEqualObjects(view.accessibilityLabel, visible);
    XCTAssertEqualWithAccuracy(view.displayHeight, height, 0.01);
    XCTAssertNotNil(view.contentView.layer.mask);
    [view showAll];
    XCTAssertEqual(view.contentView.document, latest.document);
    XCTAssertTrue(view.isPlaybackComplete);
}
- (void)testSameWidthRelayoutPreservesPlaybackPositionPauseAndLatestPendingUpdate {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First paragraph still typing.\n\nHidden tail")];
    MarklineDocument *latest = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First paragraph still typing.\n\nHidden tail\n\nLatest pending paragraph")];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)];
    view.playbackEnabled = YES;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view advancePlayback:0.05];
    [view applyStreamUpdate:playbackUpdate(latest, 2, YES) replacingContent:NO];
    view.playbackPaused = YES;
    [view layoutIfNeeded];
    NSString *visible = view.accessibilityLabel;
    __block MarklineDocument *rebuilt;
    view.contentView.relayoutHandler = ^(MarklineParam *request, MarklineRelayoutCompletion completion) {
        XCTAssertEqualObjects(request.content, first.param.content);
        rebuilt = [MarklineEngine buildDocumentWithParam:request];
        completion(rebuilt);
    };
    XCTestExpectation *adopted = [self expectationWithDescription:@"same-width rebuild adopted"];
    [view.contentView updateAppearanceWithParam:first.param completion:^(BOOL success) {
        XCTAssertTrue(success);
        [adopted fulfill];
    }];
    [self waitForExpectations:@[adopted] timeout:5];
    XCTAssertEqual(view.contentView.document, rebuilt.document);
    XCTAssertTrue(view.isPlaying);
    XCTAssertTrue(view.playbackPaused);
    XCTAssertFalse(view.isPlaybackComplete);
    XCTAssertEqualObjects(view.accessibilityLabel, visible);
    XCTAssertNotNil(view.contentView.layer.mask);
    [view advancePlayback:0.15];
    XCTAssertEqualObjects(view.accessibilityLabel, visible);
    view.playbackPaused = NO;
    [view advancePlayback:0.05];
    XCTAssertGreaterThan(view.accessibilityLabel.length, visible.length);
    [view showAll];
    XCTAssertEqual(view.contentView.document, latest.document);
    XCTAssertTrue(view.isPlaybackComplete);
}
- (void)testFailedRelayoutLeavesPlaybackAndPendingUpdateUntouched {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First paragraph still typing.")];
    MarklineDocument *latest = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"First paragraph still typing.\n\nLatest pending paragraph")];
    MarklinePlaybackView *view = [MarklinePlaybackView new];
    view.playbackEnabled = YES;
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    [view advancePlayback:0.05];
    [view applyStreamUpdate:playbackUpdate(latest, 2, YES) replacingContent:NO];
    NSString *visible = view.accessibilityLabel;
    view.contentView.relayoutHandler = ^(MarklineParam *, MarklineRelayoutCompletion completion) { completion(nil); };
    XCTestExpectation *failed = [self expectationWithDescription:@"failed rebuild settled"];
    [view.contentView updateAppearanceWithParam:first.param completion:^(BOOL success) {
        XCTAssertFalse(success);
        [failed fulfill];
    }];
    [self waitForExpectations:@[failed] timeout:5];
    XCTAssertTrue(view.isPlaying);
    XCTAssertEqual(view.contentView.document, first.document);
    XCTAssertEqualObjects(view.accessibilityLabel, visible);
    [view showAll];
    XCTAssertEqual(view.contentView.document, latest.document);
}
- (void)testStreamDemoColdImageCompletionDoesNotSkipPendingTextOrMoveTheScrollTarget {
    id<ImageDownloaderDelegate> previous = MarklineParam.imageDownloaderDelegate;
    for (NSUInteger round = 0; round < 3; ++round) {
        MarklineDeferredImageDownloader *loader = [MarklineDeferredImageDownloader new];
        [MarklineEngine registerImageDownloader:loader];
        MarklineColdImagePlaybackDemo *controller = [MarklineColdImagePlaybackDemo new];
        controller.imageURL = [NSString stringWithFormat:@"https://example.com/%@.png", NSUUID.UUID.UUIDString];
        @try {
            [controller loadViewIfNeeded];
            controller.view.frame = CGRectMake(0, 0, 393, 852);
            [controller resetStreaming];
            MarklineStream *stream = [controller valueForKey:@"stream"];
            // This offscreen fixture stages every revision before manually advancing playback.
            // Backpressure itself is covered by the window/blocked-demand tests.
            ((MarklinePlaybackView *)[controller valueForKey:@"marklineView"]).buildDemandHandler = nil;
            [stream setBuildDemand:YES];
            NSArray<NSString *> *chunks = [controller valueForKey:@"chunks"];
            MarklinePlaybackView *view = [controller valueForKey:@"marklineView"];
            for (NSUInteger index = 0; index < chunks.count; ++index) {
                XCTestExpectation *built = [self expectationWithDescription:@"cold image demo chunk"];
                [stream appendChunk:chunks[index] completion:^(MarklineStreamUpdate *update) {
                    XCTAssertTrue(update.isPublished);
                    [controller consumeUpdate:update fromStream:stream];
                    [built fulfill];
                }];
                [self waitForExpectations:@[built] timeout:10];
                if (index == 4) {
                    for (int tick = 0; tick < 500 && !view.contentView.document->usesResource(controller.imageURL.UTF8String); ++tick) [view advancePlayback:0.05];
                    XCTAssertTrue(view.contentView.document->usesResource(controller.imageURL.UTF8String));
                    view.playbackPaused = YES;
                }
            }
            [controller.view layoutIfNeeded];
            codeHostImage(view.contentView);
            XCTAssertGreaterThan(loader.completions.count, 0u);
            const auto document = view.contentView.document;
            NSString *visible = view.accessibilityLabel;
            CGFloat height = view.displayHeight;
            UIScrollView *scroll = [controller valueForKey:@"scrollView"];
            CGFloat target = [controller latestContentOffsetY];
            CGSize contentSize = scroll.contentSize;
            UIGraphicsBeginImageContextWithOptions(CGSizeMake(80, 40), YES, 1);
            [UIColor.greenColor setFill];
            UIRectFill(CGRectMake(0, 0, 80, 40));
            UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
            UIGraphicsEndImageContext();
            for (MarklineImageTestCompletion completion in [loader.completions copy]) completion(image, nil);
            XCTestExpectation *settled = [self expectationWithDescription:@"cold image delivery and relayout settled"];
            dispatch_async(dispatch_get_main_queue(), ^{
                dispatch_async(dispatch_get_main_queue(), ^{ [settled fulfill]; });
            });
            [self waitForExpectations:@[settled] timeout:5];
            [controller.view layoutIfNeeded];
            XCTAssertTrue(view.isPlaying);
            XCTAssertTrue(view.playbackPaused);
            XCTAssertEqual(view.contentView.document, document);
            XCTAssertEqualObjects(view.accessibilityLabel, visible);
            XCTAssertEqualWithAccuracy(view.displayHeight, height, 0.01);
            XCTAssertEqualWithAccuracy([controller latestContentOffsetY], target, 0.01);
            XCTAssertTrue(CGSizeEqualToSize(scroll.contentSize, contentSize));
            XCTAssertGreaterThan(md::ResourceSizeRegistry::shared().intrinsicSize(controller.imageURL.UTF8String).width, 0.0);
            [controller showAllPlayback];
            XCTAssertTrue(view.contentView.document->getSourceContent().find("五、持续增长的正文") != std::string::npos);
        } @finally {
            [(MarklineStream *)[controller valueForKey:@"stream"] cancel];
            [(MarklinePlaybackView *)[controller valueForKey:@"marklineView"] releaseContent];
            [MarklineEngine registerImageDownloader:previous];
        }
    }
}
- (void)testDisplayLinkStopsOnPauseDetachAndRelease {
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 240, 300)]; window.hidden = NO;
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)];
    view.playbackEnabled = YES;
    [view bindDocument:[MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Long text to keep playback active for several ticks.")]];
    [window addSubview:view];
    [view setValue:@YES forKey:@"applicationActive"];
    view.playbackPaused = NO;
    if (!UIAccessibilityIsReduceMotionEnabled()) {
        XCTAssertTrue([[view valueForKey:@"playbackDisplayLink"] isKindOfClass:NSClassFromString(@"CADisplayLink")]);
        view.playbackPaused = YES;
        XCTAssertNil([view valueForKey:@"playbackDisplayLink"]);
        view.playbackPaused = NO;
        XCTAssertNotNil([view valueForKey:@"playbackDisplayLink"]);
        view.hidden = YES;
        XCTAssertNil([view valueForKey:@"playbackDisplayLink"]);
        view.hidden = NO;
        XCTAssertNotNil([view valueForKey:@"playbackDisplayLink"]);
    }
    [view removeFromSuperview]; XCTAssertNil([view valueForKey:@"playbackDisplayLink"]);
    [view releaseContent]; XCTAssertNil(view.contentView); XCTAssertFalse(view.isPlaying);
    window.hidden = YES;
}

- (void)testStreamDemoFollowsGrowingContentWithoutJumpingToTheTarget {
    if (UIAccessibilityIsReduceMotionEnabled()) return;
    MLPerformanceViewController *controller = [MLPerformanceViewController new];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 393, 852)];
    [controller loadViewIfNeeded];
    controller.view.frame = window.bounds;
    [window addSubview:controller.view];
    window.hidden = NO;
    [controller beginAppearanceTransition:YES animated:NO];
    [controller endAppearanceTransition];
    [controller.view layoutIfNeeded];
    UIScrollView *scroll = [controller valueForKey:@"scrollView"];
    scroll.contentSize = CGSizeMake(393, 3000);
    scroll.contentOffset = CGPointZero;
    [controller scrollToLatestContent];
    XCTAssertEqualWithAccuracy(scroll.contentOffset.y, 0, 0.01);
    XCTAssertNotNil([controller valueForKey:@"followDisplayLink"]);
    [controller advanceFollowing:1.0 / 60.0];
    XCTAssertGreaterThan(scroll.contentOffset.y, 0);
    XCTAssertLessThan(scroll.contentOffset.y, [controller latestContentOffsetY]);
    id clock = [controller valueForKey:@"followDisplayLink"];
    scroll.contentSize = CGSizeMake(393, 3400);
    [controller scrollToLatestContent];
    XCTAssertEqual([controller valueForKey:@"followDisplayLink"], clock);
    for (int tick = 0; tick < 60; ++tick) [controller advanceFollowing:1.0 / 60.0];
    XCTAssertEqualWithAccuracy(scroll.contentOffset.y, [controller latestContentOffsetY], 0.01);
    XCTAssertNil([controller valueForKey:@"followDisplayLink"]);
    [controller resetStreaming];
    XCTAssertEqualWithAccuracy(scroll.contentOffset.y, -scroll.adjustedContentInset.top, 0.01);
    XCTAssertNil([controller valueForKey:@"followDisplayLink"]);
    [controller beginAppearanceTransition:NO animated:NO];
    [controller endAppearanceTransition];
    [controller.view removeFromSuperview];
    window.hidden = YES;
}

- (void)testStreamDemoKeepsBodyAnchoredWhenDiagnosticTextChangesHeight {
    MLPerformanceViewController *controller = [MLPerformanceViewController new];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 393, 852)];
    [controller loadViewIfNeeded];
    controller.view.frame = window.bounds;
    [window addSubview:controller.view];
    window.hidden = NO;
    [controller.view layoutIfNeeded];
    [controller setValue:@NO forKey:@"followingLatestContent"];
    UIScrollView *scroll = [controller valueForKey:@"scrollView"];
    MarklinePlaybackView *view = [controller valueForKey:@"marklineView"];
    NSMutableString *text = [NSMutableString string];
    for (int index = 0; index < 60; ++index) [text appendFormat:@"Paragraph %d stays at the same viewport position.\n\n", index];
    MarklineParam *param = [[controller valueForKey:@"param"] copy];
    param.content = text;
    [view bindDocument:[MarklineEngine buildDocumentWithParam:param]];
    [view showAll];
    UILabel *profile = [controller valueForKey:@"profileLabel"];
    profile.text = [@"diagnostic row\n" stringByPaddingToLength:600 withString:@"diagnostic row\n" startingAtIndex:0];
    [controller.view setNeedsLayout];
    [controller.view layoutIfNeeded];
    scroll.contentOffset = CGPointMake(0, CGRectGetMinY(view.frame) + 50);
    const CGFloat anchoredY = [view convertPoint:CGPointZero toView:window].y;
    const CGFloat oldHeight = CGRectGetHeight(profile.frame);
    profile.text = @"short diagnostics";
    [controller.view setNeedsLayout];
    [controller.view layoutIfNeeded];
    XCTAssertLessThan(CGRectGetHeight(profile.frame), oldHeight);
    XCTAssertEqualWithAccuracy([view convertPoint:CGPointZero toView:window].y, anchoredY, 0.01);
    profile.text = [@"more diagnostic rows\n" stringByPaddingToLength:800 withString:@"more diagnostic rows\n" startingAtIndex:0];
    [controller.view setNeedsLayout];
    [controller.view layoutIfNeeded];
    XCTAssertEqualWithAccuracy([view convertPoint:CGPointZero toView:window].y, anchoredY, 0.01);
    [(MarklineStream *)[controller valueForKey:@"stream"] cancel];
    [view releaseContent];
    [controller.view removeFromSuperview];
    window.hidden = YES;
}

- (void)testStreamDemoDoesNotPullReadersBackUntilTheyReturnToTheBottom {
    MLPerformanceViewController *controller = [MLPerformanceViewController new];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 393, 852)];
    [controller loadViewIfNeeded];
    controller.view.frame = window.bounds;
    [window addSubview:controller.view];
    window.hidden = NO;
    [controller beginAppearanceTransition:YES animated:NO];
    [controller endAppearanceTransition];
    [controller.view layoutIfNeeded];
    UIScrollView *scroll = [controller valueForKey:@"scrollView"];
    scroll.contentSize = CGSizeMake(393, 3000);
    [controller scrollToLatestContent];
    [controller scrollViewWillBeginDragging:scroll];
    XCTAssertNil([controller valueForKey:@"followDisplayLink"]);
    scroll.contentOffset = CGPointMake(0, 300);
    scroll.contentSize = CGSizeMake(393, 3400);
    [controller scrollToLatestContent];
    [controller advanceFollowing:0.05];
    [controller scrollViewDidEndDragging:scroll willDecelerate:NO];
    XCTAssertEqualWithAccuracy(scroll.contentOffset.y, 300, 0.01);
    XCTAssertFalse([[controller valueForKey:@"followingLatestContent"] boolValue]);
    scroll.contentOffset = CGPointMake(0, [controller latestContentOffsetY] - 10);
    [controller scrollViewDidEndDragging:scroll willDecelerate:YES];
    XCTAssertFalse([[controller valueForKey:@"followingLatestContent"] boolValue]);
    [controller scrollViewDidEndDecelerating:scroll];
    XCTAssertTrue([[controller valueForKey:@"followingLatestContent"] boolValue]);
    [controller advanceFollowing:0.05];
    XCTAssertLessThan([controller latestContentOffsetY] - scroll.contentOffset.y, 10);
    [controller beginAppearanceTransition:NO animated:NO];
    [controller endAppearanceTransition];
    XCTAssertNil([controller valueForKey:@"followDisplayLink"]);
    [controller.view removeFromSuperview];
    window.hidden = YES;
}
@end

@interface MarklineSummaryXCTest : XCTestCase
@end
@implementation MarklineSummaryXCTest
- (void)testWidthRelayoutRecomputesTheVisiblePrefixWithoutExpanding {
    NSString *text = @"A long first paragraph with enough words to wrap across several display lines before the hidden tail.\n\nHidden tail";
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, text)];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.summaryLineLimit = 1;
    view.frame = CGRectMake(0, 0, 200, view.displayHeight);
    NSString *old = ((UIAccessibilityElement *)view.accessibilityElements.firstObject).accessibilityLabel;
    view.frame = CGRectMake(0, 0, 90, view.displayHeight);
    XCTestExpectation *adopted = [self expectationWithDescription:@"summary width relayout"];
    [view relayoutToWidth:90 completion:^(BOOL success) { XCTAssertTrue(success); [adopted fulfill]; }];
    [self waitForExpectations:@[adopted] timeout:10];
    XCTAssertTrue(view.isSummaryCollapsed);
    XCTAssertEqual(view.summaryLineLimit, 1u);
    NSString *current = ((UIAccessibilityElement *)view.accessibilityElements.firstObject).accessibilityLabel;
    XCTAssertLessThan(current.length, old.length);
    XCTAssertFalse([current containsString:@"Hidden"]);
}
- (void)testCollapsingAtTheBottomReturnsThePreviewToTheViewport {
    NSMutableString *source = [NSMutableString stringWithString:@"# Top\n\n"];
    for (int i = 0; i < 40; ++i) [source appendString:@"Paragraph before the end.\n\n"];
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.summaryLineLimit = 1; view.summaryExpanded = YES;
    view.frame = CGRectMake(0, 0, 200, view.displayHeight);
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 0, 200, 220)];
    [scroll addSubview:view]; scroll.contentSize = view.bounds.size;
    scroll.contentOffset = CGPointMake(0, scroll.contentSize.height - 220);
    XCTAssertGreaterThan(scroll.contentOffset.y, 0);
    __weak MarklineView *weakView = view;
    __weak UIScrollView *weakScroll = scroll;
    view.summaryChangeHandler = ^(BOOL expanded, CGFloat height) {
        weakView.frame = CGRectMake(0, 0, 200, height);
        weakScroll.contentSize = CGSizeMake(200, height);
    };
    view.summaryExpanded = NO;
    XCTAssertTrue(view.isSummaryCollapsed);
    XCTAssertLessThanOrEqual(scroll.contentOffset.y, 0.5);
    UIButton *button = [view valueForKey:@"summaryButton"];
    XCTAssertTrue(CGRectContainsRect(scroll.bounds, [view convertRect:button.frame toView:scroll]));
}
- (void)testShortDocumentsHaveNoFooterAndDisablingRestoresClipping {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Short")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    view.clipsToBounds = NO;
    __block BOOL full = NO;
    view.summaryChangeHandler = ^(BOOL expanded, CGFloat height) { full = expanded; };
    view.summaryLineLimit = 3;
    XCTAssertFalse(view.isSummaryCollapsed); XCTAssertTrue(full);
    XCTAssertEqualWithAccuracy(view.displayHeight, document.height, 0.01);
    for (UIAccessibilityElement *element in view.accessibilityElements) XCTAssertFalse([element.accessibilityLabel hasPrefix:@"Show "]);
    view.summaryLineLimit = 0;
    XCTAssertFalse(view.clipsToBounds);
}
- (void)testSummaryUsesVisualRowsAndDoesNotMutateTheDocument {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"**First** [link](https://example.com)\n\nSecond paragraph\n\nThird paragraph")];
    NSString *original = document.rawContent;
    MarklineSummary *summary = [document summaryWithLineLimit:1];
    XCTAssertTrue(summary.isTruncated);
    XCTAssertEqual(summary.lineCount, 3u);
    XCTAssertEqualObjects(summary.text, @"First link");
    XCTAssertGreaterThan(summary.contentHeight, 0);
    XCTAssertLessThan(summary.contentHeight, document.height);
    XCTAssertFalse([document summaryWithLineLimit:0].isTruncated);
    XCTAssertFalse([document summaryWithLineLimit:100].isTruncated);
    XCTAssertEqualObjects(document.rawContent, original);
    XCTAssertEqual([document findText:@"Third paragraph" caseSensitive:YES limit:10].count, 1u);
}
- (void)testBlankCodeRowsAndParallelTableCellsHaveStableRowCounts {
    MarklineDocument *code = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"```text\nalpha\n\nomega\n```")];
    MarklineSummary *first = [code summaryWithLineLimit:1], *second = [code summaryWithLineLimit:2];
    XCTAssertEqual(first.lineCount, 3u);
    XCTAssertTrue(second.isTruncated);
    XCTAssertGreaterThan(second.contentHeight, first.contentHeight);
    XCTAssertFalse([second.text containsString:@"omega"]);
    MarklineDocument *table = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"| A | B |\n|---|---|\n| C | D |\n| E | F |")];
    MarklineSummary *row = [table summaryWithLineLimit:1];
    XCTAssertEqual(row.lineCount, 3u);
    XCTAssertTrue([row.text containsString:@"A"]); XCTAssertTrue([row.text containsString:@"B"]);
    XCTAssertFalse([row.text containsString:@"C"]);
}
- (void)testAttachmentsAreAtomicAndReadTheirAlternativeText {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"![Diagram](https://example.com/summary.png)\n\nHidden paragraph")];
    MarklineSummary *summary = [document summaryWithLineLimit:1];
    XCTAssertTrue(summary.isTruncated);
    XCTAssertEqual(summary.lineCount, 2u);
    XCTAssertEqualObjects(summary.text, @"Diagram");
    const auto nodes = document.document->getAccessibilitySnapshot();
    for (const auto& node : nodes.nodes) if (node.role == md::AccessibilityRole::Image) XCTAssertGreaterThanOrEqual(summary.contentHeight + 0.01, node.rect.y + node.rect.height);
    NSString *tableSource = @"| A | B |\n|---|---|\n| ![Diagram](https://example.com/table-summary.png) | Neighbor text wraps across several lines in this cell. |\n| HiddenTail | HiddenTail |";
    MarklineDocument *table = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, tableSource)];
    MarklineSummary *tableSummary = [table summaryWithLineLimit:2];
    for (const auto& node : table.document->getAccessibilitySnapshot().nodes) if (node.role == md::AccessibilityRole::Image) XCTAssertGreaterThanOrEqual(tableSummary.contentHeight + 0.01, node.rect.y + node.rect.height);
    XCTAssertFalse([tableSummary.text containsString:@"HiddenTail"]);
}
- (void)testPreviewAndDisclosureReplaceHiddenAccessibilityTargets {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"[Visible](https://example.com)\n\nHIDDEN second\n\nHIDDEN third")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    UIAccessibilityElement *old = view.accessibilityElements.firstObject;
    view.summaryLineLimit = 1;
    view.frame = CGRectMake(0, 0, 200, view.displayHeight); [view layoutIfNeeded];
    XCTAssertTrue(view.isSummaryCollapsed);
    XCTAssertLessThan(view.displayHeight, document.height + 44);
    NSArray *elements = view.accessibilityElements;
    XCTAssertEqual(elements.count, 2u);
    XCTAssertFalse([((UIAccessibilityElement *)elements.firstObject).accessibilityLabel containsString:@"HIDDEN"]);
    XCTAssertFalse([old accessibilityActivate]);
    UIAccessibilityElement *more = elements.lastObject;
    XCTAssertEqualObjects(more.accessibilityLabel, @"Show more");
    XCTAssertTrue([more accessibilityActivate]);
    view.frame = CGRectMake(0, 0, 200, view.displayHeight); [view layoutIfNeeded];
    XCTAssertFalse(view.isSummaryCollapsed);
    XCTAssertEqualWithAccuracy(view.displayHeight, document.height + 44, 0.01);
    UIAccessibilityElement *less = view.accessibilityElements.lastObject;
    XCTAssertEqualObjects(less.accessibilityLabel, @"Show less");
    XCTAssertTrue([less accessibilityActivate]);
    view.frame = CGRectMake(0, 0, 200, view.displayHeight); [view layoutIfNeeded];
    XCTAssertTrue(view.isSummaryCollapsed);
}
- (void)testCollapsedPresentationRejectsSelectionSearchAndCodeCopyUntilExpanded {
    MarklineStyle *style = [[MarklineStyle alloc] init]; style.showsCodeBlockCopyButton = YES;
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(style, @"```cpp\nint first = 1;\nint second = 2;\n```")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:document];
    NSArray *matches = [document findText:@"int" caseSensitive:YES limit:10];
    XCTAssertTrue([view selectAllText]);
    view.summaryLineLimit = 1;
    view.frame = CGRectMake(0, 0, 200, view.displayHeight); [view layoutIfNeeded];
    XCTAssertEqualObjects(view.selectedText, @"");
    XCTAssertFalse([view selectAllText]);
    XCTAssertFalse([view applySearchResults:matches fromDocument:document]);
    XCTAssertEqual([view highlightText:@"int" caseSensitive:YES limit:10], 0u);
    XCTAssertFalse([view copyCodeBlockWithIdentifier:document.codeBlocks.firstObject.identifier]);
    BlockContainerView *host = view.blockContainers.allValues.firstObject;
    const CGPoint point = [host.codeCopyButton convertPoint:CGPointMake(5, 5) toView:view];
    XCTAssertEqual([view hitTest:point withEvent:nil], view);
    XCTAssertTrue([view handleSingleTouchEvent:point]);
    XCTAssertTrue(view.isSummaryExpanded);
    XCTAssertTrue([view applySearchResults:matches fromDocument:document]);
    XCTAssertTrue([view selectAllText]);
    XCTAssertTrue([view.selectedText containsString:@"second"]);
}
- (void)testAdoptingANewDocumentKeepsTheModeButRecomputesThePreview {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Old\n\nHidden old")];
    MarklineView *view = [[MarklineView alloc] initWithDocument:first];
    view.summaryLineLimit = 1;
    __block NSUInteger changes = 0;
    view.summaryChangeHandler = ^(BOOL expanded, CGFloat height) { XCTAssertFalse(expanded); XCTAssertGreaterThan(height, 0); ++changes; };
    MarklineDocument *next = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"New\n\nHidden new")];
    MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
    [update setValue:@1 forKey:@"revision"]; [update setValue:@(MarklineStreamRenderStatusPublished) forKey:@"status"]; [update setValue:next forKey:@"document"];
    XCTAssertTrue([view applyStreamUpdate:update]);
    view.frame = CGRectMake(0, 0, 200, view.displayHeight);
    XCTAssertEqual(view.summaryLineLimit, 1u);
    XCTAssertTrue(view.isSummaryCollapsed);
    XCTAssertEqualObjects(((UIAccessibilityElement *)view.accessibilityElements.firstObject).accessibilityLabel, @"New");
    XCTAssertEqual(changes, 1u);
    view.summaryChangeHandler = nil;
    view.summaryLineLimit = 0;
    XCTAssertFalse(view.isSummaryCollapsed);
    XCTAssertEqualWithAccuracy(view.displayHeight, next.height, 0.01);
}
- (void)testPreviewPixelsDoNotDependOnHiddenContent {
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Visible text.\n\nHIDDEN heading\n\nTail")];
    MarklineDocument *second = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"Visible text.\n\n```cpp\nint HIDDEN = 42;\n```\n\nTail")];
    MarklineView *a = [[MarklineView alloc] initWithDocument:first];
    MarklineView *b = [[MarklineView alloc] initWithDocument:second];
    a.summaryLineLimit = 1; b.summaryLineLimit = 1;
    a.frame = CGRectMake(0, 0, 200, a.displayHeight); b.frame = CGRectMake(0, 0, 200, b.displayHeight);
    XCTAssertEqualWithAccuracy(a.displayHeight, b.displayHeight, 0.01);
    UIImage *preview = codeHostImage(a);
    XCTAssertEqualObjects(UIImagePNGRepresentation(preview), UIImagePNGRepresentation(codeHostImage(b)));
    XCTAssertTrue([UIImagePNGRepresentation(preview) writeToFile:@"/private/tmp/markline-summary-ios-preview.png" atomically:YES]);
    a.summaryExpanded = YES;
    a.frame = CGRectMake(0, 0, 200, a.displayHeight);
    XCTAssertGreaterThan(a.displayHeight, b.displayHeight);
}
@end

/// Regression coverage for native-instance state versus pure C++ shaping.
@interface MarklineFontAlignmentXCTest : XCTestCase
@end

@implementation MarklineFontAlignmentXCTest

- (void)testOverflowingTrailingSpacePreservesTheWordAndFlushAlignment {
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    UIFont *font = [UIFont fontWithName:@"PingFangSC-Regular" size:14];
    NSAttributedString *prefix = [[NSAttributedString alloc] initWithString:@"abc de" attributes:@{NSFontAttributeName:font}];
    CTLineRef prefixLine = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)prefix);
    const double width = CTLineGetTypographicBounds(prefixLine, nullptr, nullptr, nullptr) + 1.0;
    CFRelease(prefixLine);
    for (NSNumber *alignment in @[@(MarklineAlignLeft), @(MarklineAlignCenter), @(MarklineAlignRight)]) {
        MarklineParam *param = [MarklineParam new]; param.content = @"abc de x"; param.fontName = @"PingFangSC"; param.fontSize = 14;
        param.maxWidth = width; param.lineSpace = 0.5; param.align = (MarklineAlign)alignment.integerValue;
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document); if (!document) continue;
        auto publication = document.document->publicationSnapshot();
        std::string firstText; double firstBaseline = -1, firstX = 0;
        for (const auto& command : publication->plan->commands) {
            auto run = command.payload.retainedGlyphRun; if (!run) continue;
            if (firstBaseline < 0) { firstBaseline = run->baselineY; firstX = run->originX; }
            if (run->baselineY == firstBaseline) firstText += run->textPaint.text;
        }
        XCTAssertEqualObjects([[NSString stringWithUTF8String:firstText.c_str()] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet], @"abc de");
        NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
        style.alignment = alignment.integerValue == MarklineAlignRight ? NSTextAlignmentRight : alignment.integerValue == MarklineAlignCenter ? NSTextAlignmentCenter : NSTextAlignmentLeft;
        NSAttributedString *text = [[NSAttributedString alloc] initWithString:param.content attributes:@{NSFontAttributeName:font, NSParagraphStyleAttributeName:style}];
        CTFramesetterRef setter = CTFramesetterCreateWithAttributedString((__bridge CFAttributedStringRef)text);
        CGPathRef path = CGPathCreateWithRect(CGRectMake(0,0,width,1000), nullptr);
        CTFrameRef frame = CTFramesetterCreateFrame(setter, CFRangeMake(0,0), path, nullptr);
        CGPoint origin; CTFrameGetLineOrigins(frame, CFRangeMake(0,1), &origin);
        XCTAssertEqualWithAccuracy(firstX, origin.x, 0.03, @"alignment=%@", alignment);
        CFRelease(frame); CGPathRelease(path); CFRelease(setter);
    }
}

- (void)testNativeInstanceAxesAndGlyphAdvancesMatchCoreText {
    using namespace md;
    PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    for (int style : {Font::PLAIN, Font::BOLD, Font::ITALIC, Font::BOLD | Font::ITALIC}) {
        for (int size : {12, 14, 19}) {
            PlatformFontBridgeRequest request;
            request.familyName = "PingFangSC"; request.fontStyle = style; request.fontSize = size;
            auto blob = PlatformFontProvider::blobProvider()(request);
            XCTAssertTrue(blob.isValid()); XCTAssertFalse(blob.applyFontTracking);
            auto cached = PlatformFontProvider::blobProvider()(request);
            XCTAssertEqual(blob.variations.get(), cached.variations.get());
            CTFontRef native = PlatformFontProvider::createFont(request.familyName, style, size);
            XCTAssertTrue(native != nullptr);
            for (NSString *text in @[@"长文", @"a", @"abc", @"Hello world"]) {
                TextShaperOptions options; options.fontName = request.familyName; options.fontStyle = style; options.fontSize = size;
                HarfBuzzAdapterOptions adapter; adapter.allowFallback = false; adapter.fontGeneration = PlatformFontProvider::currentGeneration();
                adapter.script = [text isEqualToString:@"长文"] ? "Hani" : "Latn";
                const auto result = HarfBuzzShaperAdapter::shape(text.UTF8String, options,
                    PlatformFontBridge::harfBuzzRequest(request), [blob](const HarfBuzzFontRequest&) { return blob; }, adapter);
                XCTAssertTrue(result.usedRealShaper);
                NSDictionary *attributes = @{(__bridge id)kCTFontAttributeName:(__bridge id)native};
                NSAttributedString *attributed = [[NSAttributedString alloc] initWithString:text attributes:attributes];
                CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)attributed);
                const double width = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
                // The first stage preserves HB's26.6 output precision. Tight per-run
                // bounds expose added tracking/incorrect axes without requiring bit identity.
                XCTAssertEqualWithAccuracy(result.shapedRun.advanceX, width, 0.02 * text.length, @"%d/%d %@", style, size, text);
                if ([text isEqualToString:@"长文"]) XCTAssertEqualWithAccuracy(result.shapedRun.advanceX, size * 2.0, 1e-6);
                CFRelease(line);
            }
            CFRelease(native);
        }
    }
}

- (void)testFontInstanceStateSeparatesCachedIdentityAndAppliedOverrides {
    using namespace md;
    PlatformFontProvider::registerFamily("PingFangSC", "PingFangSC-Regular", "PingFangSC-Semibold", "PingFangSC-Bold");
    PlatformFontBridgeRequest request; request.familyName = "PingFangSC"; request.fontStyle = Font::PLAIN; request.fontSize = 14;
    auto blob = PlatformFontProvider::blobProvider()(request);
    if (!blob.variations || blob.variations->empty()) { XCTSkip(@"The runtime font is not variable"); return; }
    auto other = blob;
    auto axes = std::make_shared<std::vector<FontVariationAxis>>(*blob.variations);
    bool hasWeight = false;
    for (auto& axis : *axes) if (axis.tag == "wght") { axis.value = 500; hasWeight = true; }
    XCTAssertTrue(hasWeight); other.variations = axes;
    const auto fontRequest = PlatformFontBridge::harfBuzzRequest(request);
    XCTAssertNotEqual(HarfBuzzFontHandle::prepare(fontRequest, blob).cacheKey, HarfBuzzFontHandle::prepare(fontRequest, other).cacheKey);
    TextShaperOptions options; options.fontName = request.familyName; options.fontStyle = request.fontStyle; options.fontSize = 14;
    HarfBuzzAdapterOptions adapter; adapter.allowFallback = false; adapter.script = "Latn";
    const auto shape = [&](const HarfBuzzFontBlob& data, const HarfBuzzAdapterOptions& config) {
        return HarfBuzzShaperAdapter::shape("aaaa", options, fontRequest,
            [data](const HarfBuzzFontRequest&) { return data; }, config).shapedRun.advanceX;
    };
    const double regular = shape(blob, adapter), medium = shape(other, adapter);
    XCTAssertGreaterThan(std::abs(regular - medium), 0.1);
    adapter.lifecycleOptions.variations = {{"wght", 500}};
    XCTAssertEqualWithAccuracy(shape(blob, adapter), medium, 1e-6);
}

- (void)testPlainTextLineBoundariesMatchCoreTextAtSeveralWidths {
    NSString *text = @"长文阅读需要稳定的文字布局。我们用同一段中英文正文比较两种排版方式，确保字体、字号、内容宽度和段落间距保持一致。每次都创建新的文档和视图，完成整篇文字的换行与高度计算，再交给系统正常绘制到屏幕。The same visible content is laid out with the same font and width. This comparison measures the complete document rather than an assignment or only the first viewport. Reliable measurements distinguish text shaping, line breaking, geometry publication and the system presentation pipeline.";
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    for (NSNumber *width in @[@300, @370, @500]) {
        MarklineParam *param = [MarklineParam new]; param.content = text; param.fontName = @"PingFangSC"; param.fontSize = 14;
        param.maxWidth = width.doubleValue; param.lineSpace = 0.5; param.align = MarklineAlignNatural; param.enableSemanticContentRightToLeft = NO;
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertNotNil(document); if (!document) continue;
        auto publication = document.document->publicationSnapshot();
        NSMutableDictionary<NSNumber *, NSMutableString *> *rows = [NSMutableDictionary dictionary];
        for (const auto& command : publication->plan->commands) {
            const auto& run = command.payload.retainedGlyphRun;
            if (!run) continue;
            NSNumber *key = @(run->baselineY);
            if (!rows[key]) rows[key] = [NSMutableString string];
            [rows[key] appendString:[NSString stringWithUTF8String:run->textPaint.text.c_str()]];
        }
        NSMutableArray *actual = [NSMutableArray array];
        NSCharacterSet *whitespace = NSCharacterSet.whitespaceAndNewlineCharacterSet;
        for (NSNumber *key in [rows.allKeys sortedArrayUsingSelector:@selector(compare:)]) [actual addObject:[rows[key] stringByTrimmingCharactersInSet:whitespace]];
        NSMutableParagraphStyle *style = [NSMutableParagraphStyle new]; style.minimumLineHeight = 21; style.maximumLineHeight = 21;
        NSAttributedString *attributed = [[NSAttributedString alloc] initWithString:text attributes:@{NSFontAttributeName:[UIFont fontWithName:@"PingFangSC-Regular" size:14], NSParagraphStyleAttributeName:style}];
        CTFramesetterRef setter = CTFramesetterCreateWithAttributedString((__bridge CFAttributedStringRef)attributed);
        CGPathRef path = CGPathCreateWithRect(CGRectMake(0, 0, width.doubleValue, 10000), nullptr);
        CTFrameRef frame = CTFramesetterCreateFrame(setter, CFRangeMake(0, 0), path, nullptr);
        NSMutableArray *expected = [NSMutableArray array];
        for (id object in (__bridge NSArray *)CTFrameGetLines(frame)) {
            CFRange range = CTLineGetStringRange((__bridge CTLineRef)object);
            [expected addObject:[[text substringWithRange:NSMakeRange(range.location, range.length)] stringByTrimmingCharactersInSet:whitespace]];
        }
        XCTAssertEqualObjects(actual, expected, @"width=%@", width);
        CFRelease(frame); CGPathRelease(path); CFRelease(setter);
    }
}
@end


@interface MarklineFontReuseXCTest : XCTestCase
@end

@implementation MarklineFontReuseXCTest

- (void)testTableProviderReleasesNativeOwnerAndTablesAfterLastFace {
    using namespace md;
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 14, nullptr);
    std::shared_ptr<const void> owner(font, [](const void* value) { CFRelease(value); });
    std::weak_ptr<const void> weak = owner;
    auto liveTables = std::make_shared<std::atomic<int>>(0);
    auto face = adapters::makeHarfBuzzFaceFromTables([owner, liveTables](uint32_t tag) -> std::shared_ptr<const FontData> {
        CFDataRef data = CTFontCopyTable(static_cast<CTFontRef>(owner.get()), tag, kCTFontTableOptionNoOptions);
        if (!data) return {};
        liveTables->fetch_add(1);
        std::shared_ptr<const void> table(data, [liveTables](const void* value) {
            CFRelease(value); liveTables->fetch_sub(1);
        });
        return std::make_shared<const FontData>(std::move(table), CFDataGetBytePtr(data), CFDataGetLength(data));
    }, CTFontGetUnitsPerEm(font));
    owner.reset();
    XCTAssertFalse(weak.expired());
    XCTAssertTrue(adapters::harfBuzzFaceCoversCodePoint(face, 'A'));
    XCTAssertGreaterThan(liveTables->load(), 0);
    auto retained = face;
    face.reset();
    XCTAssertFalse(weak.expired());
    XCTAssertTrue(adapters::harfBuzzFaceCoversCodePoint(retained, 'Z'));
    retained.reset();
    XCTAssertTrue(weak.expired());
    XCTAssertEqual(liveTables->load(), 0);
}


- (void)testConcurrentCoreTextFontLoadsShareOneBacking {
    using namespace md;
    PlatformFontProvider::clearCache();
    PlatformFontBridgeRequest request;
    request.kind = PlatformFontBridgeKind::IOSCoreText;
    request.familyName = "PingFangSC-Regular";
    request.fontStyle = Font::PLAIN;
    request.fontSize = 14;
    request.fontGeneration = PlatformFontProvider::currentGeneration();
    const size_t count = 6;
    std::vector<HarfBuzzFontBlob> blobs(count);
    std::atomic<size_t> waiting{0};
    std::atomic<bool> start{false};
    std::vector<std::thread> workers;
    const auto provider = PlatformFontProvider::blobProvider();
    for (size_t i = 0; i < count; ++i) workers.emplace_back([&, i] {
        @autoreleasepool {
            waiting.fetch_add(1);
            while (!start.load()) std::this_thread::yield();
            blobs[i] = provider(request);
        }
    });
    while (waiting.load() != count) std::this_thread::yield();
    start.store(true);
    for (auto& worker : workers) worker.join();
    for (const auto& blob : blobs) {
        XCTAssertTrue(blob.isValid());
        XCTAssertTrue(blob.sharesBackingWith(blobs.front()));
        XCTAssertEqual(blob.fingerprint, blobs.front().fingerprint);
    }
#if defined(DEBUG) && DEBUG
    XCTAssertEqual(PlatformFontProvider::cacheStats().loads, static_cast<size_t>(1));
#endif
}

- (void)testCoreTextTableFacesSurviveCacheClearWithoutAssembledBytes {
    using namespace md;
    const auto provider = PlatformFontProvider::blobProvider();
    for (const std::string name : {"PingFangSC-Regular", "HiraginoSans-W3", "AppleSDGothicNeo-Regular", "AppleColorEmoji", "Helvetica"}) {
        PlatformFontBridgeRequest request;
        request.kind = PlatformFontBridgeKind::IOSCoreText;
        request.familyName = name; request.fontStyle = Font::PLAIN; request.fontSize = 14;
        auto before = provider(request);
        XCTAssertTrue(before.isValid());
        XCTAssertTrue(before.face != nullptr);
        XCTAssertEqual(before.byteSize(), static_cast<size_t>(0));
        XCTAssertTrue(before.sharedData == nullptr && before.backing == nullptr && before.data.empty());
        TextShaperOptions options; options.fontSize = 14;
        auto handle = HarfBuzzFontHandle::prepare(PlatformFontBridge::harfBuzzRequest(request), before);
        PlatformFontProvider::clearCache();
        const auto after = provider(request);
        XCTAssertTrue(after.isValid());
        XCTAssertFalse(before.sharesBackingWith(after));
        XCTAssertNotEqual(before.fingerprint, after.fingerprint);
        const auto next = HarfBuzzFontHandle::prepare(PlatformFontBridge::harfBuzzRequest(request), after);
        XCTAssertNotEqual(handle.cacheKey, next.cacheKey);
        const auto a = HarfBuzzTextShaper::shapeFontFace("ABC", handle, options, "Latn", {0, 3});
        const auto b = HarfBuzzTextShaper::shapeFontFace("ABC", next, options, "Latn", {0, 3});
        XCTAssertFalse(a.glyphs.empty());
        XCTAssertEqual(a.glyphs.size(), b.glyphs.size());
        XCTAssertEqual(a.advanceX, b.advanceX);
        for (size_t i = 0; i < std::min(a.glyphs.size(), b.glyphs.size()); ++i) XCTAssertEqual(a.glyphs[i].glyphId, b.glyphs[i].glyphId);
    }
}

- (void)testCoreTextFontRegistrationChangesReplaceCachedBytes {
    using namespace md;
    const std::string alias = "MarklineFontReuseRegistrationTest";
    PlatformFontProvider::registerFamily(alias, "Helvetica", "Helvetica-Bold", "Helvetica-Bold");
    PlatformFontBridgeRequest request;
    request.kind = PlatformFontBridgeKind::IOSCoreText;
    request.familyName = alias; request.fontStyle = Font::PLAIN; request.fontSize = 14;
    const auto first = PlatformFontProvider::blobProvider()(request);
    XCTAssertTrue(first.isValid());
    const uint64_t generation = PlatformFontProvider::currentGeneration();
    PlatformFontProvider::registerFamily(alias, "Helvetica", "Helvetica-Bold", "Helvetica-Bold");
    const auto same = PlatformFontProvider::blobProvider()(request);
    XCTAssertEqual(PlatformFontProvider::currentGeneration(), generation);
    XCTAssertTrue(first.sharesBackingWith(same));
    PlatformFontProvider::registerFamily(alias, "Courier", "Courier-Bold", "Courier-Bold");
    const auto changed = PlatformFontProvider::blobProvider()(request);
    XCTAssertGreaterThan(PlatformFontProvider::currentGeneration(), generation);
    XCTAssertTrue(changed.isValid());
    XCTAssertFalse(first.sharesBackingWith(changed));
    XCTAssertNotEqual(first.fingerprint, changed.fingerprint);
}

- (void)testClearedCoreTextResolvedTokenDoesNotBecomeSystemFont {
    using namespace md;
    PlatformFontCoverageRequest request;
    request.font.kind = PlatformFontBridgeKind::IOSCoreText;
    request.font.familyName = "System"; request.font.fontSize = 14;
    request.font.fontGeneration = PlatformFontProvider::currentGeneration();
    request.codePoint = 0x1F600; request.script = "Zsye";
    const auto coverage = PlatformFontProvider::coverageProvider()(request);
    XCTAssertTrue(coverage.covered);
    XCTAssertEqual(coverage.resolvedFamilyName.find("CoreTextResolved/"), static_cast<size_t>(0));
    CTFontRef valid = PlatformFontProvider::createFont(coverage.resolvedFamilyName, Font::PLAIN, 14);
    XCTAssertTrue(valid != nullptr);
    if (valid) CFRelease(valid);
    PlatformFontProvider::clearCache();
    CTFontRef stale = PlatformFontProvider::createFont(coverage.resolvedFamilyName, Font::PLAIN, 14);
    XCTAssertTrue(stale == nullptr);
    if (stale) CFRelease(stale);
    PlatformFontBridgeRequest blobRequest = request.font;
    blobRequest.familyName = coverage.resolvedFamilyName;
    XCTAssertFalse(PlatformFontProvider::blobProvider()(blobRequest).isValid());
    request.font.fontGeneration = PlatformFontProvider::currentGeneration();
    XCTAssertTrue(PlatformFontProvider::coverageProvider()(request).covered);
}


- (void)testConcurrentCoreTextCacheClearKeepsReturnedBytesValid {
    using namespace md;
    PlatformFontBridgeRequest request;
    request.kind = PlatformFontBridgeKind::IOSCoreText;
    request.familyName = "Helvetica"; request.fontStyle = Font::PLAIN; request.fontSize = 14;
    const auto provider = PlatformFontProvider::blobProvider();
    const auto expected = provider(request);
    XCTAssertTrue(expected.isValid());
    if (!expected.isValid()) return;
    std::atomic<size_t> waiting{0};
    std::atomic<bool> start{false}, valid{true};
    std::vector<std::thread> workers;
    for (size_t i = 0; i < 4; ++i) workers.emplace_back([&] {
        @autoreleasepool {
            waiting.fetch_add(1);
            while (!start.load()) std::this_thread::yield();
            for (size_t n = 0; n < 32; ++n) {
                const auto blob = provider(request);
                if (!blob.isValid() || !blob.face || blob.byteSize() != 0) { valid.store(false); continue; }
                TextShaperOptions options; options.fontSize = 14;
                const auto handle = HarfBuzzFontHandle::prepare(PlatformFontBridge::harfBuzzRequest(request), blob);
                const auto shaped = HarfBuzzTextShaper::shapeFontFace("ABC", handle, options, "Latn", {0, 3});
                if (shaped.glyphs.size() != 3 || shaped.advanceX <= 0) valid.store(false);
                std::this_thread::yield();
            }
        }
    });
    while (waiting.load() != 4) std::this_thread::yield();
    start.store(true);
    for (size_t n = 0; n < 32; ++n) {
        PlatformFontProvider::clearCache();
        std::this_thread::yield();
    }
    for (auto& worker : workers) worker.join();
    XCTAssertTrue(valid.load());
    const auto after = provider(request);
    XCTAssertNotEqual(expected.fingerprint, after.fingerprint);
}

@end


@interface MarklineSampleThemeXCTest : XCTestCase
@property (nonatomic, strong) UIWindow *window;
@property (nonatomic, strong) UIViewController *previousRoot;
@property (nonatomic) UIUserInterfaceStyle previousStyle;
@end

@implementation MarklineSampleThemeXCTest
- (void)setUp {
    [super setUp];
    self.continueAfterFailure = NO;
    self.window = UIApplication.sharedApplication.keyWindow;
    XCTAssertNotNil(self.window);
    self.previousRoot = self.window.rootViewController;
    self.previousStyle = self.window.overrideUserInterfaceStyle;
}
- (void)tearDown {
    self.window.rootViewController = self.previousRoot;
    self.window.overrideUserInterfaceStyle = self.previousStyle;
    [super tearDown];
}
- (BOOL)isDark:(UIColor *)color {
    CGFloat r = 0, g = 0, b = 0, a = 0;
    [color getRed:&r green:&g blue:&b alpha:&a];
    return (r + g + b) / 3 < 0.5;
}
- (MarklineParam *)renderedParam:(UIViewController *)controller {
    if ([controller isKindOfClass:MLDetailViewController.class]) {
        MLTableViewCellModel *model = [[controller valueForKey:@"dataSource"] firstObject];
        return model.document.param;
    }
    if ([controller isKindOfClass:MLSearchViewController.class]) return [[controller valueForKey:@"document"] param];
    if ([controller isKindOfClass:MLPerformanceViewController.class]) {
        MarklinePlaybackView *playback = [controller valueForKey:@"marklineView"];
        return [playback.contentView valueForKey:@"param"];
    }
    if ([controller isKindOfClass:NSClassFromString(@"MLChatViewController")]) {
        for (id message in [controller valueForKey:@"messages"]) {
            MarklineDocument *document = [message valueForKey:@"document"];
            if (document) return document.param;
        }
        return nil;
    }
    if ([controller isKindOfClass:NSClassFromString(@"MLBusinessCardViewController")]) {
        return [[controller valueForKey:@"documentView"] valueForKey:@"param"];
    }
    return nil;
}
- (void)waitForTheme:(UIUserInterfaceStyle)style controller:(UIViewController *)controller document:(BOOL)hasDocument {
    [self.window layoutIfNeeded];
    NSPredicate *ready = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        MarklineParam *param = [self renderedParam:controller];
        BOOL dark = style == UIUserInterfaceStyleDark;
        return controller.traitCollection.userInterfaceStyle == style && (!hasDocument ||
            (param && [self isDark:param.backgroundColor] == dark && [self isDark:param.foregroundColor] != dark &&
             param.layoutStyle.tableBackgroundColor == (dark ? 0xff171a21 : 0xffffffff)));
    }];
    [self waitForExpectations:@[[self expectationForPredicate:ready evaluatedWithObject:controller handler:nil]] timeout:45];
}
- (void)testEverySamplePageFollowsDarkLightAndReturnTransitions {
    NSArray *names = @[@"MLViewController", @"samples", @"large-message", @"MLPerformanceViewController", @"MLChatViewController", @"search", @"MLBusinessCardViewController", @"MLTextBenchmarkViewController"];
    for (NSString *name in names) {
        self.window.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
        UIViewController *controller;
        if ([name isEqualToString:@"samples"] || [name isEqualToString:@"large-message"]) {
            MLDetailViewController *detail = [MLDetailViewController new];
            detail.plistName = @"markline_production_gallery.plist";
            detail.combinesSamples = [name isEqualToString:@"large-message"];
            controller = detail;
        } else if ([name isEqualToString:@"search"]) {
            MarklineParam *param = [MarklineParam new];
            param.content = @"# Search theme\n\n| Column | Value |\n| --- | --- |\n| text | **bold** |\n\n```json\n{\"ready\": true}\n```";
            controller = [[MLSearchViewController alloc] initWithParam:param];
        } else {
            controller = [[NSClassFromString(name) alloc] init];
        }
        XCTAssertNotNil(controller);
        [controller loadViewIfNeeded];
        if ([name isEqualToString:@"MLTextBenchmarkViewController"]) [controller setValue:@YES forKey:@"started"];
        UINavigationController *navigation = [[UINavigationController alloc] initWithRootViewController:controller];
        self.window.rootViewController = navigation;
        BOOL hasDocument = ![name isEqualToString:@"MLViewController"] && ![name isEqualToString:@"MLTextBenchmarkViewController"];
        for (NSNumber *mode in @[@(UIUserInterfaceStyleDark), @(UIUserInterfaceStyleLight), @(UIUserInterfaceStyleDark)]) {
            UIUserInterfaceStyle style = (UIUserInterfaceStyle)mode.integerValue;
            self.window.overrideUserInterfaceStyle = style;
            [self waitForTheme:style controller:controller document:hasDocument];
            UIColor *background = [controller.view.backgroundColor resolvedColorWithTraitCollection:controller.traitCollection];
            XCTAssertEqual([self isDark:background], style == UIUserInterfaceStyleDark, @"%@ background", name);
            NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"markline-theme-%@-%@.png", name, style == UIUserInterfaceStyleDark ? @"dark" : @"light"]];
            UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithBounds:self.window.bounds];
            UIImage *image = [renderer imageWithActions:^(UIGraphicsImageRendererContext *context) {
                [self.window drawViewHierarchyInRect:self.window.bounds afterScreenUpdates:YES];
            }];
            [UIImagePNGRepresentation(image) writeToFile:path atomically:YES];
        }
        // A covered page must also receive the current appearance when returning.
        UIViewController *cover = [UIViewController new];
        cover.view.backgroundColor = UIColor.systemBackgroundColor;
        [navigation pushViewController:cover animated:NO];
        self.window.overrideUserInterfaceStyle = UIUserInterfaceStyleLight;
        [navigation popViewControllerAnimated:NO];
        [self waitForTheme:UIUserInterfaceStyleLight controller:controller document:hasDocument];
    }
}
- (void)testLargeMessageReturnsFromAnimatedSearchWithoutCropping {
    for (NSNumber *mode in @[@(UIUserInterfaceStyleLight), @(UIUserInterfaceStyleDark)]) {
        UIUserInterfaceStyle style = (UIUserInterfaceStyle)mode.integerValue;
        self.window.overrideUserInterfaceStyle = style;
        MLDetailViewController *detail = [MLDetailViewController new];
        detail.title = @"大消息测试";
        detail.plistName = @"markline_production_gallery.plist";
        detail.combinesSamples = YES;
        UINavigationController *navigation = [[UINavigationController alloc] initWithRootViewController:detail];
        self.window.rootViewController = navigation;
        [self waitForTheme:style controller:detail document:YES];
        for (NSUInteger cycle = 0; cycle < 2; ++cycle) {
            if (cycle) detail.tableView.contentOffset = CGPointMake(0, 900);
            MLTableViewCell *cell = (MLTableViewCell *)detail.tableView.visibleCells.firstObject;
            MarklineView *body = [cell valueForKey:@"marklineView"];
            XCTAssertNotNil(body);
            const CGPoint offset = detail.tableView.contentOffset;
            [detail performSelector:NSSelectorFromString(@"showSearch")];
            UIViewController *search = navigation.topViewController;
            XCTAssertTrue([search isKindOfClass:MLSearchViewController.class]);
            [self waitForTheme:style controller:search document:YES];
            NSPredicate *settled = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
                return navigation.transitionCoordinator == nil;
            }];
            [self waitForExpectations:@[[self expectationForPredicate:settled evaluatedWithObject:navigation handler:nil]] timeout:10];
            [navigation popViewControllerAnimated:YES];
            [self waitForExpectations:@[[self expectationForPredicate:settled evaluatedWithObject:navigation handler:nil]] timeout:10];
            XCTAssertEqual(navigation.topViewController, detail);
            XCTAssertEqualWithAccuracy(detail.tableView.contentOffset.y, offset.y, 0.5);
            // Check the retained surface before taking a snapshot; do not force a document relayout or scroll.
            XCTAssertEqualWithAccuracy(CGRectGetMinX(body.paintSurface.frame), 0, 0.01);
            XCTAssertEqualWithAccuracy(CGRectGetWidth(body.paintSurface.frame), CGRectGetWidth(body.bounds), 0.5);
            XCTAssertLessThanOrEqual(CGRectGetHeight(body.paintSurface.frame), CGRectGetHeight(detail.tableView.bounds) + 1);
            UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithBounds:self.window.bounds];
            UIImage *image = [renderer imageWithActions:^(UIGraphicsImageRendererContext *context) {
                [self.window drawViewHierarchyInRect:self.window.bounds afterScreenUpdates:YES];
            }];
            NSString *name = [NSString stringWithFormat:@"markline-search-return-%@-%lu.png", style == UIUserInterfaceStyleDark ? @"dark" : @"light", (unsigned long)cycle];
            [UIImagePNGRepresentation(image) writeToFile:[NSTemporaryDirectory() stringByAppendingPathComponent:name] atomically:YES];
        }
    }
}

- (void)testStreamingThemeSwitchPreservesAcceptedSourceAndChunkPosition {
    self.window.overrideUserInterfaceStyle = UIUserInterfaceStyleLight;
    MLPerformanceViewController *controller = [MLPerformanceViewController new];
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:controller];
    [self waitForTheme:UIUserInterfaceStyleLight controller:controller document:YES];
    [controller performSelector:NSSelectorFromString(@"appendNextChunk")];
    NSPredicate *idle = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return ![[object valueForKey:@"awaitingUpdate"] boolValue];
    }];
    [self waitForExpectations:@[[self expectationForPredicate:idle evaluatedWithObject:controller handler:nil]] timeout:20];
    NSString *before = [[controller valueForKey:@"stream"] content];
    NSUInteger index = [[controller valueForKey:@"nextChunkIndex"] unsignedIntegerValue];
    XCTAssertGreaterThan(before.length, 0u);
    self.window.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    [self waitForTheme:UIUserInterfaceStyleDark controller:controller document:YES];
    [self waitForExpectations:@[[self expectationForPredicate:idle evaluatedWithObject:controller handler:nil]] timeout:20];
    XCTAssertEqualObjects([[controller valueForKey:@"stream"] content], before);
    XCTAssertEqual([[controller valueForKey:@"nextChunkIndex"] unsignedIntegerValue], index);
    [controller performSelector:NSSelectorFromString(@"appendNextChunk")];
    [self waitForExpectations:@[[self expectationForPredicate:idle evaluatedWithObject:controller handler:nil]] timeout:20];
    NSString *after = [[controller valueForKey:@"stream"] content];
    XCTAssertTrue([after hasPrefix:before]);
    XCTAssertGreaterThan(after.length, before.length);
    [self waitForTheme:UIUserInterfaceStyleDark controller:controller document:YES];
}
- (void)testChatThemeSwitchContinuesTheSameAnswer {
    self.window.overrideUserInterfaceStyle = UIUserInterfaceStyleLight;
    UIViewController *controller = [[NSClassFromString(@"MLChatViewController") alloc] init];
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:controller];
    [self waitForTheme:UIUserInterfaceStyleLight controller:controller document:YES];
    [controller performSelector:NSSelectorFromString(@"sendQuestion")];
    id message = [controller valueForKey:@"active"];
    XCTAssertNotNil(message);
    [[controller valueForKey:@"timer"] invalidate];
    [controller setValue:nil forKey:@"timer"];
    NSPredicate *idle = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return ![[object valueForKey:@"awaiting"] boolValue] && [[object valueForKey:@"source"] length] > 0;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:idle evaluatedWithObject:message handler:nil]] timeout:20];
    NSString *before = [message valueForKey:@"source"];
    NSUInteger index = [[message valueForKey:@"nextChunk"] unsignedIntegerValue];
    self.window.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    [self.window layoutIfNeeded];
    [self waitForExpectations:@[[self expectationForPredicate:idle evaluatedWithObject:message handler:nil]] timeout:20];
    XCTAssertEqual([controller valueForKey:@"active"], message);
    XCTAssertEqualObjects([message valueForKey:@"source"], before);
    XCTAssertEqualObjects([[message valueForKey:@"stream"] content], before);
    XCTAssertEqual([[message valueForKey:@"nextChunk"] unsignedIntegerValue], index);
    [controller performSelector:NSSelectorFromString(@"pump")];
    [self waitForExpectations:@[[self expectationForPredicate:idle evaluatedWithObject:message handler:nil]] timeout:20];
    NSString *after = [message valueForKey:@"source"];
    XCTAssertTrue([after hasPrefix:before]);
    XCTAssertGreaterThan(after.length, before.length);
    MarklineDocument *document = [message valueForKey:@"document"];
    XCTAssertTrue([self isDark:document.param.backgroundColor]);
    [controller performSelector:NSSelectorFromString(@"stopAnswer")];
}
@end

@interface MarklineFontPrewarmXCTest : XCTestCase
@end

@implementation MarklineFontPrewarmXCTest

- (void)testFontPrewarmLoadsSharedFontsWithoutShapingMeasuredContent {
    md::PlatformFontProvider::clearCache();
    auto runtime = md::PlatformFontProvider::sharedFallbackRuntime();
    const auto shapingBefore = runtime->stats();
    MarklineParam *param = [MarklineParam new];
    param.fontName = @"PingFangSC";
    param.fontSize = 14;
    param.content = @"Aa中文あ한😀";
    XCTestExpectation *first = [self expectationWithDescription:@"font prewarm"];
    [MarklineEngine prewarmFontsWithParam:param completion:^(BOOL ready) {
        XCTAssertTrue(NSThread.isMainThread);
        XCTAssertTrue(ready);
        [first fulfill];
    }];
    param.content = @""; // The asynchronous operation must own its input snapshot.
    [self waitForExpectations:@[first] timeout:15];
    const auto loaded = md::PlatformFontProvider::cacheStats();
#if DEBUG
    XCTAssertGreaterThan(loaded.loads, static_cast<size_t>(0));
#endif
    const auto shapingAfter = runtime->stats();
    XCTAssertEqual(shapingBefore.shapingHits, shapingAfter.shapingHits);
    XCTAssertEqual(shapingBefore.shapingMisses, shapingAfter.shapingMisses);
    md::PlatformFontBridgeRequest plain;
    plain.kind = md::PlatformFontBridgeKind::IOSCoreText;
    plain.familyName = "PingFangSC";
    plain.fontSize = 14;
    plain.fontStyle = md::Font::PLAIN;
    plain.fontGeneration = md::PlatformFontProvider::currentGeneration();
    XCTAssertTrue(md::PlatformFontProvider::blobProvider()(plain).isValid());
    XCTAssertEqual(loaded.loads, md::PlatformFontProvider::cacheStats().loads);
    param.content = @"Aa中文あ한😀";
    param.maxWidth = 320;
    const auto beforeBuild = md::PlatformFontProvider::cacheStats();
    XCTAssertNotNil([MarklineEngine buildDocumentWithParam:param]);
#if DEBUG
    // A small additional Latin face is allowed; multi-MB CJK faces must be reused.
    XCTAssertLessThan(md::PlatformFontProvider::cacheStats().loadedBytes - beforeBuild.loadedBytes, static_cast<size_t>(1024 * 1024));
#endif
    const auto afterBuild = md::PlatformFontProvider::cacheStats();
    XCTestExpectation *second = [self expectationWithDescription:@"reused font data"];
    [MarklineEngine prewarmFontsWithParam:param completion:^(BOOL ready) {
        XCTAssertTrue(ready);
        [second fulfill];
    }];
    [self waitForExpectations:@[second] timeout:15];
    XCTAssertEqual(afterBuild.loads, md::PlatformFontProvider::cacheStats().loads);
}

- (void)testFontPrewarmEmptySampleCompletesOnMainWithoutLoadingFonts {
    md::PlatformFontProvider::clearCache();
    MarklineParam *param = [MarklineParam new];
    param.content = @"";
    const auto before = md::PlatformFontProvider::cacheStats();
    XCTestExpectation *done = [self expectationWithDescription:@"empty font prewarm"];
    [MarklineEngine prewarmFontsWithParam:param completion:^(BOOL ready) {
        XCTAssertTrue(NSThread.isMainThread);
        XCTAssertFalse(ready);
        [done fulfill];
    }];
    [self waitForExpectations:@[done] timeout:15];
    XCTAssertEqual(before.loads, md::PlatformFontProvider::cacheStats().loads);
}

@end


@interface MarklineBackgroundCompositingXCTest : XCTestCase
@end

@implementation MarklineBackgroundCompositingXCTest

- (NSData *)pixelsForView:(MarklineView *)view controller:(UIViewController *)controller {
    [view setNeedsLayout];
    [view layoutIfNeeded];
    [view.paintSurface.layer displayIfNeeded];
    const size_t width = 160, height = 80;
    NSMutableData *pixels = [NSMutableData dataWithLength:width * height * 4];
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(pixels.mutableBytes, width, height, 8, width * 4, space,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGContextTranslateCTM(context, 0, height);
    CGContextScaleCTM(context, 1, -1);
    [controller.view.layer renderInContext:context];
    CGContextRelease(context);
    CGColorSpaceRelease(space);
    return pixels;
}

- (MarklineDocument *)documentWithText:(NSString *)text background:(UIColor *)background {
    MarklineParam *param = [MarklineParam new];
    param.content = text;
    param.fontName = @"PingFangSC";
    param.fontSize = 24;
    param.maxWidth = 160;
    param.foregroundColor = UIColor.whiteColor;
    param.backgroundColor = background;
    return [MarklineEngine buildDocumentWithParam:param];
}

- (void)testBackgroundIsCompositedOnceOverTheHost {
    NSArray<UIColor *> *backgrounds = @[UIColor.whiteColor, UIColor.blackColor, UIColor.clearColor,
        [UIColor colorWithRed:1 green:0 blue:0 alpha:0.25]];
    const int expected[][3] = {{255,255,255}, {0,0,0}, {0,0,255}, {64,0,191}};
    for (NSUInteger index = 0; index < backgrounds.count; ++index) {
        UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0,0,160,80)];
        UIViewController *controller = [UIViewController new];
        window.rootViewController = controller;
        controller.view.backgroundColor = UIColor.blueColor;
        MarklineView *view = [[MarklineView alloc] initWithDocument:[self documentWithText:@"Text" background:backgrounds[index]]];
        view.frame = window.bounds;
        [controller.view addSubview:view];
        window.hidden = NO;
        @try {
            NSData *pixels = [self pixelsForView:view controller:controller];
            const uint8_t *pixel = (const uint8_t *)pixels.bytes + (60 * 160 + 150) * 4;
            for (size_t channel = 0; channel < 3; ++channel)
                XCTAssertEqualWithAccuracy(pixel[channel], expected[index][channel], 2, @"background case %lu", (unsigned long)index);
        } @finally { window.hidden = YES; }
    }
}

- (void)testRebindingShorterTextClearsPreviousTransparentPaint {
    UIColor *background = [UIColor colorWithRed:1 green:0 blue:0 alpha:0.25];
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0,0,160,80)];
    UIViewController *controller = [UIViewController new];
    window.rootViewController = controller;
    controller.view.backgroundColor = UIColor.blueColor;
    MarklineView *view = [[MarklineView alloc] initWithDocument:[self documentWithText:@"MMMMMMMM" background:background]];
    view.frame = window.bounds;
    [controller.view addSubview:view];
    window.hidden = NO;
    @try {
        NSData *longText = [self pixelsForView:view controller:controller];
        MarklineDocument *shortDocument = [self documentWithText:@"I" background:background];
        XCTAssertTrue([view bindDocument:shortDocument]);
        view.frame = window.bounds;
        NSData *rebound = [self pixelsForView:view controller:controller];
        XCTAssertNotEqualObjects(longText, rebound);
        [view removeFromSuperview];
        MarklineView *fresh = [[MarklineView alloc] initWithDocument:shortDocument];
        fresh.frame = window.bounds;
        [controller.view addSubview:fresh];
        NSData *expected = [self pixelsForView:fresh controller:controller];
        XCTAssertEqualObjects(rebound, expected);
    } @finally { window.hidden = YES; }
}

@end

// The opt-in probe counts work at its execution site, independently of delivery.
#import "MLLargeMessageProfileViewController.h"
@interface MLLargeMessageProfileViewController (LayoutProbeTest)
- (void)startRun;
- (void)sendNext;
- (void)releaseRun;
@end
@interface MarklineLargeMessageProfileXCTest : XCTestCase
@end
@implementation MarklineLargeMessageProfileXCTest
- (void)testScopedWorkCaptureCountsActualBuildAndRestoresOuterScope {
#if MARKLINE_STREAM_PROFILING_ENABLED
    MarklineParam *param = [MarklineParam new];
    param.content = @"# Heading\n\nHello **world** 😀.\n";
    param.maxWidth = 320;
    md::diagnostics::StreamWorkMetrics outer, inner;
    {
        md::diagnostics::StreamWorkCapture capture(&outer);
        XCTAssertNotNil([MarklineEngine buildDocumentWithParam:param]);
        {
            md::diagnostics::StreamWorkCapture nested(&inner);
            XCTAssertNotNil([MarklineEngine buildDocumentWithParam:param]);
        }
        XCTAssertNotNil([MarklineEngine buildDocumentWithParam:param]);
    }
    for (int stage = 0; stage < 3; ++stage) {
        XCTAssertEqual(outer.stages[stage].count, uint64_t(2));
        XCTAssertEqual(inner.stages[stage].count, uint64_t(1));
        XCTAssertGreaterThan(outer.stages[stage].nanoseconds, uint64_t(0));
    }
    XCTAssertNotNil([MarklineEngine buildDocumentWithParam:param]);
    XCTAssertEqual(outer.stages[0].count, uint64_t(2));
#endif
}
- (void)testCoalescedCallbacksAreSeparateFromExecutedBuilds {
#if MARKLINE_STREAM_PROFILING_ENABLED
    MarklineParam *param = [MarklineParam new]; param.maxWidth = 320;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
    NSMutableDictionary<NSString *, NSNumber *> *totals = [NSMutableDictionary dictionary];
    [stream ml_setBuildObserver:^(uint64_t revision, NSDictionary<NSString *,NSNumber *> *work) {
        dispatch_async(dispatch_get_main_queue(), ^{
            for (NSString *key in work) totals[key] = @([totals[key] doubleValue] + work[key].doubleValue);
        });
    }];
    XCTestExpectation *callbacks = [self expectationWithDescription:@"Every submission completes, including stale ones"];
    callbacks.expectedFulfillmentCount = 51;
    __block MarklineDocument *finalDocument = nil;
    NSMutableString *source = [NSMutableString string];
    for (NSUInteger i = 0; i < 50; ++i) {
        NSString *chunk = [NSString stringWithFormat:@"Paragraph %lu with **bold** and emoji 😀.\n\n", (unsigned long)i];
        [source appendString:chunk];
        [stream appendChunk:chunk completion:^(MarklineStreamUpdate *update) {
            XCTAssertTrue(NSThread.isMainThread);
            [callbacks fulfill];
        }];
    }
    [stream finishWithCompletion:^(MarklineStreamUpdate *update) {
        XCTAssertTrue(update.isPublished);
        finalDocument = update.document;
        [callbacks fulfill];
    }];
    [self waitForExpectations:@[callbacks] timeout:30];
    XCTAssertGreaterThan([totals[@"buildCount"] integerValue], 0);
    XCTAssertLessThan([totals[@"buildCount"] integerValue], 51);
    XCTAssertGreaterThan([totals[@"parseCount"] integerValue], 0);
    XCTAssertGreaterThan([totals[@"layoutCount"] integerValue], 0);
    XCTAssertGreaterThan([totals[@"publishCount"] integerValue], 0);
    XCTAssertLessThanOrEqual([totals[@"layoutCount"] integerValue], [totals[@"buildCount"] integerValue]);
    param.content = source;
    XCTAssertEqualObjects(finalDocument.rawContent, [MarklineEngine buildDocumentWithParam:param].rawContent);
#endif
}
- (void)testDedicatedInputKeepsCodeAndRemovesImageAndFormulaSyntax {
    NSURL *url = [NSBundle.mainBundle URLForResource:@"markline_large_message_profile" withExtension:@"md"];
    NSString *source = [NSString stringWithContentsOfURL:url encoding:NSUTF8StringEncoding error:nil];
    XCTAssertGreaterThan(source.length, 10000u);
    XCTAssertFalse([source containsString:@"!["]);
    XCTAssertFalse([source containsString:@"$$"]);
    XCTAssertFalse([source containsString:@"<img"]);
    XCTAssertTrue([source containsString:@"```cpp"]);
    XCTAssertTrue([source containsString:@"| Feature | Engine Layer | Sample Expectation |"]);
    MLViewController *menu = [MLViewController new];
    UINavigationController *navigation = [[UINavigationController alloc] initWithRootViewController:menu];
    [menu loadViewIfNeeded];
    [menu tableView:menu.tableView didSelectRowAtIndexPath:[NSIndexPath indexPathForRow:7 inSection:0]];
    XCTAssertEqualObjects(NSStringFromClass(navigation.topViewController.class), @"MLLargeMessageProfileViewController");
}
- (void)testPaintObserverIncludesDescendantsAndExcludesUnrelatedHosts {
#if MARKLINE_STREAM_PROFILING_ENABLED
    UIView *host = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 32, 32)];
    UIView *child = [[UIView alloc] initWithFrame:host.bounds]; [host addSubview:child];
    UIView *unrelated = [[UIView alloc] initWithFrame:host.bounds];
    __block NSUInteger mainCount = 0, childCount = 0;
    md::diagnostics::setSamplePaintObserver(host, ^(bool mainHost, double milliseconds) {
        if (mainHost) ++mainCount; else ++childCount;
        XCTAssertGreaterThanOrEqual(milliseconds, 0.0);
    });
    UIGraphicsBeginImageContextWithOptions(host.bounds.size, NO, 1);
    md::Graphics2D_iOS graphics;
    graphics.setContext(UIGraphicsGetCurrentContext());
    graphics.setColor(std::make_shared<md::Color_iOS>(UIColor.blackColor.CGColor));
    auto plan = std::make_shared<md::RenderPlan>(); plan->usesRenderTree = true;
    for (UIView *view in @[host, child, unrelated]) {
        graphics.parentView = view;
        XCTAssertTrue(graphics.paint(plan).publishable);
    }
    md::diagnostics::setSamplePaintObserver(host, nil);
    graphics.parentView = host; graphics.paint(plan);
    UIGraphicsEndImageContext();
    XCTAssertEqual(mainCount, 1u); XCTAssertEqual(childCount, 1u);
#endif
}
- (void)testUniformInputSchedulePreservesClustersAndSpansPlayback {
    MLLargeMessageProfileViewController *controller = [MLLargeMessageProfileViewController new];
    [controller loadViewIfNeeded]; controller.view.frame = CGRectMake(0, 0, 420, 800);
    NSString *source = [@"中文 **bold** 👨‍👩‍👧‍👦 é 🇨🇳 " stringByPaddingToLength:2000 withString:@"中文 **bold** 👨‍👩‍👧‍👦 é 🇨🇳 " startingAtIndex:0];
    [controller setValue:source forKey:@"source"];
    [controller startRun];
    [[controller valueForKey:@"inputTimer"] invalidate];
    NSArray<NSString *> *chunks = [controller valueForKey:@"chunks"];
    XCTAssertEqualObjects([chunks componentsJoinedByString:@""], source);
    XCTAssertGreaterThan(chunks.count, 1u);
    XCTAssertEqualWithAccuracy([[controller valueForKey:@"inputInterval"] doubleValue] * (chunks.count - 1), 36.1, 0.001);
    XCTAssertEqualWithAccuracy([[controller valueForKey:@"buildWidth"] doubleValue], 360, 0.001);
    NSUInteger offset = 0;
    for (NSString *chunk in chunks) {
        offset += chunk.length;
        if (offset < source.length) XCTAssertEqual([source rangeOfComposedCharacterSequenceAtIndex:offset].location, offset);
    }
    [controller releaseRun];
}
- (void)testManualStreamResolvesViewportBeforeConstructingSession {
#if MARKLINE_STREAM_PROFILING_ENABLED
    MLLargeMessageProfileViewController *controller = [MLLargeMessageProfileViewController new];
    [controller loadViewIfNeeded];
    controller.view.frame = CGRectMake(0, 0, 320, 640);
    [controller setValue:@"# Heading\n\nA paragraph with **bold text**, emoji 😀 and ordinary wrapping content.\n" forKey:@"source"];
    XCTAssertNil([controller valueForKey:@"stream"]);
    [controller startRun];
    XCTAssertEqualWithAccuracy([[controller valueForKey:@"buildWidth"] doubleValue], 288, 0.1);
    NSTimer *timer = [controller valueForKey:@"inputTimer"]; [timer invalidate];
    NSArray *chunks = [controller valueForKey:@"chunks"];
    for (NSUInteger i = 0; i <= chunks.count; ++i) [controller sendNext];
    NSPredicate *done = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [[object valueForKey:@"finalCallbackTime"] doubleValue] > 0;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:done evaluatedWithObject:controller handler:nil]] timeout:15];
    UIView *body = [controller valueForKey:@"body"];
    XCTAssertNotNil(body);
    XCTAssertEqualWithAccuracy(body.bounds.size.width, 288, 0.1);
    XCTAssertGreaterThan(body.bounds.size.height, 0);
    MarklineParam *param = [body valueForKey:@"param"];
    XCTAssertEqualWithAccuracy(param.maxWidth, 288, 0.1);
    [controller releaseRun];
#endif
}
- (void)testSlowPlaybackUsesConfiguredInputCadenceAndWaitsForReveal {
#if MARKLINE_STREAM_PROFILING_ENABLED
    MLLargeMessageProfileViewController *controller = [MLLargeMessageProfileViewController new];
    [controller loadViewIfNeeded]; controller.view.frame = CGRectMake(0, 0, 320, 640);
    [controller setValue:@"A paragraph with enough **formatted text** to remain hidden while playback advances.\n" forKey:@"source"];
    [controller startRun];
    NSTimer *timer = [controller valueForKey:@"inputTimer"];
    XCTAssertNotNil(timer);
    XCTAssertLessThanOrEqual(timer.fireDate.timeIntervalSinceNow, 0.1);
    NSArray *planned = [controller valueForKey:@"chunks"];
    XCTAssertEqualWithAccuracy([[controller valueForKey:@"inputInterval"] doubleValue] * (planned.count - 1), 38 * 0.95, 0.001);
    [timer invalidate];
    NSArray *chunks = [controller valueForKey:@"chunks"];
    for (NSUInteger i = 0; i <= chunks.count; ++i) [controller sendNext];
    NSPredicate *received = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return [[object valueForKey:@"finalCallbackTime"] doubleValue] > 0;
    }];
    [self waitForExpectations:@[[self expectationForPredicate:received evaluatedWithObject:controller handler:nil]] timeout:15];
    MarklinePlaybackView *playback = [controller valueForKey:@"playback"];
    XCTAssertTrue(playback.playbackEnabled);
    XCTAssertGreaterThan(playback.playbackRate, 0.0);
    XCTAssertEqualWithAccuracy(playback.playbackRate * 38, [[controller valueForKey:@"playbackTotalUnits"] doubleValue], 0.001);
    XCTAssertTrue([[controller valueForKey:@"running"] boolValue]);
    XCTAssertEqual([[controller valueForKey:@"playbackCompleteTime"] doubleValue], 0.0);
    [controller releaseRun];
#endif
}
- (void)testStartButtonDoesNotDependOnDetailedProfiling {
    MLLargeMessageProfileViewController *controller = [MLLargeMessageProfileViewController new];
    [controller loadViewIfNeeded]; controller.view.frame = CGRectMake(0, 0, 320, 640);
    XCTAssertTrue(controller.navigationItem.rightBarButtonItems.firstObject.enabled);
    [controller setValue:@"An ordinary paragraph.\n" forKey:@"source"];
    [controller startRun];
    XCTAssertNotNil([controller valueForKey:@"stream"]);
    XCTAssertTrue([[controller valueForKey:@"running"] boolValue]);
    XCTAssertNotNil([controller valueForKey:@"inputTimer"]);
    [controller releaseRun];
}
- (void)testPlaybackLifecycleSeparatesAcceptedInstalledAndDiscardedRevisions {
#if MARKLINE_STREAM_PROFILING_ENABLED
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 320, 200)];
    view.playbackEnabled = YES;
    NSMutableArray<NSNumber *> *installed = [NSMutableArray array];
    NSMutableArray<NSNumber *> *discarded = [NSMutableArray array];
    [view ml_setLifecycleObserver:^(MLPlaybackDiagnosticEvent event, uint64_t revision) {
        if (event == MLPlaybackDiagnosticInstalled) [installed addObject:@(revision)];
        if (event == MLPlaybackDiagnosticDiscarded) [discarded addObject:@(revision)];
    }];
    for (NSUInteger revision = 1; revision <= 3; ++revision) {
        NSString *source = [@"A long initial paragraph for progressive playback." stringByPaddingToLength:60 + revision * 12 withString:@" more text" startingAtIndex:0];
        MarklineParam *param = [MarklineParam new]; param.maxWidth = 320; param.content = source;
        XCTAssertTrue([view applyStreamUpdate:playbackUpdate([MarklineEngine buildDocumentWithParam:param], revision, revision == 3) replacingContent:NO]);
    }
    XCTAssertEqualObjects(installed, (@[@1]));
    XCTAssertEqualObjects(discarded, (@[@2]));
    [view showAll];
    XCTAssertEqualObjects(installed, (@[@1, @3]));
    XCTAssertTrue(view.isPlaybackComplete);
    [view releaseContent];
#endif
}
- (void)testDefaultPlaybackBufferedStreamFinishesAndCancelsWhileDemandIsBlocked {
    for (NSNumber *cancel in @[@NO, @YES]) {
        MarklineParam *param = [MarklineParam new]; param.maxWidth = 320;
        MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
        [stream setBuildDemand:NO];
        XCTestExpectation *first = [self expectationWithDescription:@"first bypasses demand"];
        [stream appendChunk:@"First paragraph.\n\n" completion:^(MarklineStreamUpdate *u) { XCTAssertTrue(u.isPublished); [first fulfill]; }];
        [self waitForExpectations:@[first] timeout:10];
        XCTestExpectation *pending = [self expectationWithDescription:@"all pending callbacks exactly once"];
        pending.expectedFulfillmentCount = 3;
        pending.assertForOverFulfill = YES;
        __block NSUInteger published = 0;
        for (NSUInteger i = 0; i < 3; ++i) [stream appendChunk:@"Tail **bold**.\n\n" completion:^(MarklineStreamUpdate *u) {
            if (u.isPublished) ++published;
            else XCTAssertEqual(u.status, MarklineStreamRenderStatusStale);
            [pending fulfill];
        }];
        XCTestExpectation *settled = [self expectationWithDescription:@"demand remains blocked"];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 150 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [settled fulfill]; });
        [self waitForExpectations:@[settled] timeout:3];
        XCTAssertEqual(published, 0u);
        if (cancel.boolValue) [stream cancel];
        else {
            XCTestExpectation *final = [self expectationWithDescription:@"finish bypasses demand"];
            [stream finishWithCompletion:^(MarklineStreamUpdate *u) {
                XCTAssertTrue(u.isPublished); XCTAssertTrue(u.isFinal);
                param.content = stream.content;
                MarklineDocument *full = [MarklineEngine buildDocumentWithParam:param];
                XCTAssertEqualObjects(u.document.rawContent, full.rawContent);
                XCTAssertEqualWithAccuracy(u.document.height, full.height, 0.01);
                [final fulfill];
            }];
            [self waitForExpectations:@[final] timeout:10];
        }
        [self waitForExpectations:@[pending] timeout:10];
    }
}

- (void)testCoalescedStreamRetainsLatestContentAndEveryCallback {
    MarklineParam *param = [MarklineParam new]; param.maxWidth = 320;
    MarklineStream *stream = [[MarklineStream alloc] initWithParam:param renderObjectReuseEnabled:YES schedulingPolicy:MarklineStreamSchedulingPolicyCoalesced];
    XCTestExpectation *done = [self expectationWithDescription:@"all coalesced requests complete"];
    done.expectedFulfillmentCount = 101;
    done.assertForOverFulfill = YES;
    NSMutableSet<NSNumber *> *revisions = [NSMutableSet set];
    for (NSUInteger i = 0; i < 100; ++i) [stream appendChunk:@"中文 **bold** 😀\n\n" completion:^(MarklineStreamUpdate *u) {
        XCTAssertFalse([revisions containsObject:@(u.revision)]);
        [revisions addObject:@(u.revision)]; [done fulfill];
    }];
    [stream finishWithCompletion:^(MarklineStreamUpdate *u) {
        XCTAssertTrue(u.isPublished); XCTAssertEqual(u.revision, uint64_t(101));
        param.content = stream.content;
        MarklineDocument *full = [MarklineEngine buildDocumentWithParam:param];
        XCTAssertEqualObjects(u.document.rawContent, full.rawContent);
        XCTAssertEqualWithAccuracy(u.document.height, full.height, 0.01);
        [done fulfill];
    }];
    [self waitForExpectations:@[done] timeout:20];
}

- (void)testPlaybackBuildDemandTracksPauseVisibilityAndDetachment {
    UIWindow *previous = nil;
    for (UIWindow *window in UIApplication.sharedApplication.windows) if (window.isKeyWindow) previous = window;
    UIWindow *window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 320, 480)];
    window.rootViewController = [UIViewController new];
    [window makeKeyAndVisible];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 320, 200)];
    view.playbackEnabled = YES;
    NSMutableArray<NSNumber *> *demands = [NSMutableArray array];
    view.buildDemandHandler = ^(BOOL needed) { [demands addObject:@(needed)]; };
    XCTAssertEqualObjects(demands.lastObject, @NO);
    [window.rootViewController.view addSubview:view];
    XCTAssertEqualObjects(demands.lastObject, @YES);
    view.playbackPaused = YES; XCTAssertEqualObjects(demands.lastObject, @NO);
    view.playbackPaused = NO; XCTAssertEqualObjects(demands.lastObject, @YES);
    view.hidden = YES; XCTAssertEqualObjects(demands.lastObject, @NO);
    view.hidden = NO; XCTAssertEqualObjects(demands.lastObject, @YES);
    [view removeFromSuperview]; XCTAssertEqualObjects(demands.lastObject, @NO);
    view.playbackEnabled = NO; XCTAssertEqualObjects(demands.lastObject, @YES);
    window.hidden = YES;
    [previous makeKeyWindow];
}

@end

@interface MLPlaybackVisualDelegateProbe : NSObject <MarklinePlaybackViewDelegate>
@property (nonatomic) NSUInteger changes;
@property (nonatomic) NSUInteger completions;
@end
@implementation MLPlaybackVisualDelegateProbe
- (void)playbackViewDidChangePresentation:(MarklinePlaybackView *)view { ++self.changes; }
- (void)playbackViewDidComplete:(MarklinePlaybackView *)view { ++self.completions; }
@end

@interface MarklinePlaybackVisualEffectsXCTest : XCTestCase
@end
@implementation MarklinePlaybackVisualEffectsXCTest
- (void)testLoadingIsOptionalAndFinalPresentationHidesIt {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"hello 😀")];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)];
    view.playbackEnabled = YES;
    MLPlaybackVisualDelegateProbe *probe = [MLPlaybackVisualDelegateProbe new]; view.delegate = probe;
    [view applyStreamUpdate:playbackUpdate(document, 1) replacingContent:NO];
    XCTAssertFalse(view.loadingIndicatorVisible);
    view.loadingIndicatorEnabled = YES;
    XCTAssertFalse(view.loadingIndicatorVisible); // Already has content to reveal.
    XCTAssertTrue(CGRectIsNull(view.loadingIndicatorRect));
    [view showAll];
    XCTAssertTrue(view.loadingIndicatorVisible);
    XCTAssertFalse(CGRectIsNull(view.loadingIndicatorRect));
    XCTAssertEqual(document.document->getSourceContent(), std::string("hello 😀"));
    [view applyStreamUpdate:playbackUpdate(document, 2, YES) replacingContent:NO];
    [view showAll];
    XCTAssertFalse(view.loadingIndicatorVisible);
    XCTAssertTrue(CGRectIsNull(view.loadingIndicatorRect));
    XCTAssertTrue(probe.changes > 0); XCTAssertEqual(probe.completions, NSUInteger(1));
    [view releaseContent]; XCTAssertFalse(view.loadingIndicatorVisible);
}
- (void)testLoadingOnlyAppearsWhenRevealBufferIsEmpty {
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)];
    view.playbackEnabled = YES; view.playbackRate = 10000;
    view.loadingIndicatorEnabled = YES; view.textFadeEnabled = YES;
    MLPlaybackVisualDelegateProbe *probe = [MLPlaybackVisualDelegateProbe new]; view.delegate = probe;
    XCTAssertFalse(view.loadingIndicatorVisible);
    MarklineDocument *first = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"A")];
    MarklineDocument *second = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"AB")];
    MarklineDocument *third = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"ABC")];
    [view applyStreamUpdate:playbackUpdate(first, 1) replacingContent:NO];
    XCTAssertFalse(view.isPlaying); XCTAssertFalse(view.isFading); XCTAssertTrue(view.loadingIndicatorVisible);
    [view advancePlayback:0.15];
    XCTAssertFalse(view.isPlaying); XCTAssertFalse(view.isFading);
    XCTAssertTrue(view.loadingIndicatorVisible); // Fading is not buffered content.
    const NSUInteger changes = probe.changes;
    view.playbackPaused = YES;
    XCTAssertFalse(view.loadingIndicatorVisible); XCTAssertTrue(CGRectIsNull(view.loadingIndicatorRect));
    view.playbackPaused = NO;
    XCTAssertTrue(view.loadingIndicatorVisible); XCTAssertTrue(probe.changes > changes);
    [view applyStreamUpdate:playbackUpdate(second, 2) replacingContent:NO];
    XCTAssertTrue(view.isPlaying); XCTAssertFalse(view.loadingIndicatorVisible);
    [view applyStreamUpdate:playbackUpdate(third, 3) replacingContent:NO];
    XCTAssertFalse(view.loadingIndicatorVisible); // Pending publication can still be played.
    [view advancePlayback:0.15]; [view advancePlayback:0.15];
    XCTAssertFalse(view.isPlaying); XCTAssertTrue(view.loadingIndicatorVisible);
    [view applyStreamUpdate:playbackUpdate(third, 4, YES) replacingContent:NO];
    XCTAssertTrue(view.isFading); XCTAssertFalse(view.loadingIndicatorVisible);
    [view releaseContent]; XCTAssertFalse(view.loadingIndicatorVisible);
}
- (void)testVisualGeometryIsOptInAndUsesShapedUnits {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"A👨‍👩‍👧‍👦é العربية")];
    const auto ordinary = document.document->playbackFrame(INFINITY, -1, false);
    XCTAssertTrue(ordinary.visualUnits.empty());
    const auto visual = document.document->playbackFrame(INFINITY, -1, false, -1);
    XCTAssertTrue(visual.hasTrailingCaret); XCTAssertTrue(visual.visualUnits.size() > 0);
    for (const auto& unit : visual.visualUnits) {
        XCTAssertTrue(unit.sourceEnd >= unit.sourceStart);
        XCTAssertTrue(unit.rect.width >= 0 && unit.rect.height > 0);
        XCTAssertFalse(unit.attachment);
    }
    const auto empty = document.document->playbackFrame(0, -1, false, -1);
    XCTAssertFalse(empty.hasTrailingCaret); XCTAssertTrue(empty.visualUnits.empty());
}
- (void)testFadeSettlesAfterRevealAndShowAllCancelsIt {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"AB")];
    MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 100)];
    view.playbackEnabled = YES; view.textFadeEnabled = YES; view.playbackRate = 100;
    MLPlaybackVisualDelegateProbe *probe = [MLPlaybackVisualDelegateProbe new]; view.delegate = probe;
    [view applyStreamUpdate:playbackUpdate(document, 1, YES) replacingContent:YES];
    [view advancePlayback:0.1];
    XCTAssertFalse(view.isPlaying); XCTAssertTrue(view.isFading);
    XCTAssertFalse(view.isPlaybackComplete); XCTAssertEqual(probe.completions, NSUInteger(0));
    [view advancePlayback:0.1]; XCTAssertTrue(view.isFading);
    [view advancePlayback:0.21];
    XCTAssertFalse(view.isFading); XCTAssertTrue(view.isPlaybackComplete);
    XCTAssertEqual(probe.completions, NSUInteger(1));
    [view advancePlayback:0.1]; XCTAssertEqual(probe.completions, NSUInteger(1));
    [view applyStreamUpdate:playbackUpdate(document, 2, YES) replacingContent:YES];
    [view advancePlayback:0.1]; XCTAssertTrue(view.isFading);
    [view showAll]; XCTAssertFalse(view.isFading); XCTAssertTrue(view.isPlaybackComplete);
    XCTAssertEqual(probe.completions, NSUInteger(2));
    [view releaseContent];
}

- (void)testExplicitTrailingBreakMovesCaretToNextLine {
    MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, @"AB<br>")];
    const auto frame = document.document->playbackFrame(INFINITY, -1, false);
    XCTAssertTrue(frame.hasTrailingCaret);
    XCTAssertEqualWithAccuracy(frame.trailingCaret.x, 0, 0.01);
    XCTAssertTrue(frame.trailingCaret.y > 0);
}
- (void)testGlyphFadeChangesPixelsAndRestoresImmediateOutput {
    for (NSString *source in @[@"AB😀", @"```cpp\nint value = 1;\n```", @"| A | B |\n|---|---|\n| x | y |"] ) {
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:instanceStyleParam(nil, source)];
        MarklinePlaybackView *view = [[MarklinePlaybackView alloc] initWithFrame:CGRectMake(0, 0, 200, 300)];
        view.playbackEnabled = YES; view.textFadeEnabled = YES; view.playbackRate = 10000;
        [view applyStreamUpdate:playbackUpdate(document, 1, YES) replacingContent:YES];
        [view layoutIfNeeded]; [view advancePlayback:0.15]; [view layoutIfNeeded];
        NSData *first = UIImagePNGRepresentation(codeHostImage(view));
        [view advancePlayback:0.15];
        NSData *middle = UIImagePNGRepresentation(codeHostImage(view));
        XCTAssertNotEqualObjects(first, middle, @"%@", source);
        [view advancePlayback:0.16];
        NSData *settled = UIImagePNGRepresentation(codeHostImage(view));
        [view showAll];
        XCTAssertEqualObjects(settled, UIImagePNGRepresentation(codeHostImage(view)), @"%@", source);
        [view releaseContent];
    }
}

@end

@interface MarklineMathOptionXCTest : XCTestCase
@end
@implementation MarklineMathOptionXCTest
- (void)testDefaultPreservesMarkdownEscapesAndOptInSurvivesCopies {
    MarklineParam *param = [MarklineParam new];
    param.maxWidth = 360;
    param.content = @"\\[literal\\] and \\(x_1\\)";
    XCTAssertFalse(param.enableMath);
    MarklineDocument *ordinary = [MarklineEngine buildDocumentWithParam:param];
    XCTAssertNotNil(ordinary);
    XCTAssertEqualObjects(ordinary.rawContent, @"[literal] and (x_1)");
    param.enableMath = YES;
    MarklineParam *copy = [param copy];
    XCTAssertTrue(copy.enableMath);
    param.enableMath = NO;
    MarklineDocument *math = [MarklineEngine buildDocumentWithParam:copy];
    XCTAssertNotNil(math);
    XCTAssertEqualObjects(math.rawContent, @"literal and x_1");
}
- (void)testStreamCapturesExplicitMathChoice {
    for (NSNumber *enabled in @[@NO, @YES]) {
        MarklineParam *param = [MarklineParam new];
        param.maxWidth = 360; param.enableMath = enabled.boolValue;
        MarklineStream *stream = [[MarklineStream alloc] initWithParam:param];
        param.enableMath = !enabled.boolValue;
        XCTestExpectation *done = [self expectationWithDescription:@"final math publication"];
        [stream appendChunk:@"before \\(x_1\\) after" completion:^(MarklineStreamUpdate *update) {}];
        [stream finishWithCompletion:^(MarklineStreamUpdate *update) {
            XCTAssertNotNil(update.document);
            XCTAssertEqualObjects(update.document.rawContent, enabled.boolValue ? @"before x_1 after" : @"before (x_1) after");
            [done fulfill];
        }];
        [self waitForExpectationsWithTimeout:10 handler:nil];
        [stream cancel];
    }
}
@end

// Compare observable native output across a full-parser fallback. Fragment
// grouping and independent font-instance identifiers are not rendering contracts.
static NSData *streamFallbackNativePixels(const std::shared_ptr<md::RenderDocument>& document) {
    const size_t width = document->getDocumentWidth(), height = document->getDocumentHeight();
    if (!width || !height) return nil;
    NSMutableData *pixels = [NSMutableData dataWithLength:width * height * 4];
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(pixels.mutableBytes, width, height, 8, width * 4, space,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (!context) return nil;
    CGContextSetRGBFillColor(context, 1, 1, 1, 1);
    CGContextFillRect(context, CGRectMake(0, 0, width, height));
    CGContextTranslateCTM(context, 0, height);
    CGContextScaleCTM(context, 1, -1);
    bool painted = false;
    {
        md::Graphics2D_iOS graphics(context);
        graphics.setColor(md::FactoryProvider::getInstance()->getGraphicsFactory()->createColor(0xff17202a, true));
        painted = graphics.paint(document->renderPlan()).publishable;
    }
    CGContextRelease(context);
    return painted ? pixels : nil;
}

@interface MarklineStreamFallbackXCTest : XCTestCase
@end
@implementation MarklineStreamFallbackXCTest

- (void)assertDocument:(const std::shared_ptr<md::RenderDocument>&)actual matches:(const std::shared_ptr<md::RenderDocument>&)expected {
    XCTAssertTrue(actual && expected);
    if (!actual || !expected) return;
    XCTAssertEqual(actual->getRawContent(), expected->getRawContent());
    XCTAssertEqual(actual->getSourceContent(), expected->getSourceContent());
    XCTAssertEqual(actual->getDocumentWidth(), expected->getDocumentWidth());
    XCTAssertEqual(actual->getDocumentHeight(), expected->getDocumentHeight());
    const auto a = md::textgeometry::collectUnits(*actual->getRenderTree()->renderSnapshot(), INFINITY, true);
    const auto b = md::textgeometry::collectUnits(*expected->getRenderTree()->renderSnapshot(), INFINITY, true);
    XCTAssertEqual(a.size(), b.size());
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        XCTAssertEqual(a[i].text, b[i].text);
        XCTAssertEqual(a[i].sourceRange.start, b[i].sourceRange.start);
        XCTAssertEqual(a[i].sourceRange.end, b[i].sourceRange.end);
        XCTAssertEqualWithAccuracy(a[i].rect.x, b[i].rect.x, 0.0001);
        XCTAssertEqualWithAccuracy(a[i].rect.y, b[i].rect.y, 0.0001);
        XCTAssertEqualWithAccuracy(a[i].rect.width, b[i].rect.width, 0.0001);
        XCTAssertEqualWithAccuracy(a[i].rect.height, b[i].rect.height, 0.0001);
    }
    const auto total = expected->playbackFrame(INFINITY).total;
    for (double progress : {0.0, total / 3, total / 2, total}) {
        const auto x = actual->playbackFrame(progress), y = expected->playbackFrame(progress);
        XCTAssertEqual(x.text, y.text); XCTAssertEqual(x.sourceEnd, y.sourceEnd);
        XCTAssertEqual(x.complete, y.complete); XCTAssertEqual(x.clips.size(), y.clips.size());
    }
    NSData *actualPixels = streamFallbackNativePixels(actual), *expectedPixels = streamFallbackNativePixels(expected);
    XCTAssertNotNil(actualPixels); XCTAssertNotNil(expectedPixels);
    XCTAssertEqual(actualPixels.length, expectedPixels.length);
    if (!actualPixels || !expectedPixels || actualPixels.length != expectedPixels.length) return;
    const uint8_t *x = static_cast<const uint8_t *>(actualPixels.bytes), *y = static_cast<const uint8_t *>(expectedPixels.bytes);
    size_t changed = 0;
    for (size_t i = 0; i < actualPixels.length; ++i) if (std::abs(int(x[i]) - int(y[i])) > 1) ++changed;
    XCTAssertEqual(changed, size_t(0), @"native rendered pixels differ");
}

- (void)testFullFallbackReusesStableNativeTextAndPreservesPixels {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 320; param->fontSize = 16; param->fontName = "System";
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    auto runtime = createIOSParagraphRuntime("System", 16);
    md::StreamDocumentBuildContext context(builder, runtime, {}, {}, true, true);
    md::StreamRenderSession session;
    const std::string prefix = "# 标题\n\n中文 **加粗**，emoji 👩🏽‍💻 🇨🇳，العربية.\n\n[目标][ref]\n\n[ref]: https://example.test/one\n\n";
    std::shared_ptr<md::RenderDocument> first;
    NSData *firstPixels = nil;
    for (const auto& suffix : {"Tail.", "Tail. More.", "Tail. More.\n\nAnother paragraph."}) {
        const auto request = session.replace(prefix + suffix);
        auto prepared = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(prepared.document != nullptr);
        if (!prepared.document) return;
        if (first) {
            XCTAssertEqual(prepared.profile.parse.mode, md::StreamParseMode::FullFallback);
            XCTAssertEqual(prepared.profile.parse.reusedAstBlockCount, size_t(0));
            XCTAssertGreaterThan(prepared.profile.reusedRenderObjectBlockCount, size_t(0));
        }
        md::RenderDocumentBuilder fullBuilder(param); configureIOSBuilder(fullBuilder, param);
        auto full = fullBuilder.build(session.content(), prepared.document->getPresentationSourceEnd() < 0
            ? std::string::npos : size_t(prepared.document->getPresentationSourceEnd()));
        [self assertDocument:prepared.document matches:full];
        XCTAssertTrue(context.commit(prepared));
        if (!first) { first = prepared.document; firstPixels = streamFallbackNativePixels(first); }
    }
    XCTAssertEqualObjects(firstPixels, streamFallbackNativePixels(first));
}

- (void)testEveryPrefixPreservesNativeGeometryForFencesAndReferenceReveal {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 240; param->fontSize = 16; param->fontName = "System";
    auto builder = std::make_shared<md::RenderDocumentBuilder>(param);
    md::StreamDocumentBuildContext context(builder, createIOSParagraphRuntime("System", 16), {}, {}, true, true);
    md::StreamRenderSession session;
    const std::string source = "# Heading\n\n[link][ref]\n\n## \n\n```cpp\n\n\nint value = 1;\n```\n\n[ref]: https://example.test/one\n\nEnd.";
    for (size_t end = 1; end <= source.size(); ++end) {
        const auto request = session.replace(source.substr(0, end));
        auto prepared = context.prepare(session.content(), request.revision(), session);
        XCTAssertTrue(prepared.document != nullptr, @"prefix %zu", end);
        if (!prepared.document) continue;
        md::RenderDocumentBuilder fullBuilder(param); configureIOSBuilder(fullBuilder, param);
        auto full = fullBuilder.build(session.content(), prepared.document->getPresentationSourceEnd() < 0
            ? std::string::npos : size_t(prepared.document->getPresentationSourceEnd()));
        // Empty pending prefixes have no raster surface.
        if (prepared.document->getDocumentHeight() > 0) [self assertDocument:prepared.document matches:full];
        else XCTAssertEqual(prepared.document->getRawContent(), full->getRawContent());
        XCTAssertTrue(context.commit(prepared), @"prefix %zu", end);
    }
}
@end
