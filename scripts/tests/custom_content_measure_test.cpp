#include "CustomSpecNode.h"
#include "CustomViewRenderNode.h"
#include "QuoteRenderNode.h"
#include "TableRenderNode.h"
#include "TableCellRenderNode.h"
#include "TableRowRenderNode.h"
#include "TableSectionRenderNode.h"
#include <cassert>
#include <cmath>
#include <iostream>

namespace {
class DeferredView final : public md::View {
public:
    int mutations = 0;
    void* getNativeView() override { assert(false && "measurement created a native view"); return nullptr; }
    void setX(double) override { ++mutations; }
    void setY(double) override { ++mutations; }
    void setSize(double, double, double) override { ++mutations; }
    double getWidth() override { return 24; }
    double getHeight() override { return 16; }
    double getDepth() override { return 4; }
    void setForegroundColor(const std::shared_ptr<md::Color>&) override { ++mutations; }
    void setBackgroundColor(const std::shared_ptr<md::Color>&) override { ++mutations; }
};
}

void testCustomContentMeasurement() {
    auto view = std::make_shared<DeferredView>();
    int calls = 0;
    md::CustomContentMeasureContext received;
    md::CustomSpecNode spec("widget", {}, view, [&](const md::CustomContentMeasureContext& context) {
        ++calls;
        received = context;
        return md::ResourceSize{context.constraints.maxWidth, 4800 / context.constraints.maxWidth, 4};
    });
    auto node = spec.buildRenderNode();
    assert(calls == 0);
    md::LayoutContext context;
    context.constraints.maxWidth = 240;
    context.fontName = "custom-font";
    context.fontSize = 18;
    context.fontStyle = md::Font::BOLD;
    auto first = node->measure(context);
    node->layout(context);
    assert(calls == 1);
    assert(first.height == 24 && first.ascent == 20 && first.descent == 4);
    assert(received.fontName == "custom-font" && received.fontSize == 18 && received.fontStyle == md::Font::BOLD);
    context.constraints.maxWidth = 120;
    node->layout(context);
    assert(calls == 2 && node->rect().width == 120 && node->rect().height == 44);
    auto copy = node->clone();
    context.constraints.maxWidth = 80;
    copy->measure(context);
    assert(calls == 3 && copy->intrinsicSize().height == 64 && node->intrinsicSize().height == 44);
    assert(view->mutations == 0);
    md::CustomViewRenderNode legacy(view);
    auto fixed = legacy.measure(context);
    assert(fixed.maxContentWidth == 24 && fixed.height == 20 && fixed.descent == 4);

    md::QuoteRenderNode quote;
    quote.appendChild(spec.buildRenderNode());
    context.constraints.maxWidth = 240;
    quote.measure(context);
    quote.layout(context);
    assert(received.constraints.maxWidth == 228); // 4pt rule + 8pt content inset
    assert(view->mutations == 0);
    // Table layout chooses the final content width after its intrinsic-width pass.
    md::TableRenderNode table;
    auto section = std::make_unique<md::TableSectionRenderNode>(md::RenderNodeKind::TableSection);
    auto row = std::make_unique<md::TableRowRenderNode>();
    auto cell = std::make_unique<md::TableCellRenderNode>();
    md::CustomContentMeasureContext cellContext;
    auto custom = std::make_unique<md::CustomViewRenderNode>(view, md::RenderNodeMetadata{},
        [&](const md::CustomContentMeasureContext& input) {
            cellContext = input;
            return md::ResourceSize{std::min(80.0, input.constraints.maxWidth), 4800 / input.constraints.maxWidth, 4};
        });
    auto* retained = custom.get();
    cell->appendChild(std::move(custom));
    row->appendChild(std::move(cell));
    section->appendChild(std::move(row));
    table.appendChild(std::move(section));
    table.measure(context);
    table.layout(context);
    assert(cellContext.constraints.maxWidth == 80);
    assert(retained->rect().height == 64 && view->mutations == 0);
    std::cout << "custom content: deferred, cached, constraint-aware measurement and fixed-size compatibility passed\n";
}
