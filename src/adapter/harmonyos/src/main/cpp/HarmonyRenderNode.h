#pragma once
#include "HarmonyGraphics.h"
#include <arkui/native_node.h>
#include <memory>
#include <vector>

namespace md {
struct HarmonyNodeFrame {
    double width = 0, height = 0, density = 1;
    double originX = 0, originY = 0, offsetX = 0, clipLeft = 0, clipTop = 0;
    double visibleHeight = 0;
    bool revealing = false;
    std::vector<double> clips;
};
class HarmonyRenderNode final {
public:
    static std::unique_ptr<HarmonyRenderNode> create(ArkUI_NodeContentHandle content, bool body);
    ~HarmonyRenderNode();
    void requestFrame() { api_->markDirty(node_, NODE_NEED_RENDER); }
    void reveal(const std::shared_ptr<void>& paint, bool revealing, const std::vector<double>& clips, double visibleHeight);
    void update(std::shared_ptr<void> owner, HarmonyGraphics* graphics, HarmonyNodeFrame frame);
private:
    explicit HarmonyRenderNode(ArkUI_NodeContentHandle content);
    static void receive(ArkUI_NodeCustomEvent* event);
    void draw(ArkUI_DrawContext* context) noexcept;
    ArkUI_NativeNodeAPI_1* api_ = nullptr;
    ArkUI_NodeContentHandle content_ = nullptr;
    void resizeRoot(double height);
    ArkUI_NodeHandle root_ = nullptr;
    ArkUI_NodeHandle node_ = nullptr;
    bool parented_ = false;
    std::shared_ptr<void> owner_;
    HarmonyGraphics* graphics_ = nullptr;
    HarmonyNodeFrame frame_;
    bool attached_ = false;
    bool sized_ = false;
};
}
