//
//  StreamDocumentBuildContext.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "StreamMarkdownDocument.h"
#include "StreamDocumentSnapshot.h"
#include "StreamPresentation.h"
#include "RenderSnapshot.h"
#include "TextGeometry.h"

#include <cstdint>
#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace md {

class RenderDocument;
class RenderDocumentBuilder;
class ParagraphLayoutRuntime;
class RenderNode;
class StreamRenderSession;

struct StreamBuildProfile final {
    StreamParseProfile parse;
    bool renderObjectReuseEnabled = true;
    size_t reusedRenderObjectBlockCount = 0;
#if defined(DEBUG) && DEBUG
    uint64_t reuseCheckNanoseconds = 0;
    uint64_t cloneNanoseconds = 0;
    uint64_t renderObjectBuildNanoseconds = 0;
    uint64_t measureLayoutNanoseconds = 0;
    uint64_t layoutSetupNanoseconds = 0;
    uint64_t measureNanoseconds = 0;
    uint64_t placementNanoseconds = 0;
    uint64_t nodeIdentityNanoseconds = 0;
    uint64_t fragmentProjectionNanoseconds = 0;
    uint64_t interactionIndexNanoseconds = 0;
    uint64_t publicationNanoseconds = 0;
    uint64_t layoutNanoseconds = 0;
    uint64_t playbackPreparationNanoseconds = 0;
    size_t reusedPlaybackRows = 0;
#endif
    uint64_t prepareNanoseconds = 0;
    uint64_t baselineCommitNanoseconds = 0;
    uint64_t totalNanoseconds = 0;
#if defined(DEBUG) && DEBUG
    RenderBuildMetrics metrics;
#endif
};

struct StreamPreparedDocument final {
    uint64_t revision = 0;
    uint64_t resourceGeneration = 0;
    std::shared_ptr<RenderDocument> document;
    // The unchanged prefix is zero when RenderNode reuse is disabled.
    StreamDocumentDifference difference;
    DocumentDelta reuse;
    StreamParsedDocument parsedDocument;
    StreamBuildProfile profile;
    bool reusableBaseline = false; // Pending baseline commit, consumed once by commit().
    StreamPresentationBoundary presentation; // The parsed baseline always retains the full source.
};

// Caller serializes the full prepare -> publication decision -> commit sequence and builder configuration.
// No fixed thread affinity: serial queues may switch threads. Debug guards only detect overlapping calls.
class StreamDocumentBuildContext final {
public:
    using RuntimeFactory = std::function<std::shared_ptr<ParagraphLayoutRuntime>()>;
    using ParseErrorHandler = std::function<void(const std::string&, const std::string&)>;

    StreamDocumentBuildContext(std::shared_ptr<RenderDocumentBuilder> builder, std::shared_ptr<ParagraphLayoutRuntime> runtime, RuntimeFactory runtimeFactory = RuntimeFactory(), ParseErrorHandler parseErrorHandler = ParseErrorHandler(), bool renderObjectReuseEnabled = true, bool preparesPlayback = false);

    // Playback consumers can opt into index preparation on the build worker.
    // Ordinary streams do not pay for an unused playback index.
    StreamPreparedDocument prepare(const std::string& content, uint64_t revision, const StreamRenderSession& session);
    // A failed reuse-baseline commit must not invalidate an already published document.
    bool commit(StreamPreparedDocument& prepared);

private:
    std::atomic_flag activeOperation_ = ATOMIC_FLAG_INIT;
    std::shared_ptr<RenderDocumentBuilder> builder_;
    std::shared_ptr<ParagraphLayoutRuntime> runtime_;
    RuntimeFactory runtimeFactory_;
    ParseErrorHandler parseErrorHandler_;
    const bool renderObjectReuseEnabled_;
    const bool preparesPlayback_;
    textgeometry::PlaybackBuildScratch playbackScratch_;
    StreamMarkdownDocument document_;
    std::shared_ptr<const RenderNode> publishedRenderRoot_;
    std::shared_ptr<RenderDocument> publishedDocument_;
    uint64_t publishedRevision_ = 0;
    uint64_t baselineGeneration_ = 0;
    uint64_t publishedResourceGeneration_ = 0;
    uint64_t publishedParserGeneration_ = 0;
    int publishedPresentationEnd_ = -1;

    void preparePlaybackIndex(StreamPreparedDocument& prepared, const StreamRenderSession& session);
    void resetBaseline();
};

} // namespace md
