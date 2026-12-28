//
//  MarklineStream.mm
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineStream.h"
#import "MarklineStreamProfileInternal.h"

#import "MarklineEngine.h"
#import "MarklineEngineInternal.h"
#import "MarklineParam.h"
#import <QuartzCore/QuartzCore.h>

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
@property (nonatomic) NSTimeInterval replayReadyAt;
@property (nonatomic, assign, readwrite) uint64_t revision;
@property (nonatomic, assign, readwrite) MarklineStreamRenderStatus status;
@property (nonatomic, assign, readwrite, getter=isFinal) BOOL final;
@property (nonatomic, strong, readwrite, nullable) MarklineDocument *document;
@property (nonatomic, strong, readwrite, nullable) MarklineStreamProfile *profile;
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
@property (nonatomic, assign) BOOL wakePending;
@property (nonatomic, assign) MarklineStreamSchedulingPolicy schedulingPolicy;
@property (nonatomic, copy, nullable) MarklineStreamCompletion pendingCompletion;
@property std::shared_ptr<md::StreamRenderSession> session;
@property std::shared_ptr<md::StreamDocumentBuildContext> buildContext;
#if MARKLINE_STREAM_PROFILING_ENABLED
@property (atomic, copy) void (^ml_buildObserver)(uint64_t, NSDictionary<NSString *, NSNumber *> *);
#endif
- (uint64_t)scheduleRequest:(const md::StreamRenderRequest&)request completion:(nullable MarklineStreamCompletion)completion;
- (void)drainPendingRequests;
- (void)deliverStaleRevision:(uint64_t)revision completion:(nullable MarklineStreamCompletion)completion;
@end

@implementation MarklineStream
#if MARKLINE_STREAM_PROFILING_ENABLED
- (void)ml_setBuildObserver:(void (^)(uint64_t, NSDictionary<NSString *, NSNumber *> *))observer {
    NSAssert(self.revision == 0, @"Configure the sample observer before starting the stream");
    self.ml_buildObserver = observer;
}
#endif

- (instancetype)initWithParam:(MarklineParam *)param {
    return [self initWithParam:param renderObjectReuseEnabled:YES];
}

- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled {
    return [self initWithParam:param renderObjectReuseEnabled:renderObjectReuseEnabled schedulingPolicy:MarklineStreamSchedulingPolicyPlaybackBuffered];
}

- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled schedulingPolicy:(MarklineStreamSchedulingPolicy)policy {
    return [self initWithParam:param renderObjectReuseEnabled:renderObjectReuseEnabled schedulingPolicy:policy preparesPlayback:NO];
}

- (instancetype)initWithParam:(MarklineParam *)param renderObjectReuseEnabled:(BOOL)renderObjectReuseEnabled schedulingPolicy:(MarklineStreamSchedulingPolicy)policy preparesPlayback:(BOOL)preparesPlayback {
    self = [super init];
    if (self) {
        _renderObjectReuseEnabled = renderObjectReuseEnabled;
        _preparesPlayback = preparesPlayback;
        _baseParam = [MarklineEngine snapshotParam:copyParam(param, @"")];
        _renderQueue = dispatch_queue_create("com.markline.stream-render", DISPATCH_QUEUE_SERIAL);
        _session = std::make_shared<md::StreamRenderSession>();
        _schedulingPolicy = policy;
        _session->configureScheduling({static_cast<md::StreamBuildSchedulingPolicy>(policy), 80});
        MarklineParam *runtimeParam = _baseParam;
        md::StreamDocumentBuildContext::RuntimeFactory runtimeFactory = [runtimeParam] { return [MarklineEngine paragraphLayoutRuntimeWithParam:runtimeParam]; };
        md::StreamDocumentBuildContext::ParseErrorHandler parseErrorHandler = [](const std::string& content, const std::string& message) { [MarklineEngine handleErrorWithContent:StreamValueBridge::string(content) message:StreamValueBridge::string(message)]; };
        auto builder = [MarklineEngine buildDocumentBuilderWithParam:_baseParam];
        if (builder) builder->setPrefersSplitPlan(true);
        auto runtime = runtimeFactory();
        _buildContext = std::make_shared<md::StreamDocumentBuildContext>(std::move(builder), std::move(runtime), std::move(runtimeFactory), std::move(parseErrorHandler), renderObjectReuseEnabled, preparesPlayback);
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

- (void)setBuildDemand:(BOOL)needed {
    @synchronized (self) {
        _session->setBuildDemand(needed);
        if (needed && self.pendingRevision && !self.renderWorkerScheduled) {
            self.renderWorkerScheduled = YES;
            dispatch_async(_renderQueue, ^{ [self drainPendingRequests]; });
        }
    }
}

- (void)drainPendingRequests {
    dispatch_assert_queue(_renderQueue);
    while (YES) {
        @autoreleasepool {
            std::shared_ptr<md::StreamDocumentBuildContext> context;
            uint64_t revision = 0;
            MarklineStreamCompletion completion = nil;
            @synchronized (self) {
                if (self.pendingRevision && self.schedulingPolicy != MarklineStreamSchedulingPolicyAdaptive) {
                    const auto decision = _session->nextBuildDecision();
                    if (decision.kind == md::StreamBuildDecisionKind::Wait || decision.kind == md::StreamBuildDecisionKind::DemandBlocked) {
                        self.renderWorkerScheduled = NO;
                        if (decision.kind == md::StreamBuildDecisionKind::Wait && !self.wakePending) {
                            self.wakePending = YES;
                            __weak MarklineStream *weakSelf = self;
                            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, decision.delayMilliseconds * NSEC_PER_MSEC), _renderQueue, ^{
                                MarklineStream *stream = weakSelf;
                                if (!stream) return;
                                @synchronized (stream) {
                                    stream.wakePending = NO;
                                    if (!stream.pendingRevision || stream.renderWorkerScheduled) return;
                                    stream.renderWorkerScheduled = YES;
                                }
                                [stream drainPendingRequests];
                            });
                        }
                        return;
                    }
                }
                // Take the build lease under the same lock as cancel. An in-flight
                // request may finish preparing, but its stale result cannot publish.
                context = _buildContext;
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
            if (self.schedulingPolicy == MarklineStreamSchedulingPolicyAdaptive && !request.finalUpdate()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(_session->recommendedCoalescingDelayMilliseconds()));
            }
#if MARKLINE_STREAM_PROFILING_ENABLED
            const auto observer = self.ml_buildObserver;
            md::diagnostics::StreamWorkMetrics work;
            const md::diagnostics::StreamWorkCapture capture(observer ? &work : nullptr);
            NSUInteger executedBuilds = 0;
#endif
            const NSTimeInterval buildStartedAt = CACurrentMediaTime();
            md::StreamPreparedDocument prepared;
            md::StreamRenderResult result = _session->render(request, [&](const std::string& content, uint64_t currentRevision) {
#if MARKLINE_STREAM_PROFILING_ENABLED
                ++executedBuilds;
#endif
                prepared = context->prepare(content, currentRevision, *self.session);
                // The session retains the returned document, so detach the layout
                // tree before publishing, not just when wrapping the UIKit result.
                if (prepared.document && (request.finalUpdate() || !_baseParam.retainsLayoutForInspection))
                    return prepared.document->displayCopy();
                return prepared.document;
            });
            if (request.finalUpdate()) {
                // finish closes input. Drop both generations on the render queue
                // before dispatching completion, even if the stream stays alive.
                @synchronized (self) { _buildContext.reset(); }
                context.reset();
                prepared.document.reset();
            } else if (result.published()) {
                // The render queue alone needs the mutable layout baseline. UIKit
                // receives only the frozen projection, even for buffered revisions.
                context->commit(prepared);
            }
            if (result.published()) {
                _session->recordBuildDuration(result.revision(), prepared.profile.totalNanoseconds);
            }
#if MARKLINE_STREAM_PROFILING_ENABLED
            if (observer) observer(result.revision(), @{
                @"buildCount":@(executedBuilds), @"corePublishedCount":@(result.published()),
                @"parseCount":@(work.stages[0].count), @"parseMs":@(work.stages[0].nanoseconds / 1e6),
                @"layoutCount":@(work.stages[1].count), @"layoutMs":@(work.stages[1].nanoseconds / 1e6),
                @"publishCount":@(work.stages[2].count), @"publishMs":@(work.stages[2].nanoseconds / 1e6),
                @"buildMs":@(prepared.profile.totalNanoseconds / 1e6)});
#endif
            MarklineStreamUpdate *update = [[MarklineStreamUpdate alloc] init];
            update.revision = result.revision();
            update.status = StreamValueBridge::status(result.status());
            update.final = result.finalUpdate();
            if (result.published()) {
                MarklineDocument *document = [[MarklineDocument alloc] init];
                document.document = result.document();
                document.ml_streamBuildStartedAt = buildStartedAt;
                const auto publication = result.document()->presentationSnapshot();
                MarklineParam *param = copyParam(_baseParam, publication ? StreamValueBridge::string(publication->sourceContent) : @"");
                param.presentationSourceEnd = result.document()->getPresentationSourceEnd();
                document.param = param;
                update.document = document;
                update.profile = MLMakeStreamProfile(prepared.profile);
                update.replayReadyAt = CACurrentMediaTime();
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
        if (_buildContext) {
            // Keep teardown ordered behind any running preparation. Capturing
            // only the context also works for cancellation during dealloc.
            __block auto retired = std::move(_buildContext);
            dispatch_async(_renderQueue, ^{ retired.reset(); });
        }
        if (self.pendingRevision) {
            [self deliverStaleRevision:self.pendingRevision completion:self.pendingCompletion];
            self.pendingRevision = 0;
            self.pendingCompletion = nil;
        }
    }
}

- (void)dealloc {
    [self cancel];
}

@end
