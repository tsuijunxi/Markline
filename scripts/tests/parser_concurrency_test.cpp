//
//  parser_concurrency_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownParser.h"
#include "InlineContent.h"
#include "FontFallbackRuntime.h"

#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace {

std::string input(size_t worker, size_t iteration) {
    const std::vector<std::string> samples = {
        "# 中文\n\n**bold** &amp; [link](https://example.com).\n",
        "שלום 123 العربية 👩‍💻 e\xcc\x81\n",
        "- [x] task\n- [ ] pending\n  - nested\n\n1. first\n2. second\n",
        "| Name | Value |\n| --- | ---: |\n| 中文 | שלום |\n",
        "```cpp\nint main() { return 42; }\n```\n",
        "> quote **bold**\n\nH<sub>2</sub>O and <u>underline</u>.\n"
    };
    return "worker-" + std::to_string(worker) + "-" + std::to_string(iteration) + "\n\n" + samples[(worker + iteration) % samples.size()];
}

void appendNode(std::ostringstream& result, const std::shared_ptr<md::SyntaxNode>& node, size_t sourceSize) {
    if (!node) throw std::runtime_error("null syntax node");
    const auto range = node->getSourceRange();
    if (range.isValid() && static_cast<size_t>(range.end) > sourceSize) throw std::runtime_error("source range exceeds document");
    const auto append = [&](const std::string& value) { result << value.size() << ':' << value; };
    result << '(' << static_cast<int>(node->getNodeCode()) << ',' << range.start << ',' << range.end << ',' << node->textSourceIsAtomic();
    append(node->getName());
    append(node->stableNodeId());
    append(node->getRawContent());
    for (const auto& attribute : node->mAttributes) { append(attribute.first); append(attribute.second); }
    result << '[';
    for (const auto& child : node->mChildren) {
        if (!child || child->getParent().lock() != node) throw std::runtime_error("incorrect parent ownership");
        appendNode(result, child, sourceSize);
    }
    result << "])";
}

std::string fingerprint(md::MarkdownParser& parser) {
    std::ostringstream result;
    result << parser.sourceContent().size() << ':' << parser.sourceContent();
    appendNode(result, parser.rootNode(), parser.sourceContent().size());
    for (const auto& diagnostic : parser.diagnostics()) {
        result << static_cast<int>(diagnostic.kind) << ',' << diagnostic.sourceRange.start << ',' << diagnostic.sourceRange.end << ':' << diagnostic.message;
    }
    return result.str();
}

std::string shapingFingerprint(md::MarkdownParser& parser, md::FontFallbackRuntime& runtime, size_t worker) {
    std::ostringstream result;
    result << std::hexfloat;
    md::FontFallbackRuntimeOptions options;
    options.shaperOptions.fontSize = static_cast<int>(13 + worker);
    options.fallbackOptions.primaryFont.fontSize = options.shaperOptions.fontSize;
    options.fallbackOptions.fallbackFont.fontSize = options.shaperOptions.fontSize;
    options.fallbackOptions.emojiFont.fontSize = options.shaperOptions.fontSize;
    for (const auto& item : md::buildInlineItems(*parser.rootNode())) {
        if (item.type != md::InlineItemType::TextRun || item.text.empty()) continue;
        const auto shaped = runtime.shapeParagraph(item, options);
        if (shaped.runs.empty() || !shaped.completeTextCoverage) throw std::runtime_error("shaping did not cover this item's text");
        result << shaped.ready << ',' << shaped.bidiSourceMapReady << ',' << shaped.usedFallbackShaping;
        for (const auto& run : shaped.runs) {
            const auto& text = run.shapingResult().shapedRun.text;
            result << text.size() << ':' << text << ',' << run.sourceRange.start << ',' << run.sourceRange.end << ',' << static_cast<int>(run.direction);
            result << ',' << run.shapingResult().shapedRun.advanceX << ',' << run.shapingResult().shapedRun.advanceY;
            for (size_t gi = 0; gi < run.shapingResult().shapedRun.glyphs.size(); ++gi) {
                const auto& glyph = run.shapingResult().shapedRun.glyphs[gi];
                const auto source = run.glyphSourceRange(gi);
                result << '[' << glyph.glyphId << ',' << glyph.xAdvance << ',' << glyph.yAdvance << ',' << glyph.xOffset << ',' << glyph.yOffset
                    << ',' << source.start << ',' << source.end << ']';
            }
            for (size_t ci = 0; ci < run.shapingResult().shapedRun.clusters.size(); ++ci) {
                const auto& cluster = run.shapingResult().shapedRun.clusters[ci];
                const auto source = run.clusterSourceRange(ci);
                result << '{' << cluster.textStart << ',' << cluster.textEnd << ',' << cluster.glyphStart << ',' << cluster.glyphEnd
                    << ',' << source.start << ',' << source.end << '}';
            }
        }
    }
    return result.str();
}

} // namespace

void testParserConcurrency() {
    constexpr size_t workerCount = 8, iterations = 100;
    std::vector<std::vector<std::string>> expected(workerCount);
    std::vector<std::vector<std::string>> expectedShaping(workerCount);
    md::FontFallbackRuntime serialRuntime, sharedRuntime;
    for (size_t worker = 0; worker < workerCount; ++worker) {
        for (size_t iteration = 0; iteration < iterations; ++iteration) {
            md::MarkdownParser parser;
            parser.parse(input(worker, iteration));
            expected[worker].push_back(fingerprint(parser));
            expectedShaping[worker].push_back(shapingFingerprint(parser, serialRuntime, worker));
        }
    }
    std::mutex mutex;
    std::condition_variable condition;
    size_t ready = 0;
    bool start = false;
    std::vector<std::string> failures(workerCount);
    std::vector<std::thread> threads;
    for (size_t worker = 0; worker < workerCount; ++worker) {
        threads.emplace_back([&, worker] {
            {
                std::unique_lock<std::mutex> lock(mutex);
                ++ready;
                condition.notify_all();
                condition.wait(lock, [&] { return start; });
            }
            try {
                md::MarkdownParser parser;
                size_t callbacks = 0;
                parser.setParseErrorCallback([&](const std::string&) { ++callbacks; });
                const auto limits = parser.limits();
                for (size_t iteration = 0; iteration < iterations; ++iteration) {
                    if (iteration % 7 == 0) {
                        const size_t before = callbacks;
                        parser.parse(std::string(1, static_cast<char>(0xff)));
                        if (callbacks != before + 1 || parser.diagnostics().empty()) throw std::runtime_error("invalid UTF-8 was not isolated");
                    }
                    if (iteration % 11 == 0) {
                        auto restricted = limits;
                        restricted.maxInputBytes = 8;
                        parser.setLimits(restricted);
                        parser.parse(input(worker, iteration));
                        if (!parser.budgetExceeded()) throw std::runtime_error("parser limit was not isolated");
                        parser.setLimits(limits);
                    }
                    parser.parse(input(worker, iteration));
                    if (parser.budgetExceeded() || fingerprint(parser) != expected[worker][iteration]) throw std::runtime_error("parallel parse differs from serial baseline");
                    if (shapingFingerprint(parser, sharedRuntime, worker) != expectedShaping[worker][iteration]) throw std::runtime_error("shared fallback shaping cache differs from serial baseline");
                }
            } catch (const std::exception& error) {
                failures[worker] = error.what();
            } catch (...) {
                failures[worker] = "unknown exception";
            }
        });
    }
    bool allReady;
    {
        std::unique_lock<std::mutex> lock(mutex);
        allReady = condition.wait_for(lock, std::chrono::seconds(15), [&] { return ready == workerCount; });
        start = true;
    }
    condition.notify_all();
    for (auto& thread : threads) thread.join();
    if (!allReady) throw std::runtime_error("workers did not reach the start barrier");
    for (size_t worker = 0; worker < workerCount; ++worker) {
        if (!failures[worker].empty()) throw std::runtime_error("worker " + std::to_string(worker) + ": " + failures[worker]);
    }
#if defined(DEBUG) && DEBUG
    if (sharedRuntime.stats().shapingHits == 0) throw std::runtime_error("shared shaping cache was not exercised");
#else
    if (sharedRuntime.stats().shapingHits != 0) throw std::runtime_error("Release collected shared shaping cache diagnostics");
#endif
    std::cout << "parallel parser: 8 threads, 800 documents, serial AST/source/identity comparison and error recovery passed\n";
    std::cout << "shared fallback shaping runtime: glyph positions/source mapping match serial baseline; shaping cache hits=" << sharedRuntime.stats().shapingHits << '\n';
}
