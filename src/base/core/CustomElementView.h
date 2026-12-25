#pragma once

#include "CustomElement.h"
#include "View.h"

#include <utility>

namespace md {

/// Publication-local presentation wrapper. Drawable data is immutable and may
/// be shared; hosted View wrappers are not shared by independent preparations.
class CustomElementView final : public View {
   public:
    explicit CustomElementView(std::shared_ptr<const PreparedCustomElement> prepared)
        : prepared_(std::move(prepared)) {}

    const std::shared_ptr<const PreparedCustomElement>& prepared() const {
        return prepared_;
    }

    const std::shared_ptr<View>& hostedView() const {
        static const std::shared_ptr<View> empty;
        return prepared_ ? prepared_->hostedView : empty;
    }

    void* getNativeView() override {
        return hosted() ? hosted()->getNativeView() : nullptr;
    }
    void setX(double x) override {
        if (hosted())
            hosted()->setX(x);
    }
    void setY(double y) override {
        if (hosted())
            hosted()->setY(y);
    }
    void setSize(double w, double h, double d) override {
        if (hosted())
            hosted()->setSize(w, h, d);
    }
    double getWidth() override {
        return prepared_ ? prepared_->size.width : 0;
    }
    double getHeight() override {
        return prepared_ ? prepared_->size.height : 0;
    }
    double getDepth() override {
        return prepared_ ? prepared_->size.depth : 0;
    }
    void setForegroundColor(const std::shared_ptr<Color>& color) override {
        if (hosted())
            hosted()->setForegroundColor(color);
    }
    void setBackgroundColor(const std::shared_ptr<Color>& color) override {
        if (hosted())
            hosted()->setBackgroundColor(color);
    }

   private:
    View* hosted() const {
        return prepared_ ? prepared_->hostedView.get() : nullptr;
    }
    std::shared_ptr<const PreparedCustomElement> prepared_;
};

/// Native/portable hosts consume the lazy view, while the plan owns the immutable
/// prepared product. Drawable elements intentionally have no host view.
inline const std::shared_ptr<View>& customElementHostView(const std::shared_ptr<View>& view) {
    const auto* element = dynamic_cast<const CustomElementView*>(view.get());
    return element ? element->hostedView() : view;
}

}  // namespace md
