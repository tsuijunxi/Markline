//
//  PortableCustomMeasure.cpp
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableCustomMeasure.h"
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <new>
#include <stdexcept>

namespace {
struct MeasurementRequest final : MarklineCustomMeasureRequest {
    std::mutex mutex;
    std::condition_variable ready;
    bool completed = false;
    MarklineStatus status = MARKLINE_INTERNAL_ERROR;
    md::ResourceSize size;
};
bool validSize(const MarklineCustomViewSize* size) {
    return size && std::isfinite(size->width) && std::isfinite(size->height) && std::isfinite(size->depth) &&
        size->width > 0 && size->width <= 32768 && size->height >= 0 && size->depth >= 0 &&
        size->height + size->depth > 0 && size->height + size->depth <= 32768;
}
}
struct MarklineCustomMeasureHandler {
    std::atomic<size_t> references{1};
    MarklineCustomMeasureDispatch dispatch;
    void* userData;
    MarklineCustomMeasureHandler(MarklineCustomMeasureDispatch callback, void* data) : dispatch(callback), userData(data) {}
    ~MarklineCustomMeasureHandler() { dispatch(userData, nullptr); }
    md::ResourceSize measure(const std::map<std::string,std::string>& attributes, const md::CustomContentMeasureContext& context) {
        std::vector<MarklineAttributeView> views;
        views.reserve(attributes.size());
        for (const auto& entry : attributes) views.push_back({entry.first.data(),entry.first.size(),entry.second.data(),entry.second.size()});
        MeasurementRequest request;
        request.min_width=context.constraints.minWidth;request.max_width=context.constraints.maxWidth;
        request.min_height=context.constraints.minHeight;request.max_height=context.constraints.maxHeight;
        request.font_family=context.fontName.data();request.font_family_length=context.fontName.size();
        request.font_size=context.fontSize;request.font_style=context.fontStyle;
        request.attributes=views.data();request.attribute_count=views.size();
        dispatch(userData, &request);
        std::unique_lock<std::mutex> lock(request.mutex);
        request.ready.wait(lock,[&request]{return request.completed;});
        if (request.status != MARKLINE_OK) throw std::runtime_error("Custom attachment measurement failed");
        return request.size;
    }
};
extern "C" {
MarklineStatus markline_custom_measure_handler_create(MarklineCustomMeasureDispatch dispatch, void* data, MarklineCustomMeasureHandler** out) {
    if (!out) return MARKLINE_INVALID_ARGUMENT;
    *out=nullptr;
    if (!dispatch) return MARKLINE_INVALID_ARGUMENT;
    try { *out=new MarklineCustomMeasureHandler(dispatch,data); return MARKLINE_OK; }
    catch (const std::bad_alloc&) { return MARKLINE_OUT_OF_MEMORY; }
    catch (...) { return MARKLINE_INTERNAL_ERROR; }
}
void markline_custom_measure_handler_release(MarklineCustomMeasureHandler* handler) {
    if (handler && handler->references.fetch_sub(1)==1) delete handler;
}
MarklineStatus markline_custom_measure_complete(MarklineCustomMeasureRequest* input, MarklineStatus status, const MarklineCustomViewSize* size) {
    if (!input) return MARKLINE_INVALID_ARGUMENT;
    auto& request=*static_cast<MeasurementRequest*>(input);
    const bool valid=status!=MARKLINE_OK || validSize(size);
    {
        std::lock_guard<std::mutex> lock(request.mutex);
        if (request.completed) return MARKLINE_INVALID_ARGUMENT;
        request.status=valid ? status : MARKLINE_INVALID_ARGUMENT;
        if (status==MARKLINE_OK && valid) request.size={size->width,size->height,size->depth};
        request.completed=true;
        // The waiting thread may destroy the request as soon as this mutex
        // unlocks. Notify while locked; never touch the request afterwards.
        request.ready.notify_one();
    }
    return valid ? MARKLINE_OK : MARKLINE_INVALID_ARGUMENT;
}
}
namespace md {
PortableCustomViewMeasure retainPortableCustomMeasure(MarklineCustomMeasureHandler* handler) {
    if (!handler) return {};
    handler->references.fetch_add(1);
    auto owner=std::shared_ptr<MarklineCustomMeasureHandler>(handler,markline_custom_measure_handler_release);
    return [owner](const std::map<std::string,std::string>& attributes,const CustomContentMeasureContext& context) {
        return owner->measure(attributes,context);
    };
}
}
