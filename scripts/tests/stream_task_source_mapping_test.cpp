//
//  stream_task_source_mapping_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/15/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "LiSyntaxNode.h"
#include "MarkdownParser.h"
#include "ParagraphLayoutRuntime.h"
#include "RenderDocument.h"
#include "RenderNode.h"
#include "RenderTree.h"
#include <cmath>
#include <chrono>
#include "RenderPlan.h"
#include <functional>
#include "RenderDocumentBuilder.h"
#include "StreamDocumentBuildContext.h"
#include "StreamRenderSession.h"
#include "StreamPresentation.h"
#include "FenceCodeSyntaxNode.h"
#include "UnicodePositionMap.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <tuple>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "stream task: " << message << '\n';
        std::exit(1);
    }
}

using TaskState = std::tuple<int, int, std::string>;

std::vector<std::shared_ptr<md::LiSyntaxNode>> tasks(const std::shared_ptr<md::SyntaxNode>& root) {
    std::vector<std::shared_ptr<md::LiSyntaxNode>> result;
    if (auto item = std::dynamic_pointer_cast<md::LiSyntaxNode>(root)) {
        if (item->isTask) result.push_back(item);
    }
    for (const auto& child : root->mChildren) {
        const auto nested = tasks(child);
        result.insert(result.end(), nested.begin(), nested.end());
    }
    return result;
}

std::vector<TaskState> taskRanges(const std::shared_ptr<md::SyntaxNode>& root) {
    std::vector<TaskState> result;
    for (const auto& item : tasks(root)) {
        result.emplace_back(item->taskMarkRange.start, item->taskMarkRange.end, item->mark);
    }
    return result;
}

std::vector<TaskState> accessibilityTasks(const std::shared_ptr<md::RenderDocument>& document) {
    std::vector<TaskState> result;
    for (const auto& node : document->getAccessibilitySnapshot().nodes) {
        if (node.role != md::AccessibilityRole::Task) continue;
        result.emplace_back(node.sourceRange.start, node.sourceRange.end, node.checked ? "x" : " ");
    }
    return result;
}

std::shared_ptr<md::ParagraphLayoutRuntime> runtime() {
    auto executor = std::make_shared<md::ParagraphLayoutTransactionExecutor>(nullptr);
    md::ParagraphLayoutTransactionExecutionOptions options;
    // Deterministic headless glyph metrics; parser, layout, publication and reuse stay production code.
    options.textRuntimeProvider = [](const md::InlineItem& item, const md::FontFallbackRuntimeOptions& options) {
        md::FontFallbackRuntimeResult result;
        result.ready = result.bidiSourceMapReady = result.fontFallbackCommitReady = result.fontIdentityReady = true;
        result.completeTextCoverage = true;
        result.committedShapingTransactionCount = 1;
        md::FontFallbackRuntimeRun run;
        run.textEnd = item.text.size();
        run.sourceRange = item.sourceRange;

        run.font.familyName = "stream-task-fixture";
        run.font.fontSize = options.shaperOptions.fontSize;
        auto shaping = std::make_shared<md::HarfBuzzAdapterResult>();
        shaping->retainedFont.cacheKey = "stream-task-fixture";
        shaping->shapedRun = md::FallbackTextShaper().shape(item, options.shaperOptions);
        run.shaping = std::move(shaping);
        result.runs.push_back(std::move(run));
        return result;
    };
    return std::make_shared<md::ParagraphLayoutRuntime>(executor,
        options, md::ParagraphLayoutRuntime::nextDocumentGeneration(), 1);
}

std::shared_ptr<md::RenderDocumentBuilder> builder() {
    auto param = std::make_shared<md::MLBuildParam>();
    param->maxWidth = 360;
    param->fontSize = 16;
    auto result = std::make_shared<md::RenderDocumentBuilder>(param);
    result->setLayoutStyle(md::MarkdownLayoutStyle{});
    result->setParagraphLayoutRuntime(runtime());
    result->callback = [](const std::string& message) { std::cerr << "stream task build: " << message << '\n'; };
    return result;
}

bool streamCase(const std::string& source, size_t chunk, bool reuse, const std::string& name) {
    auto build = builder();
    md::StreamRenderSession session;
    md::StreamDocumentBuildContext context(build, build->paragraphLayoutRuntime(), {}, {}, reuse);
    const auto positions = md::UnicodePositionMap::build(source);
    require(positions.ready(), name + " invalid UTF-8");
    size_t offset = 0;
    size_t incremental = 0, reusedBlocks = 0, invalidRanges = 0;
    const auto publish = [&](const md::StreamRenderRequest& request) {
        md::StreamPreparedDocument prepared;
        auto result = session.render(request, [&](const std::string& content, uint64_t revision) {
            try {
                prepared = context.prepare(content, revision, session);
            } catch (const std::exception& error) {
                std::cerr << "stream task prepare exception: " << error.what() << '\n';
                throw;
            }
            return prepared.document;
        });
        require(result.published(), name + " publication failed");
        md::MarkdownParser fullParser;
        fullParser.parse(session.content());
        if (taskRanges(prepared.parsedDocument.root) != taskRanges(fullParser.rootNode())) ++invalidRanges;
        for (const auto& item : tasks(prepared.parsedDocument.root)) {
            if (item->mAttributes.at("offset") != std::to_string(item->taskMarkRange.start)) ++invalidRanges;
        }
        incremental += prepared.profile.parse.mode == md::StreamParseMode::Incremental;
        reusedBlocks += prepared.profile.reusedRenderObjectBlockCount;
        require(context.commit(prepared), name + " baseline commit failed");
        return result.document();
    };
    while (offset < source.size()) {
        const auto unit = positions.utf16OffsetForUtf8(offset, md::TextOffsetAffinity::Leading);
        const auto end = positions.utf8OffsetForUtf16(std::min(positions.utf16Units, unit + chunk), md::TextOffsetAffinity::Trailing);
        require(end > offset, name + " chunk made no progress");
        publish(session.append(source.substr(offset, end - offset)));
        offset = end;
    }
    const auto final = publish(session.finish());
    const auto full = builder()->build(source);
    require(full != nullptr, name + " full publication failed");
    require(incremental > 0, name + " never exercised incremental parsing");
    require(!reuse || reusedBlocks > 0, name + " never exercised RenderNode reuse");
    require(reuse || reusedBlocks == 0, name + " reused RenderNodes while disabled");
    require(final->getRawContent() == full->getRawContent(), name + " visible text changed");
    const auto actual = accessibilityTasks(final), expected = accessibilityTasks(full);
    bool equal = actual == expected && invalidRanges == 0;
    if (equal) {
        for (const auto& node : final->getAccessibilitySnapshot().nodes) {
            if (node.role != md::AccessibilityRole::Task) continue;
            const auto event = final->createActivateEventForTarget(node.targetIdentifier);
            require(event != nullptr, name + " task activation target missing");
            const auto range = event->target().sourceRange();
            require(range.start == node.sourceRange.start && range.end == node.sourceRange.end,
                name + " task activation range differs from a11y");
            require(source.substr(range.start, 1) == event->target().taskMark(), name + " activation targets wrong marker byte");
            const auto decision = final->completeActivateEvent(*event, md::EventDisposition::Continue);
            require(decision.shouldExecute() && decision.action().kind() == md::DefaultActionKind::ToggleTask,
                name + " task activation lost ToggleTask");
        }
    }
    std::cout << "stream task: " << name << " chunkUTF16=" << chunk << " renderReuse=" << reuse
        << " tasks=" << actual.size() << '/' << expected.size() << " incremental=" << incremental
        << " reusedBlocks=" << reusedBlocks << " revisionsWithInvalidRanges=" << invalidRanges
        << " exactTaskRangesAndStates=" << equal << '\n';
    if (!equal) {
        for (size_t index = 0; index < std::min(actual.size(), expected.size()); ++index) {
            if (actual[index] == expected[index]) continue;
            const auto& a = actual[index]; const auto& e = expected[index];
            std::cout << "  first mismatch " << index << ": stream [" << std::get<0>(a) << ',' << std::get<1>(a)
                << ") mark=" << std::get<2>(a) << "; full [" << std::get<0>(e) << ',' << std::get<1>(e)
                << ") mark=" << std::get<2>(e) << '\n';
            break;
        }
    }
    return equal;
}

void shiftedCloneCase() {
    const std::string prefix = "# Prefix\n\n\xE4\xB8\xAD\xF0\x9F\x98\x80\n\n";
    const std::string tail = "- [x] done\n  - [ ] nested\n  - [X] upper\n- ordinary\n\n7. [ ] ordered\n8. [x] done\n";
    md::MarkdownParser parser, full;
    parser.parse(tail);
    full.parse(prefix + tail);
    const auto original = taskRanges(parser.rootNode());
    const auto clone = parser.rootNode()->clone();
    clone->shiftSourceRanges(0);
    require(taskRanges(clone) == original, "zero shift changed task state");
    clone->shiftSourceRanges(static_cast<int>(prefix.size()));
    require(taskRanges(clone) == taskRanges(full.rootNode()), "nested/ordered clone task offsets differ from full parse");
    for (const auto& item : tasks(clone)) {
        require(item->mAttributes.at("offset") == std::to_string(item->taskMarkRange.start), "attribute offset was not rebased");
        require((prefix + tail).substr(item->taskMarkRange.start, 1) == item->mark, "marker no longer identifies its source byte");
    }
    require(taskRanges(parser.rootNode()) == original, "shifting clone mutated original task ranges");
    const auto again = clone->clone();
    again->shiftSourceRanges(-static_cast<int>(prefix.size()));
    require(taskRanges(again) == original, "negative shift failed to restore task ranges");
    const auto ordinary = std::make_shared<md::LiSyntaxNode>("li", std::map<std::string, std::string>{{"offset", "0"}});
    ordinary->shiftSourceRanges(19);
    require(!ordinary->taskMarkRange.isValid() && ordinary->mAttributes.at("offset") == "0", "ordinary list acquired task metadata");
}
}

void testStreamPresentationProgress() {
    for (bool reuse : {false, true}) {
        auto build = builder();
        md::StreamRenderSession session;
        md::StreamDocumentBuildContext context(build, build->paragraphLayoutRuntime(), {}, {}, reuse);
        std::shared_ptr<md::RenderDocument> last;
        for (const std::string chunk : {"# Answer\n\nGrowing", " paragraph", " with [manual][guide].\n\nFollowing text", " keeps growing.\n\n[guide]: https://example.com\n"}) {
            const auto request = session.append(chunk);
            md::StreamPreparedDocument prepared;
            const auto result = session.render(request, [&](const std::string& source, uint64_t revision) {
                prepared = context.prepare(source, revision, session);
                return prepared.document;
            });
            require(result.published(), "growing paragraph publication failed");
            require(!prepared.presentation.pending(), "ordinary text/reference blocked following content");
            const auto full = builder()->build(session.content());
            require(full && result.document()->getRawContent() == full->getRawContent(), "current visible text differs from ordinary parse");
            require(std::abs(result.document()->getRenderTree()->layoutRoot()->rect().height - full->getRenderTree()->layoutRoot()->rect().height) < 0.001, "growing paragraph height differs from full build");
            require(context.commit(prepared), "growing paragraph commit failed");
            last = result.document();
        }
        const auto& items = last->getRenderTree()->queryIndex();
        require(std::any_of(items.begin(), items.end(), [](const md::FrameRenderItem& item) { return item.role == md::HitRegionRoleLink; }), "late reference definition did not update prior link");
    }
    for (const std::string ending : {"\n\n", "\r\n \r\n", "\r\r"}) {
        const std::string source = "Literal [unfinished" + ending + "Following paragraph";
        auto build = builder();
        md::StreamRenderSession session;
        md::StreamDocumentBuildContext context(build, build->paragraphLayoutRuntime());
        const auto request = session.append(source);
        const auto prepared = context.prepare(source, request.revision(), session);
        require(prepared.document && !prepared.presentation.pending(), "literal bracket blocked a subsequent paragraph");
        require(prepared.document->getRawContent().find("Following paragraph") != std::string::npos, "later paragraph hidden behind literal bracket");
    }
    std::cout << "stream presentation: growing paragraphs and late references pass with reuse on/off\n";
}


void testRenderHotPaths() {
    auto build = builder();
    std::string source;
    for (int i = 0; i < 180; ++i) source += "Paragraph **fi** mixed text for viewport and playback checks.\n\n";
    auto document = build->build(source);
    require(document != nullptr, "hot-path document missing");
    document->setSourceContent(source + "![", source.size());
    require(document->commitRenderDocument(document->renderPlan(), document->getRenderTree()), "republication failed");
    const auto snapshot = document->presentationSnapshot();
    const auto plan = snapshot->plan;
    md::RenderPlan scan = *plan; // Copies must discard the frozen owner's fast path.
    const auto visible = [](const md::RenderPlan& value, const md::FrameRect& clip) {
        std::vector<size_t> indices;
        value.visitVisibleCommands(clip, [&](const md::FrameRenderCommand& command) {
            indices.push_back(static_cast<size_t>(&command - value.commands.data()));
        });
        return indices;
    };
    for (double y : {-50., 0., 80., 400., 2000., 100000.}) {
        for (double height : {0., 1., 300.}) {
            const md::FrameRect clip{0, y, 320, height};
            require(visible(*plan, clip) == visible(scan, clip), "indexed painting changed command order/overhang clipping");
        }
    }
    require(scan.retainedGlyphSummary().glyphCount == plan->retainedGlyphSummary().glyphCount, "cached glyph summary differs");
    scan.commands.clear();
    require(scan.retainedGlyphSummary().commandCount == 0, "copied mutable plan trusted frozen glyph summary");
    scan = *plan;
    scan.commands.front().payload.editTextData().fontSize = NAN;
    require(!scan.validationForPaint().ready(), "copied mutable plan trusted frozen validation");
    auto specialPlan = std::make_shared<md::RenderPlan>(*plan);
    md::FrameRenderCommand native;
    native.type = md::FrameRenderCommandType::DrawCustomView;
    native.payload.rect = native.payload.visibleRect = {0, 1000000, 40, 40};
    specialPlan->commands.push_back(native);
    for (size_t i = specialPlan->commands.size() - 1; i > 1; --i)
        std::swap(specialPlan->commands[i], specialPlan->commands[i - 1]);
    specialPlan->commands.push_back(specialPlan->commands.front()); // Overlapping paint at the end must retain its order.
    md::RenderDocument special;
    require(special.commitRenderDocument(specialPlan, snapshot->tree), "special paint publication failed");
    md::RenderPlan specialScan = *special.renderPlan();
    for (const md::FrameRect testClip : {md::FrameRect{0, 0, 320, 300}, md::FrameRect{0, 0, 0, 0}}) {
        const auto indexed = visible(*special.renderPlan(), testClip);
        require(indexed == visible(specialScan, testClip), "native or overlapping paint order changed");
        require(std::find(indexed.begin(), indexed.end(), 1) != indexed.end(), "offscreen native mounting command was culled");
    }
    scan = *plan;
    const md::FrameRect clip{0, 2000, 320, 400};
    volatile size_t sink = 0;
    const auto measure = [&](const md::RenderPlan& value) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 400; ++i) {
            sink += value.validationForPaint().ready();
            sink += value.retainedGlyphSummary().commandCount;
            sink += value.visitVisibleCommands(clip, [&](const md::FrameRenderCommand&) { ++sink; });
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    };
    const double fullMs = measure(scan), indexedMs = measure(*plan);
    auto pending = document->withPendingSource(source + "![pending", source.size());
    require(pending && pending->sourceExtends(*document) && !document->sourceExtends(*pending), "source append comparison incorrect");
    const auto retained = pending->presentationSnapshot();
    require(&retained->rawContent == &snapshot->rawContent, "source-only publication duplicated visible text");
    document.reset(); pending.reset();
    require(retained->sourceContent == source + "![pending" && snapshot->sourceContent == source + "![", "text backing lifetime lost");
    auto playback = build->build("Read **fi** é 👨‍👩‍👧.\n\n```cpp\nint x = 1;\n```\n");
    double progress = 0;
    size_t units = 0;
    while (true) {
        const auto textFrame = playback->playbackFrame(progress);
        const auto geometry = playback->playbackFrame(progress, -1, false);
        require(geometry.text.empty() && geometry.sourceEnd == textFrame.sourceEnd &&
            geometry.contentHeight == textFrame.contentHeight && geometry.clips.size() == textFrame.clips.size(), "geometry-only playback changed presentation");
        for (size_t i = 0; i < geometry.clips.size(); ++i) {
            const auto a = geometry.clips[i], b = textFrame.clips[i];
            require(a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height, "playback clip differs");
        }
        if (geometry.complete) break;
        require(geometry.nextProgress > progress, "playback boundary did not advance");
        const auto idle = playback->playbackFrame((progress + geometry.nextProgress) / 2, -1, false);
        require(idle.sourceEnd == geometry.sourceEnd && idle.clips.size() == geometry.clips.size(), "idle playback tick changed visible units");
        progress = geometry.nextProgress;
        require(++units < 1000, "playback did not terminate");
    }
    std::cout << "render hot paths: " << plan->commands.size() << " commands, 400 viewport queries: scan " << fullMs
              << " ms / index " << indexedMs << " ms; shared text lifetime and " << units << " playback boundaries passed\n";
}

void testBuildReuseInputsDoNotLeakAcrossCalls() {
    const auto build = builder();
    const auto first = build->build("Stable paragraph.\n\nTail");
    require(first != nullptr, "reuse-input baseline must build");
    build->parse("Stable paragraph.\n\nTail grows");
    md::RenderBuildInputs inputs;
    inputs.previousRoot = first->getRenderTree()->layoutRoot();
    inputs.reusableBlockCount = 999; // The build must clamp a caller-supplied count safely.
    inputs.reusableSourcePrefixEnd = 19;
    require(build->buildParsed(inputs) != nullptr, "explicit reuse inputs must build");
    require(build->reusedBlockRenderObjectCount() > 0, "explicit compatible input must reuse a stable block");
    require(build->buildParsed() != nullptr, "next ordinary build must remain available");
    require(build->reusedBlockRenderObjectCount() == 0, "reuse inputs must not survive into the next call");
    std::cout << "build reuse inputs: stable reuse is explicit, bounded, and scoped to one build\n";
}

void testIncompleteFencePresentation() {
    const auto fenceCount = [](const std::shared_ptr<md::SyntaxNode>& root) {
        size_t count = 0;
        std::function<void(const std::shared_ptr<md::SyntaxNode>&)> visit;
        visit = [&](const std::shared_ptr<md::SyntaxNode>& node) {
            if (!node) return;
            if (dynamic_cast<md::FenceCodeSyntaxNode*>(node.get())) ++count;
            for (const auto& child : node->mChildren) visit(child);
        };
        visit(root);
        return count;
    };
    for (const std::string prefix : {"", "Before.\n\n", "> Before.\n>\n> ", "- Before\n\n  ", "```text\n```\n\nBefore.\n\n"}) {
        const size_t previousFences = prefix.find("```text") == 0 ? 1 : 0;
        for (const std::string header : {"```", "```ko", "```kotlin", "~~~cpp"}) {
            const auto source = prefix + header;
            auto build = builder();
            build->parse(source);
            const auto original = build->parsedRootNode();
            require(fenceCount(original) == previousFences + 1, "incomplete-fence fixture must create an empty fence");
            std::function<void(const std::shared_ptr<md::SyntaxNode>&)> checkAnchor;
            checkAnchor = [&](const std::shared_ptr<md::SyntaxNode>& node) {
                if (!node) return;
                if (const auto* fence = dynamic_cast<const md::FenceCodeSyntaxNode*>(node.get())) {
                    require(fence->getSourceRange().isValid(), "empty fence must retain a syntax anchor");
                    if (fence->openingFenceStart() != 0 || previousFences == 0)
                        require(fence->openingFenceStart() == static_cast<int>(prefix.size()), "parser opening fence position differs from source");
                }
                for (const auto& child : node->mChildren) checkAnchor(child);
            };
            checkAnchor(original);
            const auto boundary = md::StreamPresentation::analyze(source, original);
            require(boundary.pending(), "incomplete fence header must wait for its newline");
            require(boundary.sourceEnd <= prefix.size(), "incomplete fence header was exposed");
            require(build->preparePresentation(boundary.sourceEnd), "fence presentation preparation failed");
            require(fenceCount(build->parsedRootNode()) == previousFences, "empty fence survived prefix clipping");
            require(fenceCount(original) == previousFences + 1, "presentation mutated the original AST");
            const auto visible = build->buildParsed();
            require(visible != nullptr, "stable content before an incomplete fence must remain publishable");
            // Finish is a full parse: preserve valid empty fences, including a partial info string.
            const auto finished = build->build(source);
            require(finished && fenceCount(build->parsedRootNode()) == previousFences + 1, "full parsing lost a legal empty fence");
        }
    }
    auto build = builder();
    const std::string source = "Before.\n\n```kotlin\nval answer = 42\n";
    build->parse(source);
    require(!md::StreamPresentation::analyze(source, build->parsedRootNode()).pending(), "complete code line unnecessarily withheld");
    require(build->buildParsed() != nullptr, "complete code line must publish before closing fence");
    std::cout << "stream presentation: incomplete bare/quoted/list fence headers do not publish shells; full parsing preserved\n";
}

void testStreamTaskSourceMapping() {
    {
        md::StreamRenderSession session;
        require(session.configureScheduling({md::StreamBuildSchedulingPolicy::PlaybackBuffered, 80}), "configure before input");
        session.setBuildDemand(false);
        const auto first = session.append("First paragraph.\n\n");
        require(session.latestRequest(first.revision()).kind() == md::StreamUpdateKind::Append, "latest request preserves append kind");
        require(session.nextBuildDecision().kind == md::StreamBuildDecisionKind::Ready, "first bypasses demand");
        auto documentBuilder = builder();
        const auto build = [&](const std::string& source, uint64_t) { return documentBuilder->build(source); };
        require(session.render(first, build).published(), "first publication");
        const auto pending = session.append("Second paragraph.\n\n");
        require(session.nextBuildDecision().kind == md::StreamBuildDecisionKind::DemandBlocked, "buffer demand stops speculative work");
        require(!session.configureScheduling({}), "cannot change policy during active input");
        const auto replacement = session.replace("Replacement.\n\n");
        require(session.latestRequest(replacement.revision()).kind() == md::StreamUpdateKind::Replace, "latest request preserves replacement kind");
        require(session.nextBuildDecision().kind == md::StreamBuildDecisionKind::Ready, "replacement bypasses demand");
        require(!session.render(pending, build).published(), "superseded source cannot publish");
        require(session.render(replacement, build).published(), "replacement publication");
        session.append("Final tail");
        const auto final = session.finish();
        require(session.nextBuildDecision().kind == md::StreamBuildDecisionKind::Ready, "finish bypasses demand");
        const auto result = session.render(final, build);
        require(result.published() && result.finalUpdate(), "final publication succeeds");
        require(session.content() == "Replacement.\n\nFinal tail", "all replacement and append bytes preserved");
        require(session.nextBuildDecision().kind == md::StreamBuildDecisionKind::Idle, "finished work not repeated");
        session.cancel();
        require(session.nextBuildDecision().kind == md::StreamBuildDecisionKind::Idle, "cancel never requests new work");
        std::cout << "stream scheduling session: latest kind, demand, replacement, finish and cancellation passed\n";
    }

    testBuildReuseInputsDoNotLeakAcrossCalls();
    testIncompleteFencePresentation();
    testRenderHotPaths();
    testStreamPresentationProgress();
    size_t failed = 0;
    for (const auto& name : {"06-nested-tasks", "17-typescript"}) {
        std::ifstream file(std::string("scripts/tests/render_corpus/") + name + ".md", std::ios::binary);
        require(file.good(), std::string("missing corpus fixture ") + name);
        const std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        for (size_t chunk : {257u, 1024u}) {
            for (bool reuse : {false, true}) failed += !streamCase(source, chunk, reuse, name);
        }
    }
    require(failed == 0, std::to_string(failed) + " corpus chunk/reuse combinations differ from full");
    shiftedCloneCase();
    std::cout << "stream task: 8 real streaming/full comparisons and clone/source-offset regressions passed\n";
}

void testBlockSpacing() {
    const auto pair = [](const md::RenderNode& root, md::RenderNodeKind kind) {
        std::pair<const md::RenderNode*, const md::RenderNode*> result;
        std::function<void(const md::RenderNode&)> visit;
        visit = [&](const md::RenderNode& node) {
            const auto children = node.children();
            for (size_t index = 1; index < children.size(); ++index) {
                if (children[index-1]->kind() == kind && children[index]->kind() == md::RenderNodeKind::Paragraph) {
                    result = {children[index-1], children[index]};
                    return;
                }
            }
            for (const auto* child : children) if (!result.first) visit(*child);
        };
        visit(root);
        return result;
    };
    size_t cases = 0;
    for (const auto kind : {md::RenderNodeKind::Table, md::RenderNodeKind::CodeBlock}) {
        const std::string block = kind == md::RenderNodeKind::Table
            ? "| A | B |\n| --- | --- |\n| 1 | 2 |" : "```cpp\nint x = 1;\n```";
        for (const std::string container : {"", "> ", "  "}) {
            for (double factor : {0.0, 0.65, 1.0, 1.5}) {
                for (bool heading : {false, true}) {
                    const std::string plain = block + "\n\n" + (heading ? "## Following" : "Following text");
                    std::string source = container == "  " ? "- item\n\n" : "";
                    source += container;
                    for (char ch : plain) {
                        source += ch;
                        if (ch == '\n') source += container;
                    }
                    auto build = builder();
                    md::MarkdownLayoutStyle style;
                    style.typography.paragraphSpacingFactor = factor;
                    build->setLayoutStyle(style);
                    const auto document = build->build(source);
                    require(document != nullptr, "block spacing publication failed");
                    const auto root = document->getRenderTree()->layoutRoot();
                    const auto nodes = pair(*root, kind);
                    require(nodes.first && nodes.second, "block/following paragraph missing from render tree");
                    const auto before = nodes.first->rect(), after = nodes.second->rect();
                    const double natural = 16.0 * 18.0 / 14.0;
                    const double expected = heading ? std::max(16.0 * 1.35, natural * factor) : natural * factor;
                    const double actual = after.y - before.y - before.height;
                    require(std::abs(actual - expected) < 0.001,
                            "block spacing mismatch: kind=" + std::to_string(static_cast<int>(kind)) +
                            " container='" + container + "' factor=" + std::to_string(factor) +
                            " heading=" + std::to_string(heading) + " actual=" + std::to_string(actual) +
                            " expected=" + std::to_string(expected));
                    if (container.empty() && !heading) {
                        const auto standalone = build->build(block);
                        const auto single = standalone->getRenderTree()->layoutRoot();
                        require(std::abs(single->rect().height - before.height) < 0.001,
                                "block trailing margin inflated standalone height/background");
                    }
                    ++cases;
                }
            }
        }
    }
    std::cout << "block spacing: " << cases << " table/code, style, heading and nested-container cases passed\n";
}
