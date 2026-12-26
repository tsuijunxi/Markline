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
#include "BlockContainerMountSpec.h"
#include "RenderNode.h"
#include "ParagraphRenderNode.h"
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
#include <iostream>
#include <iterator>
#include <stdexcept>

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

void everyPrefixMatchesFull(const std::shared_ptr<const PortableFontCollection>& fonts) {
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
            fonts = PortableFontCollection::create({body, fallback});
        }
        check(bool(fonts), "font unavailable");
        PortablePlatformScope scope(fonts);
        if (argc == 4 && std::string(argv[2]) == "--pacing") {
            const auto source = read(argv[3]);
            for (double rate : {420.0, 4800.0}) for (int hz : {60, 120})
                for (bool carry : {false, true}) pacing(fonts, source, rate, hz, carry);
            for (double limit : {2.0, 4.0, 6.0}) pacing(fonts, source, 420, 60, true, 3, limit);
        } else if (argc == 4 && (std::string(argv[2]) == "--verify-gallery" ||
                                 std::string(argv[2]) == "--verify-gallery-images")) {
            const auto source = read(argv[3]);
            double imageHeight = 48;
            Fixture fixture(fonts, true, true);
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
                try { verify(fixture, prepared); }
                catch (const std::exception& error) {
                    throw std::runtime_error("gallery packet " + std::to_string(i) + ": " + error.what());
                }
                fixture.context->commit(prepared);
            }
            auto final = fixture.prepare(source, true);
            verify(fixture, final, true);
            std::cout << "Gallery: all 200 packets and finish match full-build geometry and playback\n";
        } else if (argc == 4 && std::string(argv[2]) == "--benchmark") {
            const auto gallery = read(argv[3]);
            for (int round = 0; round < 5; ++round) benchmark(fonts, gallery, round);
        } else {
            playbackBudgetContracts(fonts);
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
