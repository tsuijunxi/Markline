//
//  MarklineStream.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineStream.h"

#import "MarklineEngine.h"
#import "MarklineEngineInternal.h"
#import "MarklineParam.h"

#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include "ParagraphLayoutRuntime.h"
#include "StreamDocumentBuildContext.h"
#include "StreamRenderSession.h"

#include <memory>
#include <string>
#include <chrono>
#include <thread>

@interface MarklineDocument ()
@property std::shared_ptr<md::RenderDocument> document;
@property (nonatomic, copy, readwrite, nullable) MarklineParam *param;
@end

@interface MarklineStreamUpdate ()
@property (nonatomic, assign, readwrite) uint64_t revision;
@property (nonatomic, assign, readwrite) MarklineStreamRenderStatus status;
@property (nonatomic, assign, readwrite, getter=isFinal) BOOL final;
@property (nonatomic, strong, readwrite, nullable) MarklineDocument *document;
@property (nonatomic, strong, readwrite, nullable) MarklineStreamProfile *profile;
@end

@interface MarklineStreamProfile ()
@property (nonatomic, assign, readwrite) MarklineStreamParseMode parseMode;
@property (nonatomic, assign, readwrite) NSUInteger inputBytes;
@property (nonatomic, assign, readwrite) NSUInteger parsedBytes;
@property (nonatomic, assign, readwrite) NSUInteger blockCount;
@property (nonatomic, assign, readwrite) NSUInteger reusedASTBlockCount;
@property (nonatomic, assign, readwrite) NSUInteger reusedRenderObjectBlockCount;
@property (nonatomic, assign, readwrite) BOOL renderObjectReuseEnabled;
@property (nonatomic, assign, readwrite) NSTimeInterval reuseCheckDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval cloneDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval renderObjectBuildDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval measureLayoutDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval layoutSetupDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval measureDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval placementDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval nodeIdentityDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval fragmentProjectionDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval interactionIndexDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval publicationDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval parseDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval parserDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval astCloneDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval snapshotDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval layoutDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval prepareDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval baselineCommitDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval totalDuration;
@property (nonatomic, copy, readwrite) NSString *fallbackReason;
@property (nonatomic, copy, readwrite) NSDictionary<NSString *, NSNumber *> *buildMetrics;
@end

@implementation MarklineStreamProfile
@end

@implementation MarklineStreamUpdate

- (BOOL)isPublished {
    return self.status == MarklineStreamRenderStatusPublished && self.document != nil;
}

@end

namespace {

class StreamValueBridge final {
public:
    static std::string string(NSString *value) {
        const char* bytes = value.UTF8String;
        return bytes ? std::string(bytes, [value lengthOfBytesUsingEncoding:NSUTF8StringEncoding]) : std::string();
    }

    static NSString *string(const std::string& value) {
        return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding] ?: @"";
    }

    static MarklineStreamRenderStatus status(md::StreamRenderStatus value) {
        switch (value) {
            case md::StreamRenderStatus::Published: return MarklineStreamRenderStatusPublished;
            case md::StreamRenderStatus::Stale: return MarklineStreamRenderStatusStale;
            case md::StreamRenderStatus::BuildFailed: return MarklineStreamRenderStatusBuildFailed;
            case md::StreamRenderStatus::Closed: return MarklineStreamRenderStatusClosed;
            case md::StreamRenderStatus::InvalidRequest: return MarklineStreamRenderStatusInvalidRequest;
        }
        return MarklineStreamRenderStatusInvalidRequest;
    }

    static MarklineStreamParseMode parseMode(md::StreamParseMode value) {
        switch (value) {
            case md::StreamParseMode::Full: return MarklineStreamParseModeFull;
            case md::StreamParseMode::Incremental: return MarklineStreamParseModeIncremental;
            case md::StreamParseMode::Reused: return MarklineStreamParseModeReused;
            case md::StreamParseMode::FullFallback: return MarklineStreamParseModeFullFallback;
        }
        return MarklineStreamParseModeFull;
    }

    static MarklineStreamProfile *profile(const md::StreamBuildProfile& value) {
        MarklineStreamProfile *profile = [[MarklineStreamProfile alloc] init];
        profile.parseMode = parseMode(value.parse.mode);
        profile.inputBytes = value.parse.inputBytes;
        profile.parsedBytes = value.parse.parsedBytes;
        profile.blockCount = value.parse.blockCount;
        profile.reusedASTBlockCount = value.parse.reusedAstBlockCount;
        profile.reusedRenderObjectBlockCount = value.reusedRenderObjectBlockCount;
        profile.renderObjectReuseEnabled = value.renderObjectReuseEnabled;
        profile.reuseCheckDuration = static_cast<NSTimeInterval>(value.reuseCheckNanoseconds) / 1000000000.0;
        profile.cloneDuration = static_cast<NSTimeInterval>(value.cloneNanoseconds) / 1000000000.0;
        profile.renderObjectBuildDuration = static_cast<NSTimeInterval>(value.renderObjectBuildNanoseconds) / 1000000000.0;
        profile.measureLayoutDuration = static_cast<NSTimeInterval>(value.measureLayoutNanoseconds) / 1000000000.0;
        profile.layoutSetupDuration = static_cast<NSTimeInterval>(value.layoutSetupNanoseconds) / 1000000000.0;
        profile.measureDuration = static_cast<NSTimeInterval>(value.measureNanoseconds) / 1000000000.0;
        profile.placementDuration = static_cast<NSTimeInterval>(value.placementNanoseconds) / 1000000000.0;
        profile.nodeIdentityDuration = static_cast<NSTimeInterval>(value.nodeIdentityNanoseconds) / 1000000000.0;
        profile.fragmentProjectionDuration = static_cast<NSTimeInterval>(value.fragmentProjectionNanoseconds) / 1000000000.0;
        profile.interactionIndexDuration = static_cast<NSTimeInterval>(value.interactionIndexNanoseconds) / 1000000000.0;
        profile.publicationDuration = static_cast<NSTimeInterval>(value.publicationNanoseconds) / 1000000000.0;
        profile.parseDuration = static_cast<NSTimeInterval>(value.parse.parseNanoseconds) / 1000000000.0;
        profile.parserDuration = static_cast<NSTimeInterval>(value.parse.parserNanoseconds) / 1000000000.0;
        profile.astCloneDuration = static_cast<NSTimeInterval>(value.parse.astCloneNanoseconds) / 1000000000.0;
        profile.snapshotDuration = static_cast<NSTimeInterval>(value.parse.snapshotNanoseconds) / 1000000000.0;
        profile.layoutDuration = static_cast<NSTimeInterval>(value.layoutNanoseconds) / 1000000000.0;
        profile.prepareDuration = static_cast<NSTimeInterval>(value.prepareNanoseconds) / 1000000000.0;
        profile.baselineCommitDuration = static_cast<NSTimeInterval>(value.baselineCommitNanoseconds) / 1000000000.0;
        profile.totalDuration = static_cast<NSTimeInterval>(value.totalNanoseconds) / 1000000000.0;
        profile.fallbackReason = string(value.parse.fallbackReason);
        NSMutableDictionary<NSString *, NSNumber *> *metrics = [NSMutableDictionary dictionary];
        for (const auto& entry : value.metrics.values()) metrics[string(entry.first)] = @(entry.second);
        profile.buildMetrics = metrics;
        return profile;
    }
};

MarklineParam *copyParam(MarklineParam *source, NSString *content) {
    MarklineParam *copy = [source copy];
    copy.content = content;
    return copy;
}

} // namespace

@interface MarklineStream ()
@property (nonatomic, strong) MarklineParam *baseParam;
@property (nonatomic, strong) dispatch_queue_t renderQueue;
@property (nonatomic, assign) uint64_t pendingRevision;
@property (nonatomic, assign) BOOL renderWorkerScheduled;
@property (nonatomic, copy, nullable) MarklineStreamCompletion pendingCompletion;
@property std::shared_ptr<md::StreamRenderSession> session;
@property std::shared_ptr<md::StreamDocumentBuildContext> buildContext;
- (uint64_t)scheduleRequest:(const md::StreamRenderRequest&)request completion:(nullable MarklineStreamCompletion)completion;
- (void)drainPendingRequests;
- (void)deliverStaleRevision:(uint64_t)revision completion:(nullable MarklineStreamCompletion)completion;
@end

@implementation MarklineStream

- (instancetype)initWithParam:(MarklineParam *)param {
    return [self initWithParam:param renderObjectReuseEnabled:YES];
}

- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled {
    self = [super init];
    if (self) {
        _renderObjectReuseEnabled = renderObjectReuseEnabled;
        _baseParam = [MarklineEngine snapshotParam:copyParam(param, @"")];
        _renderQueue = dispatch_queue_create("com.markline.stream-render", DISPATCH_QUEUE_SERIAL);
        _session = std::make_shared<md::StreamRenderSession>();
        MarklineParam *runtimeParam = _baseParam;
        md::StreamDocumentBuildContext::RuntimeFactory runtimeFactory = [runtimeParam] { return [MarklineEngine paragraphLayoutRuntimeWithParam:runtimeParam]; };
        md::StreamDocumentBuildContext::ParseErrorHandler parseErrorHandler = [](const std::string& content, const std::string& message) { [MarklineEngine handleErrorWithContent:StreamValueBridge::string(content) message:StreamValueBridge::string(message)]; };
        auto builder = [MarklineEngine buildDocumentBuilderWithParam:_baseParam];
        auto runtime = runtimeFactory();
        _buildContext = std::make_shared<md::StreamDocumentBuildContext>(std::move(builder), std::move(runtime), std::move(runtimeFactory), std::move(parseErrorHandler), renderObjectReuseEnabled);
    }
    return self;
}

- (uint64_t)appendChunk:(NSString *)chunk completion:(MarklineStreamCompletion)completion {
    @synchronized (self) {
        return [self scheduleRequest:_session->append(StreamValueBridge::string(chunk ?: @"")) completion:completion];
    }
}

- (uint64_t)replaceContent:(NSString *)content completion:(MarklineStreamCompletion)completion {
    @synchronized (self) {
        return [self scheduleRequest:_session->replace(StreamValueBridge::string(content ?: @"")) completion:completion];
    }
}

- (uint64_t)finishWithCompletion:(MarklineStreamCompletion)completion {
    @synchronized (self) {
        return [self scheduleRequest:_session->finish() completion:completion];
    }
}

- (uint64_t)scheduleRequest:(const md::StreamRenderRequest&)request completion:(MarklineStreamCompletion)completion {
    if (!request.valid()) {
        if (completion) {
            MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
            update.revision = _session ? _session->revision() : 0;
            update.status = _session && _session->closed() ? MarklineStreamRenderStatusClosed : MarklineStreamRenderStatusInvalidRequest;
            dispatch_async(dispatch_get_main_queue(), ^{ completion(update); });
        }
        return 0;
    }
    const uint64_t revision = request.revision();
    __block uint64_t droppedRevision = 0;
    __block MarklineStreamCompletion droppedCompletion = nil;
    __block BOOL startWorker = NO;
    @synchronized (self) {
        droppedRevision = self.pendingRevision;
        droppedCompletion = self.pendingCompletion;
        self.pendingRevision = revision;
        self.pendingCompletion = completion;
        if (!self.renderWorkerScheduled) {
            self.renderWorkerScheduled = YES;
            startWorker = YES;
        }
    }
    if (droppedRevision != 0) [self deliverStaleRevision:droppedRevision completion:droppedCompletion];
    if (startWorker) dispatch_async(_renderQueue, ^{ [self drainPendingRequests]; });
    return revision;
}

- (void)drainPendingRequests {
    dispatch_assert_queue(_renderQueue);
    while (YES) {
        @autoreleasepool {
            uint64_t revision = 0;
            MarklineStreamCompletion completion = nil;
            @synchronized (self) {
                revision = self.pendingRevision;
                completion = self.pendingCompletion;
                self.pendingRevision = 0;
                self.pendingCompletion = nil;
                if (revision == 0) {
                    self.renderWorkerScheduled = NO;
                    return;
                }
            }
            const md::StreamRenderRequest request = _session->latestRequest(revision);
            if (!request.valid()) {
                [self deliverStaleRevision:revision completion:completion];
                continue;
            }
            if (!request.finalUpdate()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(_session->recommendedCoalescingDelayMilliseconds()));
            }
            md::StreamPreparedDocument prepared;
            md::StreamRenderResult result = _session->render(request, [&prepared, self](const std::string& content, uint64_t currentRevision) {
                prepared = self.buildContext->prepare(content, currentRevision, *self.session);
                return prepared.document;
            });
            if (result.published()) {
                _buildContext->commit(prepared);
                _session->recordBuildDuration(result.revision(), prepared.profile.totalNanoseconds);
            }
            MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
            update.revision = result.revision();
            update.status = StreamValueBridge::status(result.status());
            update.final = result.finalUpdate();
            if (result.published()) {
                MarklineDocument *document = [[MarklineDocument alloc] init];
                document.document = result.document();
                MarklineParam *param = copyParam(_baseParam, StreamValueBridge::string(result.document()->getSourceContent()));
                param.presentationSourceEnd = result.document()->getPresentationSourceEnd();
                document.param = param;
                update.document = document;
                update.profile = StreamValueBridge::profile(prepared.profile);
            }
            if (completion) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (update.isPublished && (!self.session || !self.session->isPublishedRevision(update.revision))) {
                        update.status = MarklineStreamRenderStatusStale;
                        update.document = nil;
                        update.profile = nil;
                    }
                    completion(update);
                });
            }
        }
    }
}

- (void)deliverStaleRevision:(uint64_t)revision completion:(MarklineStreamCompletion)completion {
    if (!completion) return;
    MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
    update.revision = revision;
    update.status = MarklineStreamRenderStatusStale;
    dispatch_async(dispatch_get_main_queue(), ^{ completion(update); });
}

- (uint64_t)revision {
    return _session ? _session->revision() : 0;
}

- (NSString *)content {
    return _session ? StreamValueBridge::string(_session->content()) : @"";
}

- (BOOL)isClosed {
    return !_session || _session->closed();
}

- (void)cancel {
    @synchronized (self) {
        if (_session) _session->cancel();
    }
}

- (void)dealloc {
    [self cancel];
}

@end
