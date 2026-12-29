#include "HarmonyRenderNode.h"
#include <arkui/native_interface.h>
#include <native_drawing/drawing_canvas.h>
#include <native_drawing/drawing_path.h>
#include <native_drawing/drawing_rect.h>
#include <cmath>
#include <stdexcept>

namespace md {
namespace {
void checked(int32_t code) { if (code != 0) throw std::runtime_error("ArkUI native node operation failed"); }
}
HarmonyRenderNode::HarmonyRenderNode(ArkUI_NodeContentHandle content) : content_(content) {
    api_ = static_cast<ArkUI_NativeNodeAPI_1*>(OH_ArkUI_QueryModuleInterfaceByName(ARKUI_NATIVE_NODE, "ArkUI_NativeNodeAPI_1"));
    if (!api_ || !content_) throw std::invalid_argument("Native node content unavailable");
}
std::unique_ptr<HarmonyRenderNode> HarmonyRenderNode::create(ArkUI_NodeContentHandle content, bool body) {
    std::unique_ptr<HarmonyRenderNode> result(new HarmonyRenderNode(content));
    result->node_ = result->api_->createNode(ARKUI_NODE_CUSTOM);
    if (!result->node_) throw std::bad_alloc();
    checked(result->api_->addNodeCustomEventReceiver(result->node_, receive));
    checked(result->api_->registerNodeCustomEvent(result->node_, ARKUI_NODE_CUSTOM_EVENT_ON_DRAW, 1, result.get()));
    // Only the main surface drives layout. Hosted block layers keep their own
    // viewport, including pinned layers and independently scrolling content.
    if (body) {
        auto* api = result->api_;
        auto root = result->root_ = api->createNode(ARKUI_NODE_STACK);
        if (!root) throw std::bad_alloc();
        ArkUI_NumberValue align{}, clip{};
        align.i32 = ARKUI_ALIGNMENT_TOP_START;
        clip.i32 = 1;
        ArkUI_AttributeItem alignItem{&align, 1}, clipItem{&clip, 1};
        checked(api->setAttribute(root, NODE_STACK_ALIGN_CONTENT, &alignItem));
        checked(api->setAttribute(root, NODE_CLIP, &clipItem));
        checked(api->addChild(root, result->node_));
        result->parented_ = true;
    }
    checked(OH_ArkUI_NodeContent_AddNode(content, body ? result->root_ : result->node_));
    result->attached_ = true;
    return result;
}
HarmonyRenderNode::~HarmonyRenderNode() {
    if (!node_ || !api_) return;
    if (attached_) OH_ArkUI_NodeContent_RemoveNode(content_, root_ ? root_ : node_);
    if (parented_) api_->removeChild(root_, node_);
    if (root_) api_->disposeNode(root_);
    api_->unregisterNodeCustomEvent(node_, ARKUI_NODE_CUSTOM_EVENT_ON_DRAW);
    api_->removeNodeCustomEventReceiver(node_, receive);
    api_->disposeNode(node_);
}
// ArkUI measures the clipped Stack, while the drawing child always keeps
// its full document extent. Reveal frames never resize the paint surface.
void HarmonyRenderNode::resizeRoot(double height) {
    if (!root_ || (sized_ && height == frame_.visibleHeight)) return;
    ArkUI_NumberValue value{};
    value.f32 = static_cast<float>(height);
    ArkUI_AttributeItem item{&value, 1};
    checked(api_->setAttribute(root_, NODE_HEIGHT, &item));
}
void HarmonyRenderNode::update(std::shared_ptr<void> owner, HarmonyGraphics* graphics, HarmonyNodeFrame frame) {
    if (!std::isfinite(frame.visibleHeight) || frame.visibleHeight < 0 ||
        (!owner && !owner_) || (!graphics && !graphics_) || !std::isfinite(frame.width) || !std::isfinite(frame.height) ||
        !std::isfinite(frame.density) || frame.width < 0 || frame.height < 0 || frame.density <= 0 || frame.clips.size() % 4)
        throw std::invalid_argument("Invalid native drawing frame");
    // Repeated visibility/playback notifications can describe the same frame.
    // A new paint owner still invalidates even when its geometry is unchanged.
    if (sized_ && frame.visibleHeight == frame_.visibleHeight && (!owner || owner == owner_) && (!graphics || graphics == graphics_) &&
        frame.width == frame_.width && frame.height == frame_.height && frame.density == frame_.density &&
        frame.originX == frame_.originX && frame.originY == frame_.originY && frame.offsetX == frame_.offsetX &&
        frame.clipLeft == frame_.clipLeft && frame.clipTop == frame_.clipTop &&
        frame.revealing == frame_.revealing && frame.clips == frame_.clips) return;
    ArkUI_NumberValue width[1]{}, height[1]{};
    width[0].f32 = static_cast<float>(frame.width); height[0].f32 = static_cast<float>(frame.height);
    ArkUI_AttributeItem widthItem{width, 1}, heightItem{height, 1};
    if (!sized_ || frame.width != frame_.width) {
        if (root_) checked(api_->setAttribute(root_, NODE_WIDTH, &widthItem));
        checked(api_->setAttribute(node_, NODE_WIDTH, &widthItem));
    }
    resizeRoot(frame.visibleHeight);
    if (!sized_ || frame.height != frame_.height) checked(api_->setAttribute(node_, NODE_HEIGHT, &heightItem));
    sized_ = true;
    if (owner) { owner_ = std::move(owner); graphics_ = graphics; }
    frame_ = std::move(frame);
    api_->markDirty(node_, NODE_NEED_RENDER);
}
// A tick may arrive after the slot has been rebound to another publication.
void HarmonyRenderNode::reveal(const std::shared_ptr<void>& paint, bool revealing, const std::vector<double>& clips, double visibleHeight) {
    if (!paint || paint != owner_) return;
    resizeRoot(visibleHeight);
    frame_.visibleHeight = visibleHeight;
    if (frame_.revealing == revealing && frame_.clips == clips) return;
    frame_.clips = clips;
    frame_.revealing = revealing;
    api_->markDirty(node_, NODE_NEED_RENDER);
}
void HarmonyRenderNode::receive(ArkUI_NodeCustomEvent* event) {
    if (!event || OH_ArkUI_NodeCustomEvent_GetEventType(event) != ARKUI_NODE_CUSTOM_EVENT_ON_DRAW) return;
    auto* self = static_cast<HarmonyRenderNode*>(OH_ArkUI_NodeCustomEvent_GetUserData(event));
    if (self) self->draw(OH_ArkUI_NodeCustomEvent_GetDrawContextInDraw(event));
}
void HarmonyRenderNode::draw(ArkUI_DrawContext* context) noexcept {
    if (!context || !graphics_ || !owner_) return;
    auto* canvas = static_cast<OH_Drawing_Canvas*>(OH_ArkUI_DrawContext_GetCanvas(context));
    if (!canvas) return;
    OH_Drawing_CanvasSave(canvas);
    try {
        OH_Drawing_CanvasScale(canvas, frame_.density, frame_.density);
        auto* clip = OH_Drawing_RectCreate(frame_.clipLeft, frame_.clipTop, frame_.width, frame_.height);
        if (!clip) throw std::bad_alloc();
        OH_Drawing_CanvasClipRect(canvas, clip, INTERSECT, false); OH_Drawing_RectDestroy(clip);
        if (frame_.revealing) {
            auto* path = OH_Drawing_PathCreate();
            if (!path) throw std::bad_alloc();
            for (size_t i = 0; i < frame_.clips.size(); i += 4) {
                const float x = frame_.clips[i] - frame_.originX - frame_.offsetX;
                const float y = frame_.clips[i + 1] - frame_.originY;
                OH_Drawing_PathAddRect(path, x, y, x + frame_.clips[i + 2], y + frame_.clips[i + 3], PATH_DIRECTION_CW);
            }
            OH_Drawing_CanvasClipPath(canvas, path, INTERSECT, false); OH_Drawing_PathDestroy(path);
        }
        OH_Drawing_CanvasTranslate(canvas, -frame_.offsetX, 0);
        FrameRect visible;
        auto* bounds = OH_Drawing_RectCreate(0, 0, 0, 0);
        if (!bounds) throw std::bad_alloc();
        OH_Drawing_CanvasGetLocalClipBounds(canvas, bounds);
        visible = {OH_Drawing_RectGetLeft(bounds), OH_Drawing_RectGetTop(bounds),
            OH_Drawing_RectGetWidth(bounds), OH_Drawing_RectGetHeight(bounds)};
        OH_Drawing_RectDestroy(bounds);
        graphics_->drawTo(canvas, visible);
    } catch (...) {
        // Never unwind through ArkUI's C callback. Preparation failures are
        // rejected before publication; a runtime allocation failure skips this draw.
    }
    OH_Drawing_CanvasRestore(canvas);
}
}
