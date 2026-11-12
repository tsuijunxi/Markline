#include "LiSyntaxNode.h"
#include "MarkdownParser.h"
#include "ParagraphLayoutRuntime.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include "StreamDocumentBuildContext.h"
#include "StreamRenderSession.h"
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
        result.item = item;
        result.ready = result.bidiSourceMapReady = result.fontFallbackCommitReady = result.fontIdentityReady = true;
        result.completeTextCoverage = true;
        result.committedShapingTransactionCount = 1;
        md::FontFallbackRuntimeRun run;
        run.text = item.text;
        run.textEnd = item.text.size();
        run.sourceRange = item.sourceRange;
        run.stableFontId = "stream-task-fixture";
        run.font.familyName = "stream-task-fixture";
        run.font.fontSize = options.shaperOptions.fontSize;
        run.shaping.shapedRun = md::FallbackTextShaper().shape(item, options.shaperOptions);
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

void testStreamTaskSourceMapping() {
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
