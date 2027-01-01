//
//  StreamFallbackReuseTest.cpp
//  Markline
//
//  Created by tsuijunxi on 12/24/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableFontCollection.h"
#include "PortablePlatform.h"
#include "PortablePaintList.h"
#include "RenderDocumentBuilder.h"
#include "RenderDocument.h"
#include "RenderStorageAudit.h"
#include "BlockContainerMountSpec.h"
#include "RenderNode.h"
#include "ContainerRenderNode.h"
#include "LeafRenderNode.h"
#include "CodeBlockRenderNode.h"
#include "RenderNodeLayoutSupport.h"
#include "FriBidiResolver.h"
#include "SyntaxTree.h"
#include "CodeSyntaxHighlighter.h"
#include "ParagraphRenderNode.h"
#include "ParagraphFragmentBuilder.h"
#include "StreamDocumentBuildContext.h"
#include "StreamRenderSession.h"
#include "TextGeometry.h"
#include "SyntaxNode.h"
#include "MLBuildParam.h"
#include "CustomElementSyntaxNode.h"
#include "Graphics2D.h"
#include "ResourceSizeRegistry.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <thread>

using namespace md;
namespace {

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

bool close(double a, double b) { return std::abs(a - b) < 0.0001; }

bool sameRect(const FrameRect& a, const FrameRect& b) {
    return close(a.x, b.x) && close(a.y, b.y) && close(a.width, b.width) && close(a.height, b.height);
}

struct Fixture {
    std::shared_ptr<const PortableFontCollection> fonts;
    std::shared_ptr<MLBuildParam> param = std::make_shared<MLBuildParam>();
    std::shared_ptr<RenderDocumentBuilder> builder;
    std::shared_ptr<ParagraphLayoutRuntime> runtime;
    StreamRenderSession session;
    std::string buildError;
    std::shared_ptr<MarkdownLayoutStyle> style;
    CustomNodeFactory customFactory;
    std::shared_ptr<const CustomElementRegistrySnapshot> elements;
    std::unique_ptr<StreamDocumentBuildContext> context;

    Fixture(std::shared_ptr<const PortableFontCollection> collection, bool reuse = true, bool math = false)
        : fonts(std::move(collection)) {
        param->maxWidth = 320; param->fontSize = 16; param->fontName = fonts->primaryFamily();
        builder = std::make_shared<RenderDocumentBuilder>(param);
        builder->callback = [this](const std::string& message) { buildError = message; };
        MarkdownExtensionOptions extensions;
        extensions.overrides.push_back({MarkdownExtensionId::LatexMathSpans, math});
        builder->setExtensionOptions(extensions);
        runtime = fonts->createLayoutRuntime(16);
        context.reset(new StreamDocumentBuildContext(builder, runtime, {}, {}, reuse, true));
    }

    StreamPreparedDocument prepare(const std::string& source, bool finish = false) {
        session.replace(source);
        const auto request = finish ? session.finish() : session.latestRequest(session.revision());
        auto result = context->prepare(source, request.revision(), session);
        if (!result.document) throw std::runtime_error("stream build failed at " + std::to_string(source.size()) + ": " + buildError);
        return result;
    }

    std::shared_ptr<RenderDocument> full(const std::string& source, int64_t end) {
        RenderDocumentBuilder reference(param);
        if (style) reference.setLayoutStyle(*style);
        MarkdownExtensionOptions extensions;
        extensions.overrides = builder->parserExtensions().registry.states;
        extensions.allowedCustomHtmlTags = builder->parserExtensions().allowedCustomHtmlTags;
        reference.setExtensionOptions(extensions);
        if (customFactory) reference.setCustomNodeFactory(customFactory);
        if (elements) reference.setCustomElementRegistry(elements);
        reference.setParagraphLayoutRuntime(fonts->createLayoutRuntime(static_cast<int>(param->fontSize)));
        auto document = reference.build(source, end < 0 ? std::string::npos : static_cast<size_t>(end));
        check(document != nullptr, "full build failed");
        return document;
    }
};

// Compare public geometry and interaction inputs, not transaction identity or
// fragment batching. A retained paragraph may legitimately batch glyphs differently.
void sameDocument(const std::shared_ptr<RenderDocument>& actual, const std::shared_ptr<RenderDocument>& expected) {
    check(actual->getRawContent() == expected->getRawContent(), "visible text differs");
    check(actual->getSourceContent() == expected->getSourceContent(), "source differs");
    check(actual->getDocumentHeight() == expected->getDocumentHeight(), "height differs");
    check(actual->getDocumentWidth() == expected->getDocumentWidth(), "width differs");
    const auto a = actual->getRenderTree()->renderSnapshot(), b = expected->getRenderTree()->renderSnapshot();
    const auto au = textgeometry::collectUnits(*a, INFINITY, true), bu = textgeometry::collectUnits(*b, INFINITY, true);
    check(au.size() == bu.size(), "selection unit count differs");
    for (size_t i = 0; i < au.size(); ++i) {
        check(au[i].text == bu[i].text && sameRect(au[i].rect, bu[i].rect), "text/line geometry differs");
        check(au[i].sourceRange.start == bu[i].sourceRange.start && au[i].sourceRange.end == bu[i].sourceRange.end,
            "selection source mapping differs");
        check(au[i].direction == bu[i].direction && au[i].attachment == bu[i].attachment, "text kind differs");
    }
    for (const auto& region : b->interactionRegions()) {
        const double x = region.rect.x + region.rect.width / 2, y = region.rect.y + region.rect.height / 2;
        const auto aa = actual->createActivateEvent(x, y), ba = expected->createActivateEvent(x, y);
        check(bool(aa) == bool(ba), "activation availability differs");
        if (aa) check(aa->target().role() == ba->target().role() && aa->target().url() == ba->target().url(),
            "activation target differs");
    }
    const auto ah = actual->getHeadings(), bh = expected->getHeadings();
    check(ah.size() == bh.size(), "heading count differs");
    for (size_t i = 0; i < ah.size(); ++i)
        check(ah[i].title == bh[i].title && ah[i].level == bh[i].level && sameRect(ah[i].rect, bh[i].rect), "heading differs");
    const auto selectionA = actual->createSelectAllEvent(), selectionB = expected->createSelectAllEvent();
    check(bool(selectionA) == bool(selectionB), "selection availability differs");
    if (selectionA) check(selectionA->selectedText() == selectionB->selectedText(), "selected text differs");
    check(a->blockContainerPlacements().size() == b->blockContainerPlacements().size(), "overflow host count differs");
    for (size_t i = 0; i < a->blockContainerPlacements().size(); ++i) {
        const auto& x = a->blockContainerPlacements()[i]; const auto& y = b->blockContainerPlacements()[i];
        check(x.kind == y.kind && sameRect(x.viewport, y.viewport) && sameRect(x.content, y.content), "overflow geometry differs");
    }
    const auto total = expected->playbackFrame(INFINITY).total;
    for (double p : {0.0, 1.0, total / 3, total / 2, total - 1, total}) {
        const auto x = actual->playbackFrame(p), y = expected->playbackFrame(p);
        check(close(x.total, y.total) && x.complete == y.complete && x.sourceEnd == y.sourceEnd && x.text == y.text,
            "playback content/resume differs");
        check(x.clips.size() == y.clips.size() && x.chromeClips.size() == y.chromeClips.size(), "playback clips differ");
        for (size_t i = 0; i < x.clips.size(); ++i) check(sameRect(x.clips[i], y.clips[i]), "playback clip geometry differs");
        for (size_t i = 0; i < x.chromeClips.size(); ++i) check(sameRect(x.chromeClips[i], y.chromeClips[i]), "playback chrome geometry differs");
        check(x.activeBlockContainerId == y.activeBlockContainerId && x.hasTrailingCaret == y.hasTrailingCaret, "playback host/caret differs");
        if (x.hasTrailingCaret) check(sameRect(x.trailingCaret, y.trailingCaret), "playback caret geometry differs");
    }
}

void samePaint(const std::shared_ptr<RenderDocument>& a, const std::shared_ptr<RenderDocument>& b,
    const std::shared_ptr<const PortableFontCollection>& fonts) {
    auto x = PortablePaintList::create(a->renderPlan(), fonts, 0xff17202a);
    auto y = PortablePaintList::create(b->renderPlan(), fonts, 0xff17202a);
    check(x && y && x->items.size() == y->items.size(), "paint item count differs");
    for (size_t i = 0; i < x->items.size(); ++i) {
        const auto& p = x->items[i]; const auto& q = y->items[i];
        check(p.kind == q.kind && p.argb == q.argb && close(p.x,q.x) && close(p.y,q.y) && close(p.width,q.width) &&
            close(p.height,q.height) && close(p.origin_x,q.origin_x) && close(p.origin_y,q.origin_y) &&
            close(p.scale_x,q.scale_x) && close(p.scale_y,q.scale_y) && close(p.skew_x,q.skew_x) &&
            close(p.radius_x,q.radius_x) && close(p.radius_y,q.radius_y) && close(p.stroke_width,q.stroke_width), "paint geometry/color differs");
        if (p.kind != MARKLINE_PAINT_RECT) {
            check(p.resource_index < x->resources.size() && q.resource_index < y->resources.size(), "paint resource missing");
            const auto& ar = x->resources[p.resource_index]; const auto& br = y->resources[q.resource_index];
            // Independent builds can allocate distinct buffers for identical bitmap glyphs.
            const bool sameBitmap = ar.png == br.png || (ar.png && br.png && *ar.png == *br.png);
            check(sameBitmap && ar.commands.size() == br.commands.size(), "glyph/image resource differs");
            for (size_t c = 0; c < ar.commands.size(); ++c) {
                const auto& ap = ar.commands[c]; const auto& bp = br.commands[c];
                check(ap.verb == bp.verb && close(ap.x1,bp.x1) && close(ap.y1,bp.y1) && close(ap.x2,bp.x2) &&
                    close(ap.y2,bp.y2) && close(ap.x3,bp.x3) && close(ap.y3,bp.y3), "glyph outline differs");
            }
        }
    }
}

void verify(Fixture& f, const StreamPreparedDocument& prepared, bool paint = false) {
    auto full = f.full(prepared.parsedDocument.content, prepared.document->getPresentationSourceEnd());
    sameDocument(prepared.document, full);
    if (paint) samePaint(prepared.document, full, f.fonts);
}

void fragmentDataContracts() {
    FrameRenderItem old;
    old.setInteractionData("owner", "action", "x", "label", "resource");
    old.containerIdentity = std::make_shared<const std::string>("host");
    auto copy = old;
    check(&old.interactionData() == &copy.interactionData(), "interaction payload copied");
    copy.setAccessibilityLabel("updated");
    check(old.interactionData().accessibilityLabel == "label" && !old.sameInteractionData(copy),
          "changing label affected retained copy");
    check(copy.interactionData().url == "action" && copy.interactionData().imageResourceId == "resource" &&
          copy.interactionData().taskMark == "x" && copy.interactionData().interactionOwnerId == "owner",
          "changing label lost interaction data");
    old = {};
    check(copy.blockContainerId() == "host", "detached fragment lost container");
    copy.setInteractionData({}, {}, {});
    check(copy.sameInteractionData(old), "cleared payload should be empty");
}

void sharedFragmentContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    {
        SnapshotBlocks<FrameRenderItem> base, revision, shifted;
        for (size_t i = 0; i < 384; i += 8) {
            std::vector<FrameRenderItem> cells(8);
            cells.front().nodeId = static_cast<int>(i);
            base.append(std::move(cells));
        }
        base.freeze();
        for (size_t i = 0; i < 296; i += 8)
            check(revision.share(base, i, i + 8), "lost small shared run");
        check(revision.sharesIndexPage(base, 0, 128) && revision.sharesIndexPage(base, 128, 128),
              "contiguous runs copied complete index pages");
        revision.edit(144).nodeId = 1000;
        revision.append(std::vector<FrameRenderItem>(1));
        revision.freeze();
        check(revision.sharesIndexPage(base, 0, 128) && !revision.sharesIndexPage(base, 128, 128) &&
              !revision.sharesIndexPage(base, 256, 8) && revision.size() == 297 &&
              revision.iteratorAt(144)->nodeId == 1000 && base[144].nodeId == 144 &&
              &revision[295] == &base[295], "index page edit or tail isolation failed");
        check(shifted.share(base, 0, 8) && shifted.share(base, 16, 288), "shifted index rejected");
        shifted.freeze();
        check(!shifted.sharesIndexPage(base, 0, 128) && &shifted.back() == &base[287] &&
              &*shifted.iteratorAt(8) == &base[16] && std::distance(shifted.begin(), shifted.end()) == 280,
              "shifted tail borrowed unrelated slots");
    }
    {
        SnapshotBlocks<LayoutNodeRecord> base, next;
        std::vector<LayoutNodeRecord> records(300);
        for (size_t i = 0; i < records.size(); ++i) records[i].nodeId = static_cast<int>(i + 1);
        auto frozen = std::make_shared<const std::vector<LayoutNodeRecord>>(std::move(records));
        for (auto* version : {&base, &next}) {
            std::vector<LayoutNodeRecord> root(1);
            root.front().nodeId = 0;
            version->append(std::move(root));
            version->appendFrozen(frozen, version == &base ? nullptr : &base);
            version->freeze();
        }
        check(!next.sharesIndexPage(base, 0, 128) && next.sharesIndexPage(base, 128, 128) &&
              &next.front() != &base.front() && &next.back() == &base.back(), "fresh root masked shared nodes");
        next.visitRuns([](const auto& metrics, size_t first, size_t) {
            check(metrics.consecutive && static_cast<size_t>(metrics.firstId) == first && !metrics.hasInteractions,
                  "frozen node metrics mismatch");
        });
    }
    SnapshotBlocks<FrameRenderItem> old, next;
    std::vector<FrameRenderItem> seed(2);
    seed[1].nodeId = 19;
    old.append(std::move(seed));
    old.freeze();
    check(!next.share(old, 0, 1), "accepted a partial block");
    check(next.share(old, 0, 2) && &next[1] == &old[1], "missed frozen block");
    next.edit(1).nodeId = 25;
    next.freeze();
    check(old[1].nodeId == 19 && next[1].nodeId == 25 && &old[0] != &next[0], "edited a shared block");

    Fixture f(fonts);
    f.builder->setPrefersSplitPlan(true);
    f.param->maxWidth = 135;
    const std::string source = "~~~cpp\nint a = 123456789;\n~~~\n\n| one | two |\n|---|---|\n| 123456789 | 123456789 |\n\nTail";
    auto first = f.prepare(source);
    check(f.context->commit(first), "first snapshot not committed");
    auto prior = first.document->getRenderTree()->renderSnapshot();
    std::weak_ptr<const RenderSnapshot> weak = prior;
    auto second = f.prepare(source + " grows");
    check(f.context->commit(second), "second snapshot not committed");
    auto current = second.document->getRenderTree()->renderSnapshot();
    size_t shared = 0;
    for (size_t i = 0; i < std::min(prior->fragments().size(), current->fragments().size()); ++i)
        if (&prior->fragments()[i] == &current->fragments()[i]) ++shared;
    check(shared > 0, "stable host copied its fragments");
    const auto before = first.document->getRenderTree()->layoutRoot()->children();
    const auto after = second.document->getRenderTree()->layoutRoot()->children();
    for (size_t i : {size_t(0), size_t(1)}) {
        check(before[i] != after[i] && before[i]->hasFrozenBlock() && after[i]->hasFrozenBlock(),
              "expected independent code/table placement shells");
        check(before[i]->children().front() == after[i]->children().front(), "copied immutable descendants");
        check(&prior->nodes()[before[i]->nodeId()] == &current->nodes()[after[i]->nodeId()], "copied node records");
        auto mutableCopy = after[i]->clone();
        check(!mutableCopy->hasFrozenBlock() && mutableCopy->children().front() != before[i]->children().front(),
              "ordinary clone exposed frozen nodes");
    }
    std::weak_ptr<const RenderNode> oldRoot = first.document->getRenderTree()->layoutRoot();
    first = {};
    prior.reset();
    check(weak.expired() && oldRoot.expired(), "shared block retained the prior tree or snapshot");
    verify(f, second, true);
    f.param->maxWidth = 175;
    auto changed = f.prepare(source + " grows again");
    verify(f, changed, true);
    f.param->maxWidth = 135;
    verify(f, second, true);
}

void growingFenceSyntaxContracts() {
    using namespace md::adapters;
    const std::string query = "(primitive_type) @type (number_literal) @number (comment) @comment "
                              "(string_literal) @string (function_declarator declarator: (identifier) @function)";
    for (auto language : {SyntaxLanguage::C, SyntaxLanguage::Cpp}) {
        SyntaxTree incremental(language), reference(language);
        const std::string prefix = "int a = 1;\nint b = 2;\n";
        const std::string source = prefix + "/* a\nb */\nconst char *s = \"test\";\nint f(int x) {\nreturn x + 12;\n}\n";
        auto compare = [&](const std::string& text, const std::string& pattern) {
            const auto actual = incremental.update(text, pattern, QueryScope::IndependentDeclarations);
            const auto expected = reference.parse(text, pattern);
            check(actual.size() == expected.size(), "incremental capture count changed");
            for (size_t i = 0; i < actual.size(); ++i) {
                check(actual[i].startByte == expected[i].startByte && actual[i].endByte == expected[i].endByte &&
                      actual[i].captureName == expected[i].captureName, "incremental syntax capture changed");
            }
        };
        for (size_t n = 0; n <= source.size(); ++n) {
            auto partial = source.substr(0, n);
            if (n && partial.back() != '\n') partial += '\n';
            compare(partial, query);
        }
        compare(source + "int q = 45;", "(number_literal) @constant");
        compare(source + "int q = 46;", query);
        compare(prefix, query);
        compare(prefix + "int c = 30;\n", query);
        std::string many;
        for (int n = 0; n < 900; ++n) many += "int value = 1;\r\n";
        compare(many, query);
        compare(many + " \t\n/* changes", query);
        compare(many + " \t\n/* changes */ int z = 4;\n", query);
        compare("", query);
    }

    for (const std::string language : {"c", "cpp"}) {
        // Exceed both the capture cache and the lazy grammar's small-text cache.
        std::string stable;
        for (int n = 0; n < 1100; ++n) stable += "int value = 1;\r\n";
        CodeHighlightWindow first;
        first.currentText = std::make_shared<const std::string>(stable + "int tail = 12;\n");
        const auto initial = CodeSyntaxHighlighter::tokens(language, *first.currentText, &first);
        if (initial.empty()) continue; // Builds without the optional grammar.
        CodeHighlightWindow next;
        next.previousText = first.currentText;
        next.currentText = std::make_shared<const std::string>(*first.currentText + "int added = 3;\n");
        next.byteOffset = stable.size();
        next.lineOffset = 1100;
        const auto tail = CodeSyntaxHighlighter::tokens(language, *next.currentText, &next);
        check(next.prefixReused && !tail.empty(), "stable syntax pages were not reused");
        const auto full = CodeSyntaxHighlighter::tokens(language, *next.currentText);
        size_t index = 0;
        for (const auto& token : full) {
            if (token.line < next.lineOffset) continue;
            check(index < tail.size(), "missing suffix token");
            const auto& actual = tail[index++];
            check(actual.line == token.line && actual.kind == token.kind &&
                  actual.startColumn == token.startColumn && actual.endColumn == token.endColumn &&
                  actual.sourceRange.start == token.sourceRange.start && actual.sourceRange.end == token.sourceRange.end,
                  "suffix highlighting lost absolute offsets");
        }
        check(index == tail.size() && full.size() > tail.size(), "partial capture leaked into full query");
        next.previousText = next.currentText;
        next.currentText = std::make_shared<const std::string>(*next.previousText + "int last = 4;\n");
        const auto fallback = CodeSyntaxHighlighter::tokens(language, *next.currentText, &next);
        check(!next.prefixReused && !fallback.empty() && fallback.front().line == 0,
              "unrelated parser publication reused an old prefix");
    }
    for (const std::string text : {"", "123+!?", "123abc", "abc אב", "12 אב", "أ hello", "\u2067abc\u2069 אב"}) {
        CodeBlockRenderNode block;
        auto line = std::make_unique<CodeLineRenderNode>();
        line->setText(text);
        block.appendChild(std::move(line));
        LayoutEnvironment environment;
        check(RenderNodeLayoutSupport::resolvesRightToLeft(block, environment) ==
              (FriBidiResolver().resolve(text).baseDirection == TextDirection::RightToLeft), "code block direction changed");
        environment.rtl = true;
        check(RenderNodeLayoutSupport::resolvesRightToLeft(block, environment), "forced RTL ignored");
    }
}

void growingBlockContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    Fixture f(fonts);
    f.builder->setPrefersSplitPlan(true);
    f.param->maxWidth = 346;
    auto block = [](const StreamPreparedDocument& version) {
        return version.document->getRenderTree()->layoutRoot()->children().front();
    };
    auto firstCell = [&](const StreamPreparedDocument& version) {
        return block(version)->children()[1]->children()[0]->children()[0]->children()[0];
    };
    const std::string table = "| x | y |\n|---|---|\n| hello | world |\n| a | b |\n";
    auto prior = f.prepare(table);
    check(f.context->commit(prior), "table not committed");
    // A playback reader can hold the prior publication as the writer builds
    // new rows. Read the published data without touching the mutable fixture.
    const auto snapshot = prior.document->getRenderTree()->renderSnapshot();
    auto reader = std::async(std::launch::async, [snapshot] {
        size_t total = 0;
        for (int pass = 0; pass < 128; ++pass) {
            size_t sum = 0;
            for (const auto& item : snapshot->fragments())
                sum += item.textData().text.size() + item.nodeId;
            for (const auto& node : snapshot->nodes()) sum += node.stableNodeId.size();
            if (pass && sum != total) return false;
            total = sum;
            std::this_thread::yield();
        }
        return total != 0;
    });
    auto grown = f.prepare(table + "| new | tail |\n");
    check(firstCell(prior)->paragraphTransaction() &&
          firstCell(prior)->paragraphTransaction() == firstCell(grown)->paragraphTransaction(),
          "unchanged cell was measured again");
    check(block(grown)->children()[1]->children()[0]->reusesCommittedLayout(), "stable row laid out again");
    check(reader.get(), "old snapshot mutated during table growth");
    verify(f, grown, true);
    check(grown.reuse.baseRevision == prior.revision && grown.reuse.revision == grown.revision &&
          !grown.reuse.layoutInvalidated && !grown.reuse.paintInvalidated, "incorrect table delta");
    check(f.context->commit(grown), "table update not committed");
    for (const auto& edit : {std::string(table).replace(table.find("hello"), 5, "jello"),
                             std::string(table).replace(table.find("---"), 3, "--:"),
                             std::string(table).replace(table.find("hello"), 5, "[hello](url)")}) {
        auto changed = f.prepare(edit);
        check(firstCell(grown)->paragraphTransaction() != firstCell(changed)->paragraphTransaction(),
              "changed cell reused stale measurement");
        verify(f, changed, true);
    }
    auto wider = f.prepare(table + "| new | tail |\n| a much longer entry changing column widths | y |\n");
    check(!block(wider)->children()[1]->children()[0]->reusesCommittedLayout(), "resized columns kept old row geometry");
    verify(f, wider, true);
    check(f.context->commit(wider), "wide tail not committed");
    auto shrunk = f.prepare(table + "| new | tail |\n| x | y |\n");
    verify(f, shrunk, true);
    check(f.context->commit(shrunk), "narrowed tail not committed");
    auto extended = f.prepare(table + "| new | tail |\n| x | y |\n| z | another wide cell |\n");
    verify(f, extended, true);
    verify(f, wider, true);
    f.param->maxWidth = 68;
    auto narrow = f.prepare(table + "| long text that wraps | more |\n");
    check(narrow.reuse.layoutInvalidated && narrow.reuse.paintInvalidated &&
          narrow.reuse.playbackBlockLimit() == 0, "resized table retained playback range");
    check(firstCell(grown)->paragraphTransaction() != firstCell(narrow)->paragraphTransaction(),
          "width change reused stale measurement");
    verify(f, narrow, true);
    f.param->maxWidth = 346;
    verify(f, prior, true);
    const std::string code = "~~~cpp\nint a = 1;\nint b = 2;\n";
    auto open = f.prepare(code);
    check(f.context->commit(open), "fence not committed");
    const auto& oldItems = block(open)->localRenderItems();
    auto more = f.prepare(code + "3\n4\n5\n6\n7\n8\n9\n10\n");
    const auto& newItems = block(more)->localRenderItems();
    check(oldItems.size() > 1 && newItems.size() > 10 && &oldItems[1].textData() == &newItems[1].textData(),
          "number paint copied during fence growth");
    verify(f, more, true);
    verify(f, open, true);
}

void stableIdGrowthContracts() {
    auto root = std::make_unique<ContainerRenderNode>();
    root->setStableNodeId("root");
    for (size_t i = 0; i < 256; ++i) {
        auto child = std::make_unique<LeafRenderNode>();
        // Force duplicate IDs, generated IDs, a fallback collision and resizes.
        if (i == 0) child->setStableNodeId("root/render-2");
        else if (i % 2 == 1) child->setStableNodeId("root");
        root->appendChild(std::move(child));
    }
    const auto tree = RenderTree::build(std::move(root));
    check(tree && tree->layoutRoot(), "missing indexed tree");
    const auto children = tree->layoutRoot()->children();
    check(children.size() == 256, "identity pass dropped children");
    for (size_t i = 0; i < children.size(); ++i) {
        auto expected = i == 0 ? std::string("root/render-2") : "root/render-" + std::to_string(i);
        if (i == 2) expected += "-3";
        check(children[i]->stableNodeId() == expected, "unstable generated identity");
    }
}

void projectionReuseContracts(const std::shared_ptr<const PortableFontCollection>& fonts, bool systemFonts) {
    for (bool wrap : {false, true}) {
        Fixture f(fonts);
        f.style = std::make_shared<MarkdownLayoutStyle>();
        f.style->wrapsCodeBlockLines = wrap;
        f.style->showsCodeBlockLineNumbers = true;
        f.builder->setLayoutStyle(*f.style);
        f.param->maxWidth = 165;
        const auto submit = [&](const std::string& source, bool expectReuse, bool expectMiss = false) {
            auto next = f.prepare(source);
            auto reference = f.full(source, next.document->getPresentationSourceEnd());
            sameDocument(next.document, reference);
            samePaint(next.document, reference, fonts);
            const auto& a = next.document->getRenderTree()->queryIndex();
            const auto& b = reference->getRenderTree()->queryIndex();
            check(a.size() == b.size(), "code/table fragment count changed");
            for (size_t i = 0; i < a.size(); ++i) {
                const auto& x = a[i];
                const auto& y = b[i];
                check(x.id == y.id && x.nodeId == y.nodeId && x.parentId == y.parentId &&
                      x.paintOrder == y.paintOrder && x.stableNodeId == y.stableNodeId &&
                      x.blockContainerId() == y.blockContainerId() && x.foregroundRGBA == y.foregroundRGBA &&
                      x.codeTokenKind == y.codeTokenKind && x.interactionTargetId == y.interactionTargetId &&
                      x.textData().text == y.textData().text && sameRect(x.rect, y.rect), "stale code/table fragment");
                check(bool(x.markdownRegion) == bool(y.markdownRegion) &&
                    (!x.markdownRegion || x.markdownRegion->source == y.markdownRegion->source), "stale copy source");
            }
#if defined(DEBUG) && DEBUG
            if (expectReuse) check(next.profile.metrics.reusedBlockProjectionCount > 0, "projection was not reused");
            if (expectMiss) check(next.profile.metrics.reusedBlockProjectionCount == 0, "incompatible projection was reused");
#endif
            check(f.context->commit(next), "projection baseline commit failed");
        };
        std::string code = "~~~cpp\nint a = 42; // a long line that wraps\n\tint b = 20;\n";
        submit(code, false, true);
        // The single-font Roboto test fixture has no CJK glyphs.
        code += systemFonts ? "// 中文 é\r\n" : "// cafe\r\n";
        code += "\nint c = a + b;\n";
        submit(code, true);
        code += "/* highlight\nmore\n";
        submit(code, false);
        code += "end */\nint d = 5;\nint e = 6;\n";
        submit(code, false); // line-number gutter widens
        code += "~~~\n\n| title | value |\n|---|---|\n| [link](https://example.test) | 12 |\n\nTail";
        submit(code, false);
        submit(code + " grows.", true);
        f.param->maxWidth = 240;
        submit(code + " width.", false, true);
        f.style->codeTokenColors[0] ^= 0x0000ffff;
        f.builder->setLayoutStyle(*f.style);
        submit(code + " color.", false, true);
        submit("Intro.\n\n" + code + " moved.", false);
    }
}

void checkSplitPlans(const std::shared_ptr<RenderDocument>& doc) {
    const auto current = doc->presentationSnapshot();
    if (current->plan) return;
    const auto full = doc->renderPlan();
    check(full && full->validate().ready() && current->documentGeneration() == full->documentGeneration, "invalid combined plan");
    const auto split = BlockContainerPlanner::split(*full);
    const auto compare = [&doc](const RenderPlan& a, const RenderPlan& b) {
        check(a.commands.size() == b.commands.size() && a.directCommandCount == b.directCommandCount &&
              a.layoutWidth == b.layoutWidth && a.fontName == b.fontName && a.fontSize == b.fontSize &&
              a.documentGeneration == b.documentGeneration && a.validate().ready(), "split plan differs");
        for (size_t i = 0; i < a.commands.size(); ++i) {
            const auto& x = a.commands[i];
            const auto& y = b.commands[i];
            check(x.type == y.type && x.frameType == y.frameType && x.fragmentId == y.fragmentId &&
                  x.blockContainerId == y.blockContainerId && x.payload.semantic == y.payload.semantic &&
                  sameRect(x.payload.rect, y.payload.rect) && sameRect(x.payload.visibleRect, y.payload.visibleRect) &&
                  x.payload.clippedByViewport == y.payload.clippedByViewport && x.payload.baseline == y.payload.baseline &&
                  x.payload.retainedGlyphRun == y.payload.retainedGlyphRun && x.payload.glyphOffsetX == y.payload.glyphOffsetX &&
                  x.payload.glyphOffsetY == y.payload.glyphOffsetY, "split command differs");
            if (x.payload.resourceSizing && !x.payload.resourceSizing->resourceId.empty())
                check(doc->usesResource(x.payload.resourceSizing->resourceId), "split resource lost");
        }
    };
    compare(*doc->getMainRenderPlan(), split.mainPlan);
    check(current->blockContainers->containers.size() == split.containers.size(), "wrong host count");
    for (size_t i = 0; i < split.containers.size(); ++i) {
        const auto& host = split.containers[i];
        check(current->blockContainers->containers[i].spec.identifier == host.spec.identifier, "wrong host order");
        compare(*doc->getBlockContainerRenderPlan(i, false), host.renderPlan);
        compare(*doc->getBlockContainerRenderPlan(i, true), host.pinnedPlan);
    }
}

void checkPlaybackBounds(const RenderPlan& plan) {
    FrameRect extent;
    check(!RenderPlan(plan).indexedPaintBounds(extent), "mutable copy borrowed frozen bounds");
    bool found = false;
    FrameRect expected;
    for (size_t i = 0; i < plan.commands.size(); ++i) {
        const auto& command = plan.commands.publishedAt(i);
        if (command.type == FrameRenderCommandType::DrawCustomView) {
            check(!plan.indexedPaintBounds(extent), "native attachment was clipped to raster bounds");
            return;
        }
        const auto rect = command.paintBounds();
        if (rect.width <= 0 || rect.height <= 0) continue;
        if (!found) {
            found = true;
            expected = rect;
            continue;
        }
        const double left = std::min(expected.x, rect.x), top = std::min(expected.y, rect.y);
        expected = {left, top, std::max(expected.x + expected.width, rect.x + rect.width) - left,
                    std::max(expected.y + expected.height, rect.y + rect.height) - top};
    }
    check(plan.indexedPaintBounds(extent) == found && (!found || sameRect(extent, expected)),
          "index bounds disagree with playback command ink");
}

void playbackStorageContracts(const std::shared_ptr<RenderDocument>& document) {
    auto display = document->displayCopy();
    const auto frame = display->playbackFrame(INFINITY);
    for (bool pinned : {false, true}) {
        const auto source = display->getBlockContainerRenderPlan(0, pinned);
        for (auto layer : {BlockPaintLayer::Background, BlockPaintLayer::Foreground}) {
            const auto filtered = display->getBlockContainerPlaybackPlan(0, pinned, layer);
            const auto copied = BlockContainerPlanner::playbackLayer(*source, layer);
            check(filtered && filtered->commands.size() == copied.commands.size() &&
                  filtered->directCommandCount == copied.directCommandCount, "playback layer counts");
            checkPlaybackBounds(*filtered);
            if (!filtered->commands.empty() && filtered->commands.size() < source->commands.size()) {
                const size_t last = filtered->commands.size() - 1;
                auto part = filtered->recordingSlice(last, 1, {});
                check(part && !part->sourceRenderSnapshot &&
                      &part->commands.publishedAt(0) == &filtered->commands.publishedAt(last),
                      "filtered page copied its command");
                auto nested = part->recordingSlice(0, 1, {});
                std::weak_ptr<const RenderPlan> weak = part;
                part.reset();
                check(weak.expired() && &nested->commands.publishedAt(0) == &filtered->commands.publishedAt(last),
                      "nested page retained its predecessor");
            }
            const auto recording = display->getBlockContainerRecordingPlan(0, pinned, layer);
            check(recording && !recording->sourceRenderSnapshot && recording->validationForPaint().ready() &&
                  recording->commands.size() == copied.commands.size(), "recording layer validation");
            for (const FrameRect& clip : {FrameRect{0, 0, 120, 60}, FrameRect{-1000, -1000, 10000, 10000}}) {
                std::vector<const FrameRenderCommand*> expected;
                filtered->visitVisibleCommands(clip, [&](const FrameRenderCommand& cmd) { expected.push_back(&cmd); });
                size_t pos = 0;
                recording->visitVisibleCommands(clip, [&](const FrameRenderCommand& cmd) {
                    check(pos < expected.size() && expected[pos] == &cmd, "recording copied or reordered a clipped command");
                    ++pos;
                });
                check(pos == expected.size(), "incomplete recording clip");
            }
            size_t cursor = 0;
            for (size_t i = 0; i < filtered->commands.size(); ++i) {
                const auto& item = filtered->commands.publishedAt(i);
                while (cursor < source->commands.size() && &source->commands.publishedAt(cursor) != &item) ++cursor;
                check(cursor < source->commands.size() && item.fragmentId == copied.commands.publishedAt(i).fragmentId,
                      "playback command copied or reordered");
                ++cursor;
            }
            if (filtered->commands.empty()) continue;
            auto reader = std::async(std::launch::async, [filtered] { return filtered->commands.data(); });
            display->discardPlaybackCaches();
            check(reader.get() == filtered->commands.data(), "layer cache invalidated a reader");
            auto editable = filtered->commands;
            const auto id = filtered->commands.publishedAt(0).fragmentId;
            editable[0].fragmentId = id + 1;
            check(filtered->commands.publishedAt(0).fragmentId == id, "copy mutated published layer");
        }
    }
    const auto replay = display->playbackFrame(INFINITY);
    check(replay.complete && replay.text == frame.text && replay.sourceEnd == frame.sourceEnd &&
          replay.total == frame.total, "replay changed after releasing playback caches");
}

void projectedFrameContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    Fixture f(fonts);
    f.builder->setPrefersSplitPlan(true);
    const std::string source = "[link](https://example.org) **bold** and words that wrap onto another line.\n\n"
                               "~~~cpp\nint value = 42;\nint x";
    auto before = f.prepare(source);
    const auto root = before.document->getRenderTree()->layoutRoot();
    const auto code = root->children().back();
    const auto* line = code->children().front()->paragraphTransaction();
    const auto* prose = root->children().front()->paragraphTransaction();
    const auto* tail = code->children().back()->paragraphTransaction();
    check(tail && !tail->inlineFramesReleased, "incomplete code line compacted");
    for (const auto* tx : {line, prose}) {
        check(tx && tx->ready() && tx->inlineFramesReleased, "stable transaction not compacted");
        for (const auto& row : tx->paragraphFrame.lines)
            check(row.children.capacity() == 0, "retained inline storage");
    }
    verify(f, before, true);
    check(f.context->commit(before), "compact baseline commit");
    auto reader = std::async(std::launch::async, [root, line, prose] {
        for (const auto* tx : {line, prose}) {
            const auto projected = ParagraphFragmentBuilder::build(*tx, root->resolvedEnvironment(), 10, 20);
            if (!projected.ready() || !projected.glyphCount || projected.shapingInvocationCount) return false;
        }
        return true;
    });
    auto next = f.prepare(source + " = 3;\n~~~\n");
    const auto grown = next.document->getRenderTree()->layoutRoot();
    check(grown->children().back()->children().front()->paragraphTransaction() == line,
          "stable compact code transaction not reused");
    check(reader.get() && line->paragraphFrame.lines.front().children.empty(), "reprojection modified a reader");
    verify(f, next, true);
    verify(f, before, true);
}

void codeSourceMapContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    // md4c can add a synthetic newline for the last incomplete line. That
    // must not change how earlier contiguous lines are identified.
    for (const std::string& newline : {std::string("\n"), std::string("\r\n")}) {
        Fixture f(fonts);
        f.builder->setPrefersSplitPlan(true);
        const std::string prefix = "~~~cpp" + newline + "int value = 42;" + newline;
        auto current = f.prepare(prefix + "int x");
        auto first = [](const StreamPreparedDocument& v) {
            return v.document->getRenderTree()->layoutRoot()->children().front()->children().front()->paragraphTransaction();
        };
        for (const std::string& tail : {std::string("int x;") + newline, std::string("int x;") + newline + "int y",
                                        std::string("int x;") + newline + "int y;" + newline + "~~~" + newline}) {
            check(f.context->commit(current), "source mapping baseline");
            auto next = f.prepare(prefix + tail);
            check(first(next) && first(next) == first(current), "equivalent source mapping invalidated a stable line");
            verify(f, next, true);
            current = std::move(next);
        }
    }
}

void codeBatchContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    {
        Fixture f(fonts);
        f.builder->setPrefersSplitPlan(true);
        std::string text = "~~~cpp\n";
        for (size_t i = 1; i < CodeLinePage::capacity; ++i) text += "int value;\n";
        text += "int x";
        auto first = f.prepare(text);
        check(f.context->commit(first), "unsealed group commit");
        auto grown = f.prepare(text + " = 42;");
        const auto glyph = [](const StreamPreparedDocument& v) {
            const auto tree = v.document->getRenderTree();
            const auto firstId = tree->layoutRoot()->children().front()->children().front()->nodeId();
            for (const auto& item : tree->renderSnapshot()->fragments())
                if (item.nodeId == firstId && item.retainedGlyphRun) return item.retainedGlyphRun;
            return std::shared_ptr<const GlyphRunPaintContract>{};
        };
        check(glyph(first) && glyph(first) == glyph(grown), "editing group tail reprojected siblings");
        verify(f, grown, true);
    }
    textgeometry::PlaybackBuildScratch scratch;
    scratch.units.resize(8);
    scratch.reset();
    check(scratch.units.empty() && scratch.units.capacity() >= 8, "small scratch should be reusable");
    scratch.units.resize(8192);
    scratch.candidates.resize(8192);
    scratch.order.resize(8192);
    scratch.reset();
    check(!scratch.units.capacity() && !scratch.candidates.capacity() && !scratch.order.capacity(),
          "oversized scratch retained after playback build");
    for (bool highlight : {false, true}) {
        Fixture f(fonts);
        f.builder->setPrefersSplitPlan(true);
        f.style = std::make_shared<MarkdownLayoutStyle>();
        f.style->showsCodeBlockLineNumbers = highlight;
        f.style->wrapsCodeBlockLines = !highlight;
        f.builder->setLayoutStyle(*f.style);
        f.param->maxWidth = 155;
        const std::string line = "int value = 1234;\n";
        std::string text = highlight ? "~~~cpp\n" : "~~~\n";
        const size_t count = highlight ? 98 : 156;
        for (size_t i = 0; i < count; ++i) text += line;
        auto first = f.prepare(text);
        check(f.context->commit(first), "code baseline");
        playbackStorageContracts(first.document);
        const auto before = first.document->getBlockContainerRenderPlan(0, false);
        const auto original = first.document->getBlockContainerRenderPlanSplit();
        const auto copy = original->containers.front().spec.codeText();
        auto reader = std::async(std::launch::async, [before] {
            const auto id = before->commands.publishedAt(80).fragmentId;
            for (int pass = 0; pass < 64; ++pass) {
                if (before->commands.data()[80].fragmentId != id ||
                    before->commands.publishedAt(80).fragmentId != id) return false;
                std::this_thread::yield();
            }
            return true;
        });
        text += line;
        auto next = f.prepare(text);
        const auto after = next.document->getBlockContainerRenderPlan(0, false);
        const auto current = next.document->getBlockContainerRenderPlanSplit();
        check(reader.get(), "old code page changed while building");
        check(&before->sourceRenderSnapshot->fragments()[80] == &after->sourceRenderSnapshot->fragments()[80],
              "stable code fragments not shared");
        check(&before->commands.publishedAt(80) == &after->commands.publishedAt(80), "code page copied");
        check(&before->commands.publishedAt(0) != &after->commands.publishedAt(0), "code background not updated");
        check(original->containers.front().spec.codeText() == copy &&
              current->containers.front().spec.codeText() == copy + line, "stale code copy text");
        checkSplitPlans(next.document);
        verify(f, next, true);
        verify(f, first, true);
        check(f.context->commit(next), "code batch commit");
        text += line;
        auto third = f.prepare(text);
        auto plan = third.document->getBlockContainerRenderPlan(0, false);
        if (highlight) {
            check(&after->commands.publishedAt(80) != &plan->commands.publishedAt(80), "stale gutter at 100 lines");
        } else {
            check(&before->commands.publishedAt(80) == &plan->commands.publishedAt(80), "lost shared page on third revision");
        }
        checkSplitPlans(third.document);
        verify(f, third, true);
        check(f.context->commit(third), "third code batch commit");
        auto edited = f.prepare(text.substr(0, text.find("int")) + "/*\n" + text.substr(text.find("int")) + "*/\n");
        check(&plan->commands.publishedAt(80) != &edited.document->getBlockContainerRenderPlan(0, false)->commands.publishedAt(80),
              "stale page after prefix change");
        verify(f, edited, true);
    }
}

void sourceSnapshotContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    Fixture f(fonts);
    const std::string body = "stable **text**\n\nsecond\n\nlast";
    auto first = f.prepare(body);
    auto publication = first.document->presentationSnapshot();
    check(&publication->sourceContent == f.builder->parsedSourceSnapshot().get(), "published source copied");
    check(f.context->commit(first), "initial source commit");
    const auto node = first.parsedDocument.root->mChildren.front();
    node->setName("mutated");
    auto reader = std::async(std::launch::async, [publication, body]() {
        for (int i = 0; i < 1000; ++i) if (publication->sourceContent != body) return false;
        return true;
    });
    auto next = f.prepare(body + " more");
    check(next.parsedDocument.profile.reusedAstBlockCount == 2, "stable blocks reparsed");
    const auto block = next.parsedDocument.root->mChildren.front();
    check(block != node && block->getName() == "p" && block->getParent().lock() == next.parsedDocument.root,
          "builder AST aliases previous revision or lost parent");
    check(f.context->commit(next), "commit shared baseline");
    block->setName("mutated");
    const auto pending = body + " more\n\n![three](https://example.test/";
    auto hidden = f.prepare(pending);
    check(hidden.presentation.pending() && hidden.parsedDocument.root->mChildren.front()->getName() == "p",
          "mutable syntax leaked into private baseline");
    check(f.context->commit(hidden), "commit partial image");
    auto extended = f.prepare(pending + "tail");
    auto snapshot = extended.document->presentationSnapshot();
    check(&snapshot->sourceContent == f.builder->parsedSourceSnapshot().get() &&
          snapshot->sourceContent == pending + "tail" && hidden.document->presentationSnapshot()->sourceContent == pending,
          "pending source was copied or replaced");
    check(reader.get() && publication->sourceContent == body, "previous source changed");
    verify(f, extended, true);

    StreamMarkdownDocument stream;
    auto base = stream.prepare(body, *f.builder);
    check(stream.commit(base), "baseline for delayed commit");
    auto delayed = stream.prepare(body + " delayed", *f.builder);
    auto newer = stream.prepare("changed\n\nsecond\n\nthird", *f.builder);
    check(stream.commit(newer) && stream.commit(delayed), "delayed commit failed");
    auto result = stream.prepare(body + " delayed again", *f.builder);
    check(result.profile.reusedAstBlockCount == 2 && result.root->mChildren.front()->getSourceRange().end ==
          base.root->mChildren.front()->getSourceRange().end, "delayed commit borrowed unrelated blocks");
}

void segmentedPlanContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    {
        std::shared_ptr<const RenderPlan> detached;
        std::weak_ptr<const GlyphRunPaintContract> distant;
        int id = -1;
        {
            Fixture stream(fonts);
            stream.builder->setPrefersSplitPlan(true);
            std::string text = "~~~cpp\n";
            for (int i = 0; i < 160; ++i) text += "int value_" + std::to_string(i) + " = 1;\n";
            auto doc = stream.prepare(text).document;
            const auto source = doc->getBlockContainerRenderPlan(0, false);
            const auto layer = doc->getBlockContainerPlaybackPlan(0, false, BlockPaintLayer::Foreground);
            check(source && layer && source->commands.size() >= 128 && layer->commands.size() > 96,
                  "expected a paged code foreground");
            check(source->commands.capacity() == source->commands.size(), "oversized last command page");
            const auto& commands = source->commands;
            check(&commands[0] == &commands.publishedAt(0) &&
                  &commands.front() == &commands.publishedAt(0) &&
                  &commands.back() == &commands.publishedAt(commands.size() - 1),
                  "indexed reads flattened the frozen command pages");
            for (size_t i = 96; i < layer->commands.size() && distant.expired(); ++i)
                distant = layer->commands.publishedAt(i).payload.retainedGlyphRun;
            check(!distant.expired(), "missing distant glyphs");
            auto crossing = layer->recordingSlice(20, 32, {});
            detached = crossing->recordingSlice(5, 19, {});
            id = layer->commands.publishedAt(43).fragmentId;
            check(&detached->commands.publishedAt(18) == &layer->commands.publishedAt(43),
                  "nested selection copied a command");
        }
        check(distant.expired(), "short recording pinned unrelated glyph pages");
        check(detached->commands.data()[18].fragmentId == id, "nested recording lost its page");
    }
    {
        Fixture stream(fonts);
        std::string text;
        for (int i = 0; i < 150; ++i) text += "retained paragraph\n\n";
        auto first = stream.prepare(text);
        check(stream.context->commit(first), "initial paragraph baseline");
        auto second = stream.prepare(text + "second\n\n");
        check(stream.context->commit(second), "second paragraph baseline");
        auto third = stream.prepare(text + "second\n\nthird");
        const auto a = second.document->getMainRenderPlan();
        const auto b = third.document->getMainRenderPlan();
        check(&a->commands.publishedAt(100) == &b->commands.publishedAt(100), "paragraph page not shared");
        const auto& leftRuns = a->sourceRenderSnapshot->fragments();
        const auto& rightRuns = b->sourceRenderSnapshot->fragments();
        const auto shared = leftRuns.sharedPrefix(rightRuns, [](const auto&) { return true; });
        check(shared <= leftRuns.size() && shared <= rightRuns.size() &&
              !leftRuns.sharedPrefix(rightRuns, [](const auto&) { return false; }), "invalid run cut");
        for (size_t i = 0; i < shared; ++i) check(&leftRuns[i] == &rightRuns[i], "different runs treated as shared");
        const auto limit = RenderPlan::recordingLimit();
        auto key = a->recordingSlice(limit, limit, {});
        check(key && !key->sourceRenderSnapshot &&
              &key->commands.publishedAt(0) == &a->commands.publishedAt(limit), "recording copied frozen page");
        check(b->recordingSlice(limit, limit, key) == key, "identical recording not reused");
        check(b->matchesRecording(limit, limit, *a, limit) &&
              b->matchesRecording(limit + 1, 5, *key, 1), "borrowed recording range not reused");
        check(b->commands.sharedRunLength(key->commands, limit + 1, 1, 5) == 5 &&
              b->commands.sharedRunLength(key->commands, limit + 1, 2, 5) == 0 &&
              b->commands.sharedRunLength(key->commands, limit * 2 - 1, limit - 1, SIZE_MAX) == 1 &&
              b->commands.sharedRunLength(key->commands, SIZE_MAX, 0, 1) == 0,
              "borrowed command range crossed a page or shifted its origin");
        check(!b->matchesRecording(limit, 0, *a, limit) &&
              !b->matchesRecording(0, limit + 1, *a, 0) &&
              !b->matchesRecording(0, 1, *a, a->commands.size()) &&
              !b->matchesRecording(SIZE_MAX, 1, *a, 0) &&
              !b->matchesRecording(0, 2, *a, SIZE_MAX), "out-of-range borrowed recording");
        check(!b->recordingSlice(b->commands.size(), 1, key) && !b->recordingSlice(1, 0, key) &&
              !b->recordingSlice(0, limit + 1, key), "invalid recording range");
        auto partial = a->recordingSlice(limit + 1, 5, {});
        check(b->recordingSlice(limit + 1, 5, partial) == partial, "unaligned recording not reused");
        auto changed = *b;
        changed.commands[limit + 1].type = FrameRenderCommandType::DrawRule;
        changed.commands[limit + 1].payload.rect = {1, 1, 8, 8};
        check(changed.recordingSlice(limit + 1, 5, partial) != partial, "geometry change reused recording");
        check(!b->matchesRecording(limit + 1, 5, changed, limit + 1), "old geometry reused");
        changed = *b;
        ++changed.publicationReceipt.providerRolloverSequence;
        check(changed.recordingSlice(limit, limit, key) != key, "provider change reused recording");
        check(!changed.matchesRecording(limit, limit, *a, limit), "old provider reused");
        check(!changed.compatiblePaintInputs(*a) && !changed.sharedCommandPrefix(*a),
              "provider rollover kept shared commands");
        check(b->sharedCommandPrefix(*b) == b->commands.size(), "same publication lost command prefix");
        RenderPlan structure;
        structure.commands.push_back(FrameRenderCommand{});
        auto skipped = structure.recordingSlice(0, 1, {});
        structure.commands[0].payload.rect = {0, 0, 320, 640};
        check(structure.recordingSlice(0, 1, skipped) == skipped, "invisible height change invalidated recording");
        structure.commands[0].type = FrameRenderCommandType::DrawRule;
        check(structure.recordingSlice(0, 1, skipped) != skipped, "visible command borrowed empty recording");
        RenderStorageAudit audit;
        auto stats = audit.sample(third.document, second.document->displayCopy());
        check(stats.liveSnapshots == 2 && stats.liveLayoutRoots == 1 && stats.sharedBytes > 0 &&
              stats.commandBytes > 0 && stats.fragmentBytes > 0, "incorrect two-revision accounting");
        auto reader = std::async(std::launch::async, [a]() { return a->commands.data(); });
        const auto* data = a->commands.data();
        check(data == reader.get() && data[100].fragmentId == a->commands.publishedAt(100).fragmentId,
              "legacy contiguous access inconsistent");
        verify(stream, third, true);
        verify(stream, second, true);
    }
    Fixture f(fonts);
    f.builder->setPrefersSplitPlan(true);
    std::string source = "| a | b |\n|---|---|\n";
    for (int i = 0; i < 64; ++i) source += "| hello | world |\n";
    auto first = f.prepare(source);
    check(f.context->commit(first), "first long table");
    const auto old = first.document->getBlockContainerRenderPlanSplit();
    auto next = f.prepare(source + "| next | row |\n");
    Fixture freshTable(fonts);
    const auto fresh = freshTable.prepare(source + "| next | row |\n");
    check(next.parsedDocument.profile.parsedBytes < source.size() / 2 &&
          next.parsedDocument.snapshot.blocks() == fresh.parsedDocument.snapshot.blocks(),
          "table resume reparsed stable rows or changed syntax");
    const auto cellText = [](const StreamPreparedDocument& version, size_t row = 0) {
        const auto* table = version.document->getRenderTree()->layoutRoot()->children().front();
        return dynamic_cast<const ParagraphRenderNode*>(table->children()[1]->children()[row]->children()[0]->children()[0]);
    };
    const auto* oldCell = cellText(first);
    const auto* newCell = cellText(next);
    check(oldCell && newCell && oldCell != newCell && &oldCell->inlineItems() == &newCell->inlineItems(),
          "table rows did not share immutable input with private geometry");
    const auto after = next.document->getBlockContainerRenderPlanSplit();
    const auto& before = old->containers.front().renderPlan;
    const auto& plan = after->containers.front().renderPlan;
    check(&before.sourceRenderSnapshot->fragments()[100] == &plan.sourceRenderSnapshot->fragments()[100],
          "stable table row projection copied");
    check(&before.commands.publishedAt(100) == &plan.commands.publishedAt(100), "stable command page copied");
    auto detached = plan.commands;
    detached.clear();
    checkSplitPlans(next.document);
    verify(f, next, true);
    verify(f, first, true);
    check(f.context->commit(next), "long table commit");
    auto changed = f.prepare(source + "| longer than the previous column | row |\n");
    checkSplitPlans(changed.document);
    verify(f, changed, true);

    Fixture mixed(fonts);
    std::string body = "| 名称 | 结果 |\n|---|---|\n| **中文** | *Markline* |\n"
                       "| [链接](https://example.test) | abc |\n";
    for (int i = 0; i < 16; ++i) body += "| 图文 | 中文 + code |\n";
    auto initial = mixed.prepare(body);
    check(mixed.context->commit(initial), "mixed table commit");
    body += "| 新增 | text |\n";
    auto appended = mixed.prepare(body);
    Fixture full(fonts);
    check(appended.parsedDocument.profile.parsedBytes < body.size() / 2 &&
          appended.parsedDocument.snapshot.blocks() == full.prepare(body).parsedDocument.snapshot.blocks(),
          "mixed table resume mismatch");
    const auto sharedCell = [&](const auto& a, const auto& b, size_t row) {
        const auto* left = cellText(a, row);
        const auto* right = cellText(b, row);
        return left && right && left != right && &left->inlineItems() == &right->inlineItems();
    };
    check(sharedCell(initial, appended, 0), "unchanged formatted row lost its inputs");
    check(sharedCell(initial, appended, 2), "link invalidated following plain rows");
    verify(mixed, appended, true);
    check(mixed.context->commit(appended), "commit extended table");
    body.replace(body.find("中文"), std::string("中文").size(), "英文");
    auto edited = mixed.prepare(body);
    check(!sharedCell(appended, edited, 0), "changed formatted cell reused");
    verify(mixed, edited, true);
    verify(mixed, initial, true);

    Fixture wide(fonts);
    std::string header = "|", delimiter = "|";
    for (int i = 0; i < 33; ++i) { header += " a |"; delimiter += "---|"; }
    std::string dense = header + "\n" + delimiter + "\n";
    for (int i = 0; i < 10; ++i) dense += header + "\n";
    auto priorWide = wide.prepare(dense);
    check(wide.context->commit(priorWide), "commit wide table");
    dense += "| x |\n";
    auto sparse = wide.prepare(dense);
    check(sparse.parsedDocument.profile.parsedBytes == dense.size(), "wide table lost density context");
    verify(wide, sparse, true);
}

void splitPublicationContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    {
        Fixture stream(fonts);
        stream.style = std::make_shared<MarkdownLayoutStyle>();
        stream.style->showsCodeBlockLineNumbers = true;
        stream.style->wrapsCodeBlockLines = false;
        stream.builder->setLayoutStyle(*stream.style);
        stream.builder->setPrefersSplitPlan(true);
        stream.param->maxWidth = 165;
        const std::string prefix = "~~~cpp\nint a_very_long_variable_name = 22;\n~~~\n\n"
            "| alpha | beta |\n| --- | --- |\n| abc | abcdefghijklmnopqrstuvwxyz |\n\n";
        std::weak_ptr<const RenderSnapshot> prior;
        StreamPreparedDocument next;
        {
            auto first = stream.prepare(prefix + "tail");
            check(stream.context->commit(first), "first baseline");
            auto before = first.document->getBlockContainerRenderPlanSplit();
            check(before && before->containers.size() == 2, "expected two hosts");
            prior = before->mainPlan.sourceRenderSnapshot;
            next = stream.prepare(prefix + "tail plus more");
            check(stream.context->commit(next), "second baseline");
            auto after = next.document->getBlockContainerRenderPlanSplit();
            check(after && after->containers.size() == 2, "second publication missing hosts");
            for (size_t i = 0; i < 2; ++i) {
                const auto& a = before->containers[i];
                const auto& b = after->containers[i];
                check(a.renderPlan.commands.data() == b.renderPlan.commands.data(), "stable host commands not shared");
                check(a.pinnedPlan.commands.data() == b.pinnedPlan.commands.data(), "pinned commands not shared");
                check(b.renderPlan.sourceRenderSnapshot == after->mainPlan.sourceRenderSnapshot &&
                      b.renderPlan.damageFrom(a.renderPlan).height == 0, "stale host metadata or damage");
                auto edited = b.renderPlan;
                edited.commands.clear();
                check(!b.renderPlan.empty() && !a.renderPlan.empty(), "mutable copy edited committed host");
                check(edited.retainedGlyphSummary().commandCount == 0, "mutable copy retained frozen index");
                const FrameRect clip{0, 0, 10000, 10000};
                const auto visitor = [](const FrameRenderCommand&) {};
                check(edited.visitVisibleCommands(clip, visitor) == 0 &&
                      b.renderPlan.visitVisibleCommands(clip, visitor) == a.renderPlan.visitVisibleCommands(clip, visitor),
                      "shared block visibility index changed");
            }
        }
        check(prior.expired(), "commands retained the previous snapshot");
        checkSplitPlans(next.document);
        verify(stream, next, true);
        auto changed = stream.prepare("~~~cpp\nint a_very_long_variable_name = 99;\n~~~\n\nnew");
        auto replacement = changed.document->getBlockContainerRenderPlanSplit();
        check(replacement && !replacement->containers.empty() &&
              replacement->containers.front().renderPlan.commands.data() !=
              next.document->getBlockContainerRenderPlanSplit()->containers.front().renderPlan.commands.data(),
              "changed host incorrectly shared");
        verify(stream, changed, true);
    }

    Fixture f(fonts);
    f.style = std::make_shared<MarkdownLayoutStyle>();
    f.style->showsCodeBlockLineNumbers = true;
    f.style->wrapsCodeBlockLines = false;
    f.builder->setLayoutStyle(*f.style);
    f.builder->setPrefersSplitPlan(true);
    f.param->maxWidth = 165;
    auto start = f.prepare("text\n\n");
    const auto plain = start.document->presentationSnapshot();
    check(plain->plan && plain == start.document->ensureCompletePublication(), "plain plan deferred");
    f.context->commit(start);
    const std::string source = "text\n\n[link](https://example.org)\n\n~~~cpp\nint very_long_variable_name = 123456;\nreturn 0;\n~~~\n\n"
        "| Name | Value |\n| --- | --- |\n| abc | abcdefghijklmnopqrstuvwxyz |\n";
    auto next = f.prepare(source, true);
    const auto doc = next.document;
    const auto p = doc->presentationSnapshot();
    check(!p->plan && p->blockContainers && !p->blockContainers->containers.empty() &&
          !p->blockContainers->containers.front().pinnedPlan.commands.empty(), "missing deferred pinned host");
    auto header = RenderPlanBuilder::metadata(*p->tree);
    header.blockContainerPlacements.push_back(header.blockContainerPlacements.front());
    check(!BlockContainerPlanner::buildSplit(header), "duplicate host accepted");
    const auto reference = f.full(source, doc->getPresentationSourceEnd());
    sameDocument(doc, reference);
    std::shared_ptr<const RenderPlan> other;
    std::thread reader([&] { other = doc->renderPlan(); });
    const auto combined = doc->ensureCompletePublication();
    reader.join();
    check(combined->plan && other == combined->plan && doc->ensureCompletePublication() == combined &&
          p == doc->presentationSnapshot() && combined->blockContainers == p->blockContainers, "unstable publication");
    checkSplitPlans(doc);
    samePaint(doc, reference, fonts);
    check(doc->commitRenderDocument(plain->plan, plain->tree) && doc->ensureCompletePublication() != combined &&
          doc->renderPlan()->sourceRenderSnapshot == plain->plan->sourceRenderSnapshot &&
          combined->plan->sourceRenderSnapshot == p->tree->renderSnapshot(), "stale plan after recommit");
}

void fenceContinuationContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    StreamRenderSession session;
    {
        Fixture stream(fonts);
        auto a = stream.prepare("a");
        auto b = stream.prepare("b");
        check(stream.context->commit(b) && !stream.context->commit(a), "stale preparation replaced newer baseline");
        auto c = stream.prepare("b plus");
        check(c.reuse.baseRevision == b.revision && stream.context->commit(c), "baseline revision lost");
    }
    const std::string firstBytes = std::string(4095, 'x') + "\xc3";
    session.append(firstBytes);
    session.append("\xa9");
    check(session.content() == firstBytes + "\xa9" && session.contentSize() == 4097, "source byte boundary");
    session.replace("new");
    check(session.content() == "new" && session.contentSize() == 3, "sealed source survived replacement");
    for (const std::string prefix : {"", "Intro.\n\n"}) {
        Fixture f(fonts);
        std::string text = prefix + "~~~cpp\n";
        for (int i = 0; i < 80; ++i) text += "int line = 42;\n";
        auto first = f.prepare(text);
        check(f.context->commit(first), "fence baseline commit");
        auto previous = first.parsedDocument.snapshot;
        check(&previous.blocks() == &first.parsedDocument.snapshot.blocks(), "copied snapshot duplicated fingerprints");
        Fixture other(fonts);
        const auto unrelated = other.prepare("Unrelated.\n").parsedDocument.snapshot;
        for (const std::string suffix : {"int x", " = 3;\n", "\n\n", "/*abc\n", "é */\n", "~~", "~\n\nNext\n"}) {
            text += suffix;
            auto next = f.prepare(text);
            verify(f, next, true);
            if (suffix == "int x")
                check(next.parsedDocument.profile.parsedBytes < 64, "stable fence prefix reparsed");
            Fixture fresh(fonts);
            const auto reference = fresh.prepare(text);
            check(next.parsedDocument.snapshot.blocks() == reference.parsedDocument.snapshot.blocks() &&
                  next.parsedDocument.snapshot.nodeCount() == reference.parsedDocument.snapshot.nodeCount(),
                  "resumed syntax differs from full parse");
            const auto& current = next.parsedDocument.snapshot;
            const size_t common = reference.parsedDocument.snapshot.differenceFrom(previous).unchangedPrefixBlockCount;
            check(current.differenceFrom(previous).unchangedPrefixBlockCount == common &&
                  current.matchesPrefix(previous, common) && !current.matchesPrefix(previous, common + 1) &&
                  !current.matchesPrefix(unrelated, 1), "snapshot skipped validation against a different baseline");
            check(f.context->commit(next), "resumed fence commit");
            previous = current;
        }
    }
}

void frozenFencePages(const std::shared_ptr<const PortableFontCollection>& fonts) {
    Fixture f(fonts);
    f.builder->setPrefersSplitPlan(true);
    f.style = std::make_shared<MarkdownLayoutStyle>();
    f.style->showsCodeBlockLineNumbers = true;
    f.builder->setLayoutStyle(*f.style);
    const auto block = [](const StreamPreparedDocument& version) {
        return version.document->getRenderTree()->layoutRoot()->children().back();
    };
    std::string source = "Intro\n\n~~~cpp\n";
    for (int i = 0; i < 64; ++i) source += "int value = 1;\n";
    auto first = f.prepare(source);
    check(f.context->commit(first), "first fence commit failed");
    const auto before = block(first)->children();
    check(before.prefix() && before.prefix() < before.size(), "missing immutable pages or mutable tail");
    source += "int another = 2;\n";
    auto second = f.prepare(source);
    verify(f, second, true);
    const auto after = block(second)->children();
    check(before.front() == after.front() && before[before.size() - 1] != after[before.size() - 1],
          "stable page was copied or mutable tail was retained");
    auto detached = block(second)->cloneForReuse();
    check(detached->children().front() == after.front(), "read-only traversal detached a frozen block");
    check(detached->editChildren().size() == after.size() && detached->editChildren().front().get() != after.front(),
          "mutable access did not detach all pages");
    detached->editChildren().front()->setText("mutated");
    check(after.front()->text() == "int value = 1;" && before.front()->text() == after.front()->text(),
          "mutation leaked into a published page");
    check(f.context->commit(second), "second fence commit failed");
    source.replace(source.find("value"), 5, "other");
    auto edited = f.prepare(source);
    verify(f, edited, true);
    check(block(edited)->children().front() != after.front(), "edited page reused");
    check(f.context->commit(edited), "edited fence commit failed");
    f.style->codeLineNumberRGBA ^= 0x0000ffff;
    f.builder->setLayoutStyle(*f.style);
    auto recolored = f.prepare(source + "int last;\n");
    verify(f, recolored, true);
    check(block(edited)->children().front() != block(recolored)->children().front(), "paint change reused page");
}

void growingFencePlaybackContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    for (bool wrap : {false, true}) {
        Fixture f(fonts);
        f.style = std::make_shared<MarkdownLayoutStyle>();
        f.style->wrapsCodeBlockLines = wrap;
        f.style->showsCodeBlockLineNumbers = true;
        f.builder->setLayoutStyle(*f.style);
        f.param->maxWidth = 165;
        std::string source = wrap ? "Intro\n\n~~~cpp\n" : "~~~cpp\n";
        auto submit = [&] {
            auto next = f.prepare(source);
            auto full = f.full(source, next.document->getPresentationSourceEnd());
            sameDocument(next.document, full);
            const auto a = next.document->playbackFrame(INFINITY, -1, false, 0);
            const auto b = full->playbackFrame(INFINITY, -1, false, 0);
            check(a.visualUnits.size() == b.visualUnits.size(), "lost units in growing fence");
            for (size_t i = 0; i < a.visualUnits.size(); ++i) {
                const auto& x = a.visualUnits[i];
                const auto& y = b.visualUnits[i];
                check(x.blockContainerId == y.blockContainerId && x.sourceStart == y.sourceStart &&
                      x.sourceEnd == y.sourceEnd && sameRect(x.rect, y.rect) && close(x.progress, y.progress),
                      "stale unit in growing fence");
            }
            check(f.context->commit(next), "growing fence commit failed");
        };
        for (int i = 1; i <= 102; ++i) {
            source += i % 7 == 0 ? "\n" : "\tint value_" + std::to_string(i) + " = 42;\n";
            if (i == 6 || i == 8 || i == 10 || i == 12 || i == 98 || i >= 100) submit();
        }
        source += "/* long comment spanning\nmultiple lines\n";
        submit();
        source += "closing */\nint tail;\n";
        submit();
        f.param->maxWidth = 286;
        source += "int wider;\n";
        submit();
        source.replace(source.find("value_1"), 7, "changed");
        submit();
        source += "~~~\n\nTail";
        submit();
    }
}

void playbackBoundaryContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    {
        Fixture stream(fonts);
        std::string source;
        for (int i = 0; i < 131; ++i) source += "word\n\n";
        auto first = stream.prepare(source);
        const auto before = first.document->playbackFrame(INFINITY);
        check(stream.context->commit(first), "paged playback baseline");
        for (int count : {64, 65, 129, 131}) {
            const auto nextSource = source.substr(0, count * 6) + "changed";
            auto next = stream.prepare(nextSource);
            const auto full = stream.full(nextSource, next.document->getPresentationSourceEnd());
            for (int line : {0, 63, 64, 65, 127, 128, 130}) {
                const int offset = line * 6;
                const auto a = next.document->playbackFrame(0, offset, true, 0);
                const auto b = full->playbackFrame(0, offset, true, 0);
                check(a.text == b.text && a.sourceEnd == b.sourceEnd && close(a.progress, b.progress) &&
                      a.visualUnits.size() == b.visualUnits.size(), "paged playback resume differs");
            }
            check(stream.context->commit(next), "paged playback update");
        }
        check(first.document->playbackFrame(INFINITY).text == before.text, "old playback rows changed");
    }
    {
        Fixture stream(fonts);
        std::string source = "alpha\n\nbeta\n\n";
        for (const auto* tail : {"gamma\n\n", "delta\n\n", "**bold**\n\n", "fin"}) {
            source += tail;
            auto next = stream.prepare(source);
            verify(stream, next, true);
            check(stream.context->commit(next), "paragraph spacing changed playback");
        }
    }
    Fixture f(fonts);
    f.param->maxWidth = 346;
    std::string prefix = "# Heading\n\n";
    for (int i = 0; i < 12; ++i) {
        prefix += i % 2 ? "| A | B |\n|---|---|\n| x | y |\n\n" : "~~~cpp\nint value = 1;\n\nint b;\n~~~\n\n";
        const int boundary = static_cast<int>(prefix.size());
        for (const char* tail : {"Tail", "Tail with more text", "~~~cpp\nint c;\n"}) {
            const std::string source = prefix + tail;
            auto next = f.prepare(source);
            const auto full = f.full(source, next.document->getPresentationSourceEnd());
            sameDocument(next.document, full);
            for (int offset : {boundary - 3, boundary, boundary + 1}) {
                const auto a = next.document->playbackFrame(0, offset, true, boundary - 32);
                const auto b = full->playbackFrame(0, offset, true, boundary - 32);
                check(a.text == b.text && a.sourceEnd == b.sourceEnd && close(a.progress, b.progress) &&
                      a.visualUnits.size() == b.visualUnits.size(), "resume across a stable block differs");
                for (size_t j = 0; j < a.visualUnits.size(); ++j) {
                    const auto& x = a.visualUnits[j];
                    const auto& y = b.visualUnits[j];
                    check(x.sourceStart == y.sourceStart && x.sourceEnd == y.sourceEnd &&
                          x.blockContainerId == y.blockContainerId && close(x.progress, y.progress) &&
                          sameRect(x.rect, y.rect), "reused playback unit differs");
                }
            }
            check(f.context->commit(next), "boundary commit failed");
        }
    }
}

void playbackBudgetContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    Fixture fixture(fonts);
    auto text = fixture.full("abcdefghij", -1);
    double remaining = -1;
    check(close(text->advancePlaybackProgress(1, 12, {}, &remaining), 10) && close(remaining, 3), "handoff budget was lost");
    check(close(text->advancePlaybackProgress(1.25, 0.5, {}, &remaining), 1.75) && remaining == 0, "fractional budget was duplicated");
    check(close(text->advancePlaybackProgress(10, 2, {}, &remaining), 10) && remaining == 2, "complete document consumed budget");
    check(close(text->advancePlaybackProgress(1, -1, {}, &remaining), 1) && remaining == 0, "invalid budget escaped");
    auto code = fixture.full("```text\nabcdefghijklmnop\n```", -1);
    const auto split = code->getBlockContainerRenderPlanSplit();
    check(split && split->containers.size() == 1, "missing code viewport");
    const auto& spec = split->containers.front().spec;
    const std::vector<PlaybackViewport> hidden = {{spec.identifier, 1000000, 1000320}};
    const auto end = code->advancePlaybackProgress(0, 3, hidden, &remaining);
    check(close(end, code->playbackFrame(INFINITY).total) && close(remaining, 3), "hidden units consumed visible budget");
    for (const auto& document : {text, code, fixture.full("| abc | def |\n|---|---|\n| tail | row |\n", -1)}) {
        const double total = document->playbackFrame(INFINITY).total;
        document->advancePlaybackProgress(0, total, {}, &remaining);
        const double exact = total - remaining;
        double low = 0, high = total;
        for (int step = 0; step < 26; ++step) {
            const double middle = (low + high) / 2;
            if (document->advancePlaybackProgress(0, middle) >= total) high = middle; else low = middle;
        }
        check(std::abs(exact - high) <= std::max(0.0001, total / 67108864.0), "one-pass calibration changed visible cost");
    }
}

void displayCopyContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    const std::string source = "# Title\n\nBody with **bold** and [link](https://example.test)\n\n"
        "| A | B |\n|---|---|\n| 1 | 2 |\n\n~~~cpp\nint value = 42;\n~~~\n";
    for (bool split : {false, true}) {
        std::weak_ptr<const RenderNode> root;
        std::shared_ptr<RenderDocument> display;
        AccessibilitySnapshot original;
        {
            Fixture f(fonts);
            f.builder->setPrefersSplitPlan(split);
            auto prepared = f.prepare(source, true);
            check(split == !static_cast<bool>(prepared.document->presentationSnapshot()->plan),
                  "display copy fixture did not exercise the requested publication mode");
            root = prepared.document->getRenderTree()->layoutRoot();
            check(!root.expired(), "full publication has no layout root");
            display = prepared.document->displayCopy();
            check(display && !display->getRenderTree()->layoutRoot(), "display copy retained the build tree");
            check(display->getMainRenderPlan() == prepared.document->getMainRenderPlan() &&
                  display->getRenderTree()->renderSnapshot() == prepared.document->getRenderTree()->renderSnapshot(),
                  "display copy duplicated immutable data");
            check(static_cast<bool>(display->presentationSnapshot()->plan) == !split,
                  "display copy materialized the combined plan");
            check(display->createSelectAllEvent() && display->selectionUpdate().active(),
                  "display copy selection failed");
            check(!prepared.document->selectionUpdate().active(),
                  "display copy shared mutable selection with the build publication");
            const auto sibling = display->displayCopy();
            check(sibling && !sibling->selectionUpdate().active() &&
                  sibling->getRenderTree()->renderSnapshot() == display->getRenderTree()->renderSnapshot(),
                  "display copies must share frozen geometry but isolate interaction state");
            original = prepared.document->getAccessibilitySnapshot();
            check(!root.expired(), "copy changed an existing publication");
        }
        check(root.expired(), "display copy indirectly pinned layout data");
        Fixture f(fonts);
        auto reference = f.full(source, -1);
        sameDocument(display, reference);
        samePaint(display, reference, fonts);
        check(display->findText("Body").size() == 1, "search failed without layout root");
        const auto snapshot = display->getAccessibilitySnapshot();
        check(snapshot.usesRenderTree && !snapshot.nodes.empty() && snapshot.nodes.size() == original.nodes.size(),
              "accessibility nodes lost on display copy");
        bool sawHeading = false;
        for (size_t i = 0; i < original.nodes.size(); ++i) {
            const auto& a = original.nodes[i];
            const auto& b = snapshot.nodes[i];
            check(a.role == b.role && a.headingLevel == b.headingLevel && a.label == b.label &&
                  a.children == b.children && a.url == b.url && sameRect(a.rect, b.rect),
                  "accessibility semantics changed on display copy");
            if (b.role == AccessibilityRole::Heading && b.headingLevel == 1) sawHeading = true;
        }
        check(sawHeading, "display copy lost heading metadata");
    }
}

// Exercise invalidation through the real stream path, then compare both geometry
// and painting with an independent full build. Diagnostics are absent in Release.
void reuseEnvironmentContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    const std::string source = "# Stable\n\nParagraph with **bold** and enough words to wrap across lines.\n\n"
        "~~~cpp\nint answer = 42;\n~~~\n\n| A | B |\n|---|---|\n| 1 | 2 |\n\n";
    for (const auto failure : {RenderReuseFailure::None, RenderReuseFailure::ConstraintsChanged,
             RenderReuseFailure::TypographyChanged, RenderReuseFailure::LayoutStyleChanged, RenderReuseFailure::PaintChanged}) {
        Fixture f(fonts);
        f.style = std::make_shared<MarkdownLayoutStyle>();
        f.builder->setLayoutStyle(*f.style);
        auto first = f.prepare(source);
        check(f.context->commit(first), "reuse environment baseline failed");
        check(f.builder->canReusePresentation(*first.document), "unchanged environment rejected");
        switch (failure) {
            case RenderReuseFailure::ConstraintsChanged: f.param->maxWidth = 180; break;
            case RenderReuseFailure::TypographyChanged: f.param->fontSize = 20; break;
            case RenderReuseFailure::LayoutStyleChanged:
                f.style->typography.paragraphSpacingFactor += 0.5;
                f.builder->setLayoutStyle(*f.style);
                break;
            case RenderReuseFailure::PaintChanged:
                f.style->tableBackgroundRGBA ^= 0x0000ff00;
                f.builder->setLayoutStyle(*f.style);
                break;
            default: break;
        }
        check(f.builder->canReusePresentation(*first.document) == (failure == RenderReuseFailure::None),
              "presentation and build eligibility differ");
        auto next = f.prepare(source + "Tail.\n");
#if defined(DEBUG) && DEBUG
        check(f.builder->buildProfile().reuseFailure == failure, "wrong environment invalidation reason");
#endif
        check((next.profile.reusedRenderObjectBlockCount > 0) == (failure == RenderReuseFailure::None),
              "incompatible environment reused layout nodes");
        auto reference = f.full(source + "Tail.\n", next.document->getPresentationSourceEnd());
        sameDocument(next.document, reference);
        samePaint(next.document, reference, fonts);
        check(!f.builder->canReusePresentation(*first.document->displayCopy()),
              "display-only snapshot accepted as a build baseline");
    }
}

void fallbackContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    const std::string prefix = "# Stable\n\nFirst **bold** paragraph with [link](https://example.test/old).\n\nSecond paragraph.\n\n";
    // References force a full parse and can retroactively alter an earlier link.
    for (bool reuse : {false, true}) {
        Fixture f(fonts, reuse);
        auto first = f.prepare(prefix + "[link][target]\n\n[target]: https://example.test/one\n");
        verify(f, first); check(f.context->commit(first), "first baseline failed");
        auto next = f.prepare(first.parsedDocument.content + "\nAnother paragraph.");
        check(next.profile.parse.mode == StreamParseMode::FullFallback, "expected reference full parse");
        check(next.profile.parse.reusedAstBlockCount == 0, "full parse claimed AST reuse");
        if (reuse) check(next.profile.reusedRenderObjectBlockCount >= 2, "full parse lost stable render prefix");
        verify(f, next, true); check(f.context->commit(next), "second baseline failed");
        auto replaced = f.prepare(prefix + "[link][target]\n\n[target]: https://example.test/two\n\nAnother paragraph.");
        verify(f, replaced, true); check(f.context->commit(replaced), "replacement baseline failed");
        sameDocument(first.document, f.full(first.parsedDocument.content, first.document->getPresentationSourceEnd()));
    }
    Fixture math(fonts, true, true);
    auto before = math.prepare(prefix + "$$\nx + y\n\nTail");
    verify(math, before); math.context->commit(before);
    auto closed = math.prepare(prefix + "$$\nx + y\n\nTail\n$$\n\nAfter.");
    check(closed.profile.parse.mode == StreamParseMode::FullFallback, "math protection was removed");
    check(closed.profile.reusedRenderObjectBlockCount >= 2, "math fallback lost stable layout");
    verify(math, closed, true);
    // Width/config changes must still invalidate incompatible retained geometry.
    math.context->commit(closed);
    math.param->maxWidth = 180;
    auto narrow = math.prepare(closed.parsedDocument.content + " More words to wrap.");
    check(narrow.profile.reusedRenderObjectBlockCount == 0, "width change reused render geometry");
    verify(math, narrow);
    math.context->commit(narrow);
    MarkdownExtensionOptions common; common.preset = MarkdownExtensionPreset::CommonMark;
    math.builder->setExtensionOptions(common);
    auto configured = math.prepare(narrow.parsedDocument.content + " Again.");
    check(configured.profile.reusedRenderObjectBlockCount == 0, "parser change reused render geometry");
    verify(math, configured);
    math.context->commit(configured);
    math.param->fontSize = 20;
    auto larger = math.prepare(configured.parsedDocument.content + " Larger font.");
    check(larger.profile.reusedRenderObjectBlockCount == 0, "font size change reused render geometry");
    verify(math, larger);
    // Pending display boundaries must not survive finish as hidden content.
    Fixture pending(fonts);
    auto hidden = pending.prepare(prefix + "![unfinished](https://example.test/");
    verify(pending, hidden); pending.context->commit(hidden);
    auto finished = pending.prepare(hidden.parsedDocument.content, true);
    verify(pending, finished);
    check(finished.document->getRawContent().find("unfinished") != std::string::npos, "finish kept hidden tail");
    // A complete, already-visible definition must not disable prefix reuse just
    // because a later ordinary inline element is still pending.
    Fixture visibleReference(fonts);
    auto visible = visibleReference.prepare(prefix + "[ref]: https://example.test/one\n\nTail.");
    check(visibleReference.context->commit(visible), "visible reference baseline failed");
    auto pendingAttachment = visibleReference.prepare(visible.parsedDocument.content + " More ![pending](https://example.test/");
    check(pendingAttachment.presentation.pending(), "image fixture is not pending");
    check(pendingAttachment.profile.reusedRenderObjectBlockCount >= 2, "visible reference invalidated unrelated pending image");
    verify(visibleReference, pendingAttachment, true);
}

struct TestDrawing final : CustomElementDrawable {
    bool paint(Graphics2D& graphics,double x,double y,double width,double h) const override {graphics.fillRect(x,y,width,h);return true;}
    size_t memoryCost() const override {return sizeof(*this);}
};
struct TestElementProvider final : CustomElementProvider {
    double& height;
    std::string label;
    bool failed = false;
    explicit TestElementProvider(double& height):height(height){}
    CustomElementPreparation prepare(const CustomElementRequest&,const CustomElementLayoutContext&) const override {
        if (failed) return {CustomElementStatus::Failed, {}};
        auto product = std::make_shared<PreparedCustomElement>();
        product->size = {64, height, 0};
        product->accessibilityText = label;
        product->presentation=CustomElementPresentation::Drawable;product->drawable=std::make_shared<TestDrawing>();
        return {CustomElementStatus::Ready,product};
    }
};

void externalInputContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    Fixture f(fonts);
    double height = 24;
    CustomElementRegistry registry;registry.registerProvider(CustomElementKey::customTag("badge"),std::make_shared<TestElementProvider>(height));
    const auto snapshot=registry.snapshot();
    f.customFactory = [snapshot](const std::string& name,const std::map<std::string,std::string>& attrs)->std::shared_ptr<SyntaxNode> {
        if(name!="badge")return nullptr;
        CustomElementRequest request;request.key=CustomElementKey::customTag(name);request.attributes=attrs;
        return std::make_shared<CustomElementSyntaxNode>(snapshot,std::move(request));
    };
    f.builder->setCustomNodeFactory(f.customFactory);
    MarkdownExtensionOptions extensions; extensions.allowedCustomHtmlTags = {"badge"};
    f.builder->setExtensionOptions(extensions);
    const std::string source = "First.\n\n<badge>raw</badge>\n\nStable after badge.\n\nLast.\n\n[ref]: https://example.test/one\n";
    auto first = f.prepare(source); verify(f, first); f.context->commit(first);
    const auto oldHeight = first.document->getDocumentHeight();
    height = 48;
    auto next = f.prepare(source + "\nMore."); verify(f, next, true);
    // Last. gains paragraph spacing after append, so only First. and Stable after badge. can be cloned.
    check(next.profile.reusedRenderObjectBlockCount == 2, "stable text after the custom block was rebuilt");
    check(next.document->getDocumentHeight() > oldHeight, "custom measurement was reused");
    check(first.document->getDocumentHeight() == oldHeight, "old custom publication mutated");
    f.context->commit(next);
    ResourceSizeRegistry::shared().publish("https://example.test/resized", {120, 60, 0});
    auto resized = f.prepare(next.parsedDocument.content + " Again.");
    check(resized.profile.reusedRenderObjectBlockCount == 3, "stable text on both sides should be reused");
    verify(f, resized);
    ResourceSizeRegistry::shared().clear();

    Fixture images(fonts);
    auto imageProvider = std::make_shared<TestElementProvider>(height);
    registry.registerProvider(CustomElementKey::image(), imageProvider);
    images.elements = registry.snapshot();
    images.builder->setCustomElementRegistry(images.elements);
    const std::string gallery = "![one](https://example.test/one)\n\nMiddle.\n\n"
                                "> ![two](https://example.test/two)\n\n[Link](https://example.test)\n\nTail.";
    auto original = images.prepare(gallery);
    verify(images, original, true);
    images.context->commit(original);
    const auto before = original.document->getDocumentHeight();
    height += 24;
    auto appended = images.prepare(gallery + " more");
    verify(images, appended, true);
    check(appended.profile.reusedRenderObjectBlockCount == 2, "expected only Middle and Link to be reused");
    check(appended.document->getDocumentHeight() == before + 48, "both image heights must be refreshed");
    check(original.document->getDocumentHeight() == before, "old image publication mutated");
    check(images.context->commit(appended), "failed to commit resized images");

    // Append through a stable image and a quoted image, then change only the
    // host-provided label. Source and geometry alone cannot validate playback.
    auto stable = images.prepare(gallery + " more text");
    verify(images, stable, true);
    check(images.context->commit(stable), "failed to commit stable images");
    const auto previousText = stable.document->playbackFrame(INFINITY).text;
    imageProvider->label = "Updated label";
    auto renamed = images.prepare(gallery + " more text.");
    verify(images, renamed, true);
    check(renamed.document->playbackFrame(INFINITY).text.find(imageProvider->label) != std::string::npos,
          "playback retained an obsolete image label");
    check(stable.document->playbackFrame(INFINITY).text == previousText, "previous playback changed");
    check(images.context->commit(renamed), "failed to commit updated image labels");

    imageProvider->failed = true;
    auto fallback = images.prepare(gallery + " more text..");
    verify(images, fallback, true);
    check(images.context->commit(fallback), "failed to commit fallback");
    imageProvider->failed = false;
    auto recovered = images.prepare(gallery + " more text...", true);
    verify(images, recovered, true);

    // The visible prefix stays byte-identical across these two updates. The
    // host can still resize an earlier image while the next URL is incomplete.
    Fixture pendingImages(fonts);
    pendingImages.elements = registry.snapshot();
    pendingImages.builder->setCustomElementRegistry(pendingImages.elements);
    const std::string partial = gallery + "\n\n![three](https://example.test/";
    auto hidden = pendingImages.prepare(partial);
    check(hidden.presentation.pending(), "expected an incomplete image");
    verify(pendingImages, hidden);
    check(pendingImages.context->commit(hidden), "failed to commit hidden tail");
    height += 12;
    auto extended = pendingImages.prepare(partial + "more");
    check(extended.presentation.pending() && extended.presentation.sourceEnd == hidden.presentation.sourceEnd,
          "expected the same hidden tail boundary");
    check(extended.document->getDocumentHeight() == hidden.document->getDocumentHeight() + 24,
          "pending tail masked a custom image resize");
    verify(pendingImages, extended, true);
    check(pendingImages.context->commit(extended), "failed to commit extended tail");
    auto complete = pendingImages.prepare(partial + "more)", true);
    verify(pendingImages, complete, true);
}

void stableLineContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    // Exercise both narrow and wide wraps, carried words, numeric fixups
    // and a suffix without any usable break checkpoint.
    for (int width : {79, 173, 346}) {
        Fixture f(fonts);
        f.param->maxWidth = width;
        std::string source;
        for (int i = 0; i < 80; ++i) source += "段落 Alpha 12.34，中文 test。";
        auto base = f.prepare(source);
        check(f.context->commit(base), "wrap checkpoint baseline");
        for (const auto* part : {"新增 Beta 34", ".56，中文", " append office", "     123", "。重排 XY", " tail"}) {
            source += part;
            auto next = f.prepare(source);
            verify(f, next, true);
            const auto* tx = next.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction();
            check(tx && tx->resumedLines > 8, "long paragraph lost its prefix");
            check(f.context->commit(next), "wrap checkpoint commit");
        }
        source.replace(0, std::string("段落").size(), "替换");
        verify(f, f.prepare(source), true);
        verify(f, base, true);
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 149;
        std::string source;
        for (int i = 0; i < 24; ++i) source += "ABC 123 中文（测试）";
        auto base = f.prepare(source);
        check(f.context->commit(base), "simple LTR baseline");
        const auto* tx = base.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction();
        check(tx && tx->simpleTextRun, "plain text was not classified");
        for (const auto* tail : {"。Tail", " 123.45", "e\u0301", "\u2028next", "\u2029after", "\u2067abc\u2069"}) {
            auto next = f.prepare(source + tail);
            verify(f, next, true);
        }
        verify(f, base, true);
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 144;
        std::string source;
        for (int i = 0; i < 100; ++i) source += "中文 Markline office。";
        auto first = f.prepare(source);
        check(f.context->commit(first), "line sharing baseline");
        auto next = f.prepare(source + "tail");
        const auto paragraph = [](const StreamPreparedDocument& entry) {
            return dynamic_cast<const ParagraphRenderNode*>(entry.document->getRenderTree()->layoutRoot()->children().front());
        };
        const auto* a = paragraph(first);
        const auto* b = paragraph(next);
        check(a && b && a->fragmentProjection() && b->fragmentProjection(), "missing long paragraph");
        const auto& line = a->paragraphTransaction()->paragraphFrame.lines.front();
        const auto& shared = b->paragraphTransaction()->paragraphFrame.lines.front();
        check(&line.children.front() == &shared.children.front(), "stable frames copied");
#if defined(DEBUG) && DEBUG
        check(b->paragraphTransaction()->textRuntimes().front().profile.reusedCoverageBytes > 0,
              "validated Han/Latin prefix repeated font coverage");
#endif
        auto detached = shared;
        detached.children.edit()[0].x += 1;
        check(line.children.front().x != detached.children.front().x, "line write leaked to a reader");
        check(&a->fragmentProjection()->fragments.front() == &b->fragmentProjection()->fragments.front(),
              "stable fragment page copied");
        verify(f, next, true);
        verify(f, first, true);
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 140;
        std::string source;
        for (int i = 0; i < 20; ++i) source += "growing office text Markline ";
        auto prefix = f.prepare(source);
        check(f.context->commit(prefix), "trailing space checkpoint");
        auto next = f.prepare(source + "Streaming");
        verify(f, next, true);
        const auto* tx = next.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction();
        check(tx && tx->resumedLines > 2, "space before packet discarded open paragraph");
        for (const auto* suffix : {" \nhard break", "\nsoft break", "\tword", "**bold**", "中文"})
            verify(f, f.prepare(source + suffix), true);
        verify(f, prefix, true);
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 140;
        std::string text;
        for (int i = 0; i < 20; ++i) text += "a growing paragraph with office words ";
        text += "of";
        auto before = f.prepare(text);
        check(f.context->commit(before), "wrapped paragraph baseline");
        for (const auto* suffix : {"f", "ice", " and a much longer ending", " 中文"}) {
            text += suffix;
            auto next = f.prepare(text);
            verify(f, next, true);
            const auto* tx = next.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction();
            check(tx && tx->resumedLines > 2, "single-script run did not retain stable wraps");
            check(f.context->commit(next), "wrapped line update");
        }
        verify(f, before, true);
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 152;
        const std::string base = "one two three four five six seven eight\nsecond line\ntail";
        const auto metadata = [](const StreamPreparedDocument& entry) {
            const auto* block = entry.document->getRenderTree()->layoutRoot()->children().front();
            const auto* tx = block->paragraphTransaction();
            check(tx && !tx->paragraphFrame.lines.empty() && !tx->paragraphFrame.lines.front().children.empty(),
                  "missing terminal paragraph frames");
            return tx->paragraphFrame.lines.front().children.front().item.metadataOwner;
        };
        auto a = f.prepare(base);
        check(f.context->commit(a), "paragraph checkpoint baseline");
        auto b = f.prepare(base + " grows");
        check(metadata(a) && metadata(a) == metadata(b), "explicit break did not resume layout");
        const auto paragraph = [](const StreamPreparedDocument& entry) {
            return dynamic_cast<const ParagraphRenderNode*>(entry.document->getRenderTree()->layoutRoot()->children().front());
        };
        const auto& prior = paragraph(a)->fragmentProjection();
        const auto& current = paragraph(b)->fragmentProjection();
        check(prior && current && current->reusedLines >= 2 &&
              prior->fragments.front().retainedGlyphRun &&
              prior->fragments.front().retainedGlyphRun == current->fragments.front().retainedGlyphRun,
              "stable lines lost their immutable paint payload");
#if defined(DEBUG) && DEBUG
        check(b.profile.reusedPlaybackRows >= 2, "explicit lines lost their playback rows");
#endif
        verify(f, b, true);
        check(f.context->commit(b), "paragraph checkpoint commit");
        auto chinese = f.prepare(base + " grows 中文，Markline 2.0。");
        check(metadata(chinese) == metadata(b), "mixed LTR tail discarded explicit checkpoint");
        verify(f, chinese, true);
        auto edited = f.prepare("new" + base.substr(3) + " grows again");
        check(metadata(edited) != metadata(b), "edited paragraph resumed prior prefix");
        verify(f, edited, true);
        verify(f, a, true);
    }
    {
        Fixture mixed(fonts);
        mixed.param->maxWidth = 119;
        std::string source;
        for (int i = 0; i < 12; ++i) source += "中文排版 Markline 2.0，测试（ABC）和 office。";
        source += "中文of";
        auto initial = mixed.prepare(source);
        check(mixed.context->commit(initial), "mixed wrap baseline");
        for (const auto* suffix : {"f", "ice", "，", "下一行", "（", "API", "）", "……", "中文 A"}) {
            source += suffix;
            auto next = mixed.prepare(source);
            verify(mixed, next, true);
            const auto* block = next.document->getRenderTree()->layoutRoot()->children().front();
            const auto* tx = block->paragraphTransaction();
            const auto* paragraph = dynamic_cast<const ParagraphRenderNode*>(block);
            check(tx && tx->resumedLines > 2 && tx->resumedLines < tx->paragraphFrame.lines.size(),
                  "mixed soft wraps did not resume before the mutable tail");
            check(paragraph && paragraph->fragmentProjection() &&
                  paragraph->fragmentProjection()->reusedLines == tx->resumedLines, "soft wrap projection rebuilt");
#if defined(DEBUG) && DEBUG
            check(next.profile.reusedPlaybackRows > 2, "soft wrap playback rebuilt");
            check(tx && !tx->textRuntimes().empty() &&
                  tx->textRuntimes().front().profile.reusedShapingRuns > 0,
                  "mixed wrap did not directly reuse resolved runs");
#endif
            check(mixed.context->commit(next), "mixed wrap append");
        }
        verify(mixed, initial, true);
        mixed.param->maxWidth = 175;
        auto wider = mixed.prepare(source + " width");
        verify(mixed, wider, true);
        check(!wider.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction()->resumedLines,
              "changed width resumed lines");
#if defined(DEBUG) && DEBUG
        const auto* tx = wider.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction();
        check(tx && !tx->textRuntimes().empty() && !tx->textRuntimes().front().profile.reusedShapingRuns,
              "changed constraints resumed prior paragraph");
#endif
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 131;
        std::string text = "首行中文 English （标题）\n**粗体 ABC** 正文，第三段  \n增长片段 of";
        auto initial = f.prepare(text);
        check(f.context->commit(initial), "styled mixed baseline");
        for (const auto* suffix : {"fice", "。", " 第二句", " **new** 再次增长", "，end"}) {
            text += suffix;
            auto next = f.prepare(text);
            verify(f, next, true);
            check(f.context->commit(next), "styled mixed update");
        }
        verify(f, initial, true);
    }
}

void everyPrefixMatchesFull(const std::shared_ptr<const PortableFontCollection>& fonts) {
    stableLineContracts(fonts);
    {
        Fixture f(fonts);
        f.param->maxWidth = 152;
        const std::string base = "one two three four five six seven eight\nsecond line\ntail";
        auto b = f.prepare(base + " grows");
        check(f.context->commit(b), "unsafe paragraph baseline");
        for (const auto* tail : {" אבג", " e\u0301", " 👩\u200d💻", " 中\uFE0F", " \u2067abc\u2069"}) {
            auto mixed = f.prepare(base + " grows" + tail);
            check(!mixed.document->getRenderTree()->layoutRoot()->children().front()->paragraphTransaction()->resumedLines, "unsafe paragraph resumed previous lines");
            verify(f, mixed, true);
        }
    }
    {
        Fixture f(fonts);
        f.param->maxWidth = 110;
        std::string mixed;
        for (int i = 0; i < 16; ++i) mixed += "abc 中文 אבג 123 مرحبا office ";
        for (const auto* tail : {"**mix", "ed** e", "\u0301", " 👩", "\u200d💻", " סוף", "  \nnext"}) {
            mixed += tail;
            auto next = f.prepare(mixed);
            verify(f, next, true);
            check(f.context->commit(next), "mixed paragraph baseline");
        }
    }
    const std::string source = "# Heading\n\nStable **text** and [link][ref].\n\n## \n\n```text\n\n\ncode\n```\n\n"
        "| a | b |\n|---|---|\n| one | two |\n\n$$\nx+y\n\nsecond line\n$$\n\n[ref]: https://example.test/resolved\n\nEnd.";
    for (bool math : {false, true}) {
        Fixture f(fonts, true, math);
        for (size_t end = 1; end <= source.size(); ++end) {
            auto next = f.prepare(source.substr(0, end));
            try { verify(f, next); }
            catch (const std::exception& error) {
                throw std::runtime_error("prefix " + std::to_string(end) + ": " + error.what());
            }
            f.context->commit(next);
        }
        auto final = f.prepare(source, true); verify(f, final, true);
    }
}

void emptyBlockAndFenceContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    const std::string prefix = "First paragraph.\n\nSecond paragraph.\n\n";
    for (const std::string marker : {"#", "##", "######"}) {
        for (const std::string suffix : {"", " ", "\t"}) {
            Fixture f(fonts);
            auto empty = f.prepare(prefix + marker + suffix);
            verify(f, empty);
            check(f.context->commit(empty), "empty heading invalidated baseline");
            auto next = f.prepare(empty.parsedDocument.content + " Heading\n\nTail.");
            check(next.profile.parse.mode == StreamParseMode::Incremental, "empty heading caused second full parse");
            verify(f, next);
        }
    }
    for (const std::string marker : {"```", "~~~~"}) {
        for (const std::string indent : {"", " ", "   "}) {
            for (const std::string newline : {"\n", "\r\n"}) {
                for (int blankLines : {0, 1, 3}) {
                    Fixture f(fonts);
                    std::string source = prefix + indent + marker + "text" + newline;
                    for (int i = 0; i < blankLines; ++i) source += newline;
                    auto empty = f.prepare(source);
                    verify(f, empty);
                    check(f.context->commit(empty), "empty fence invalidated baseline");
                    for (const auto& tail : {"first", " second", " third"}) {
                        source += tail;
                        auto next = f.prepare(source);
                        check(next.profile.parse.mode == StreamParseMode::Incremental, "blank code line lost opening fence");
                        verify(f, next);
                        check(f.context->commit(next), "code tail invalidated baseline");
                    }
                    source += newline + indent + marker + newline + newline + "After.";
                    auto closed = f.prepare(source); verify(f, closed, true);
                    check(closed.profile.parse.mode == StreamParseMode::Incremental, "closing fence caused full parse");
                }
            }
        }
    }
}

void pendingFenceHeaders(const std::shared_ptr<const PortableFontCollection>& fonts) {
    for (const std::string prefix : {"", "Before.\n\n", "> Before.\n>\n> ", "- Before\n\n  ", "```text\n```\n\nBefore.\n\n"}) {
        for (const std::string header : {"```", "```ko", "```kotlin", "~~~cpp"}) {
            Fixture f(fonts);
            auto next = f.prepare(prefix + header);
            check(next.presentation.pending() && next.presentation.sourceEnd <= prefix.size(), "unfinished fence header was exposed");
            verify(f, next);
            check(f.context->commit(next), "pending fence baseline failed");
            auto finished = f.prepare(prefix + header, true);
            verify(f, finished);
            check(finished.document->getPresentationSourceEnd() < 0, "finish kept pending fence hidden");
        }
    }
}

void mathPolicyContracts(const std::shared_ptr<const PortableFontCollection>& fonts) {
    for (const std::string syntax : {"$$", "\\[literal\\]", "```text\n$$\n```"}) {
        for (bool enabled : {false, true}) {
            Fixture f(fonts, true, enabled);
            auto first = f.prepare("First.\n\nSecond.\n\n" + syntax + "\n\nTail.");
            verify(f, first); check(f.context->commit(first), "math baseline failed");
            auto next = f.prepare(first.parsedDocument.content + " More.");
            check(next.profile.parse.mode == (enabled ? StreamParseMode::FullFallback : StreamParseMode::Incremental),
                "math guard ignored effective extension policy");
            verify(f, next, true);
        }
    }
}

std::string read(const char* path) {
    std::ifstream input(path, std::ios::binary);
    check(bool(input), "missing input file");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

// Deterministic playback-clock experiment. Construction runs synchronously
// outside the simulated clock: this measures pacing, not build/GPU latency.
void pacing(const std::shared_ptr<const PortableFontCollection>& fonts, const std::string& source,
    double rate, int hz, bool carry, double catchupSeconds = 0, double maxMultiplier = 1) {
    Fixture fixture(fonts, true, true);
    std::shared_ptr<RenderDocument> current, pending, finalDocument;
    PlaybackFrame frame;
    size_t packet = 0;
    double discarded = 0, queuedUnits = 0, lastInput = 0, completeAt = -1, targetRate = rate;
    const auto install = [&](const std::shared_ptr<RenderDocument>& document, bool resume) {
        const int offset = resume ? frame.sourceEnd : -1;
        current = document;
        frame = current->playbackFrame(0, offset, false);
        if (frame.progress == 0 && !frame.complete && std::isfinite(frame.nextProgress))
            frame = current->playbackFrame(current->advancePlaybackProgress(0, frame.nextProgress), -1, false);
    };
    for (int tick = 0; tick <= hz * 120; ++tick) {
        const double time = double(tick) / hz;
        while (packet < 200 && packet * 0.05 <= time + 1e-9) {
            ++packet;
            size_t end = source.size() * packet / 200;
            while (end < source.size() && (static_cast<unsigned char>(source[end]) & 0xc0) == 0x80) ++end;
            auto prepared = fixture.prepare(source.substr(0, end), packet == 200);
            fixture.context->commit(prepared);
            if (!current) install(prepared.document, false);
            else if (!frame.complete) pending = prepared.document;
            else install(prepared.document, true);
            if (packet == 200) {
                finalDocument = prepared.document; lastInput = time;
                const auto resumed = finalDocument->playbackFrame(0, frame.sourceEnd, false);
                double remaining = 0;
                finalDocument->advancePlaybackProgress(resumed.progress, resumed.total, {}, &remaining);
                queuedUnits = resumed.total - remaining;
                if (catchupSeconds > 0.3) {
                    // Include the 0.3-second linear ramp in the target estimate.
                    const double requested = (queuedUnits - rate * 0.15) / (catchupSeconds - 0.15);
                    targetRate = std::max(rate, std::min(rate * maxMultiplier, requested));
                }
            }
        }
        if (tick > 0 && current && !frame.complete) {
            const double ramp = packet == 200 ? std::max(0.0, std::min(1.0, (time - lastInput) / 0.3)) : 0;
            double budget = (rate + (targetRate - rate) * ramp) / hz;
            for (int segment = 0; segment < (carry ? 2 : 1); ++segment) {
                double remaining = 0;
                const double progress = current->advancePlaybackProgress(frame.progress, budget, {}, &remaining);
                frame = current->playbackFrame(progress, -1, false);
                if (!frame.complete || !pending) break;
                auto next = std::move(pending);
                install(next, true);
                if (!carry) discarded += remaining;
                if (remaining <= 0 || frame.complete) break;
                budget = remaining;
            }
        }
        if (packet == 200 && !pending && current == finalDocument && frame.complete) { completeAt = time; break; }
    }
    check(completeAt >= 0, "pacing did not complete");
    std::cout << "{\"rate\":" << rate << ",\"hz\":" << hz << ",\"carry\":" << carry
        << ",\"catchupTargetSeconds\":" << catchupSeconds << ",\"maxMultiplier\":" << maxMultiplier << ",\"targetRate\":" << targetRate
        << ",\"lastInputSeconds\":" << lastInput << ",\"tailRevealSeconds\":" << completeAt - lastInput
        << ",\"queuedVisibleUnits\":" << queuedUnits << ",\"discardedBudget\":" << discarded << "}\n";
}

void benchmark(const std::shared_ptr<const PortableFontCollection>& fonts, const std::string& gallery, int round) {
    // Fixed byte boundaries; no callback scheduling, UI, sleep or GPU is timed.
    const bool math = std::getenv("MARKLINE_BENCHMARK_NO_MATH") == nullptr;
    Fixture f(fonts, true, math);
    uint64_t total = 0, parse = 0, layout = 0, playback = 0;
    size_t fallback = 0, full = 0, reused = 0, invalid = 0;
    size_t prior = 0;
    std::ofstream trace;
    if (const char* path = std::getenv("MARKLINE_BENCHMARK_TRACE")) trace.open(path, std::ios::app);
    const auto run = [&](size_t end, bool finish, size_t index) {
        const std::string source = gallery.substr(0, end);
        const auto start = std::chrono::steady_clock::now();
        auto prepared = f.prepare(source, finish);
        const bool committed = f.context->commit(prepared);
        total += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
#if defined(DEBUG) && DEBUG
        parse += prepared.profile.parse.parseNanoseconds;
        layout += prepared.profile.layoutNanoseconds;
        playback += prepared.profile.playbackPreparationNanoseconds;
#endif
        fallback += prepared.profile.parse.mode == StreamParseMode::FullFallback;
        full += prepared.profile.parse.mode == StreamParseMode::Full;
        reused += prepared.profile.reusedRenderObjectBlockCount;
        invalid += !committed;
        if (trace) trace << round << ',' << index << ',' << end << ',' << static_cast<int>(prepared.profile.parse.mode)
            << ',' << prepared.profile.parse.fallbackReason << ',' << prepared.difference.unchangedPrefixBlockCount
            << ',' << prepared.profile.reusedRenderObjectBlockCount << ',' << committed << ',' << prepared.profile.totalNanoseconds / 1e6 << '\n';
        if (index % 25 == 0 || finish) verify(f, prepared);
    };
    for (size_t i = 1; i <= 200; ++i) {
        size_t end = gallery.size() * i / 200;
        while (end < gallery.size() && (static_cast<unsigned char>(gallery[end]) & 0xc0) == 0x80) ++end;
        if (end > prior) { run(end, false, i); prior = end; }
    }
    run(gallery.size(), true, 201);
    std::cout << "{\"round\":" << round << ",\"bytes\":" << gallery.size() << ",\"buildMs\":" << total / 1e6
        << ",\"parseMs\":" << parse / 1e6 << ",\"layoutMs\":" << layout / 1e6 << ",\"playbackMs\":" << playback / 1e6
        << ",\"fallback\":" << fallback << ",\"full\":" << full << ",\"baselineRejected\":" << invalid << ",\"reusedBlocks\":" << reused << "}\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        check(argc >= 2, "usage: test FONT [--benchmark GALLERY]");
        std::shared_ptr<const PortableFontCollection> fonts;
        if (std::string(argv[1]) == "system") fonts = PortableFontCollection::createSystem();
        else {
            HarfBuzzFontBlob body; body.familyName = "Body";
            const auto data = read(argv[1]); body.data.assign(data.begin(), data.end());
            HarfBuzzFontBlob fallback; fallback.familyName = "Symbols";
            const auto fallbackData = read(MARKLINE_STREAM_TEST_FALLBACK_FONT);
            fallback.data.assign(fallbackData.begin(), fallbackData.end());
            std::vector<HarfBuzzFontBlob> assets{std::move(body), std::move(fallback)};
#ifdef MARKLINE_STREAM_TEST_EMOJI_FONT
            HarfBuzzFontBlob emoji; emoji.familyName = "Emoji";
            const auto emojiData = read(MARKLINE_STREAM_TEST_EMOJI_FONT);
            emoji.data.assign(emojiData.begin(), emojiData.end());
            assets.push_back(std::move(emoji));
#endif
            fonts = PortableFontCollection::create(assets);
        }
        check(bool(fonts), "font unavailable");
        PortablePlatformScope scope(fonts);
        if (argc == 3 && std::string(argv[2]) == "--stable-lines") {
            stableLineContracts(fonts);
            std::cout << "Stable line layout, paint and playback parity passed\n";
        } else if (argc == 4 && std::string(argv[2]) == "--pacing") {
            const auto source = read(argv[3]);
            for (double rate : {420.0, 4800.0}) for (int hz : {60, 120})
                for (bool carry : {false, true}) pacing(fonts, source, rate, hz, carry);
            for (double limit : {2.0, 4.0, 6.0}) pacing(fonts, source, 420, 60, true, 3, limit);
        } else if (argc == 4 && (std::string(argv[2]) == "--verify-gallery" ||
                                 std::string(argv[2]) == "--verify-gallery-images")) {
            const auto source = read(argv[3]);
            double imageHeight = 48;
            Fixture fixture(fonts, true, true);
            fixture.builder->setPrefersSplitPlan(true);
            if (std::string(argv[2]) == "--verify-gallery-images") {
                CustomElementRegistry registry;
                registry.registerProvider(CustomElementKey::image(), std::make_shared<TestElementProvider>(imageHeight));
                fixture.elements = registry.snapshot();
                fixture.builder->setCustomElementRegistry(fixture.elements);
            }
            for (size_t i = 1; i <= 200; ++i) {
                size_t end = source.size() * i / 200;
                while (end < source.size() && (static_cast<unsigned char>(source[end]) & 0xc0) == 0x80) ++end;
                auto prepared = fixture.prepare(source.substr(0, end));
                try { verify(fixture, prepared); checkSplitPlans(prepared.document); }
                catch (const std::exception& error) {
                    throw std::runtime_error("gallery packet " + std::to_string(i) + ": " + error.what());
                }
                fixture.context->commit(prepared);
            }
            auto final = fixture.prepare(source, true);
            verify(fixture, final, true);
            checkSplitPlans(final.document);
            std::cout << "Gallery: all 200 packets and finish match full-build geometry and playback\n";
        } else if (argc == 4 && std::string(argv[2]) == "--benchmark") {
            const auto gallery = read(argv[3]);
            for (int round = 0; round < 5; ++round) benchmark(fonts, gallery, round);
        } else {
            projectionReuseContracts(fonts, std::string(argv[1]) == "system");
            splitPublicationContracts(fonts);
            sharedFragmentContracts(fonts);
            growingFenceSyntaxContracts();
            growingBlockContracts(fonts);
            fragmentDataContracts();
            stableIdGrowthContracts();
            codeSourceMapContracts(fonts);
            codeBatchContracts(fonts);
            sourceSnapshotContracts(fonts);
            projectedFrameContracts(fonts);
            segmentedPlanContracts(fonts);
            fenceContinuationContracts(fonts);
            frozenFencePages(fonts);
            growingFencePlaybackContracts(fonts);
            playbackBoundaryContracts(fonts);
            playbackBudgetContracts(fonts);
            displayCopyContracts(fonts);
            reuseEnvironmentContracts(fonts);
            fallbackContracts(fonts);
            everyPrefixMatchesFull(fonts);
            externalInputContracts(fonts);
            const bool firstPhase = argc == 3 && std::string(argv[2]) == "--phase1";
            if (!firstPhase) { emptyBlockAndFenceContracts(fonts); pendingFenceHeaders(fonts); }
            if (!firstPhase && !(argc == 3 && std::string(argv[2]) == "--phase2")) mathPolicyContracts(fonts);
            std::cout << "Stream fallback reuse: full-build geometry, paint, selection and playback parity passed\n";
        }
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n'; return 1;
    }
}
