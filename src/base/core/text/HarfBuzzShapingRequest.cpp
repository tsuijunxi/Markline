//
//  HarfBuzzShapingRequest.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzShapingRequest.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>

namespace md {
namespace {

uint64_t fnv1a(const uint8_t* data, size_t size) {
    uint64_t hash = 1469598103934665603ull;
    for (size_t index = 0; index < size; ++index) {
        hash ^= static_cast<uint64_t>(data[index]);
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string hex64(uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

std::vector<OpenTypeFeature> sortedFeatures(std::vector<OpenTypeFeature> features) {
    std::sort(features.begin(), features.end(), [](const OpenTypeFeature& lhs, const OpenTypeFeature& rhs) {
        return std::tie(lhs.tag, lhs.start, lhs.end, lhs.enabled) < std::tie(rhs.tag, rhs.start, rhs.end, rhs.enabled);
    });
    return features;
}

std::string directionName(TextDirection direction) {
    switch (direction) {
        case TextDirection::LeftToRight: return "ltr";
        case TextDirection::RightToLeft: return "rtl";
        case TextDirection::Neutral: return "neutral";
    }
    return "unknown";
}

std::string featurePolicyKey(const std::vector<OpenTypeFeature>& features) {
    std::ostringstream out;
    bool first = true;
    for (const auto& feature : features) {
        if (!first) out << ",";
        first = false;
        out << feature.tag << "=" << (feature.enabled ? 1 : 0) << "@" << feature.start << ":" << feature.end;
    }
    return out.str();
}

std::string requestKey(const HarfBuzzShapingRequest& request) {
    std::ostringstream out;
    out << "textBytes=" << request.text.size() << "|source=" << request.sourceRange.start << ".." << request.sourceRange.end << "|family=" << request.familyName
        << "|style=" << request.fontStyle << "|size=" << request.fontSize << "|lang=" << request.language << "|script=" << request.script
        << "|dir=" << directionName(request.direction) << "|face=" << request.faceIndex << "|scale=" << request.xScale << "x" << request.yScale
        << "|font=" << request.fontBlobFingerprint << "|features=" << featurePolicyKey(request.features);
    return out.str();
}

}

bool HarfBuzzShapingRequest::canShape() const {
    return !text.empty() && !familyName.empty() && !fontBlobFingerprint.empty();
}

std::string HarfBuzzShapingRequest::computeFontBlobFingerprint(const HarfBuzzFontBlob& blob) {
    if (!blob.isValid()) return std::string();
    if (!blob.fingerprint.empty()) return blob.fingerprint;
    std::ostringstream out;
    out << blob.familyName << "|style=" << blob.fontStyle << "|upem=" << blob.unitsPerEm << "|bytes=" << blob.byteSize()
        << "|fnv64=" << hex64(fnv1a(blob.bytes(), blob.byteSize()));
    if (blob.horizontalAdvances) {
        out << "|metrics=" << hex64(fnv1a(reinterpret_cast<const uint8_t*>(blob.horizontalAdvances->data()), blob.horizontalAdvances->size() * sizeof(double)));
    }
    return out.str();
}

HarfBuzzShapingRequest HarfBuzzShapingRequest::build(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontHandle& fontHandle,
    const std::string& script, SourceRange sourceRange) {
    HarfBuzzShapingRequest request;
    request.text = text;
    request.sourceRange = sourceRange;
    request.familyName = fontHandle.request.familyName.empty() ? options.fontName : fontHandle.request.familyName;
    request.fontStyle = fontHandle.request.fontStyle;
    request.fontSize = fontHandle.request.fontSize > 0 ? fontHandle.request.fontSize : options.fontSize;
    request.language = fontHandle.request.language.empty() ? options.language : fontHandle.request.language;
    request.script = script;
    request.direction = options.direction;
    request.faceIndex = fontHandle.options.faceIndex;
    request.xScale = fontHandle.options.xScale;
    request.yScale = fontHandle.options.yScale;
    request.fontBlobFingerprint = computeFontBlobFingerprint(fontHandle.blob);
    request.features = options.features;
    request.features.erase(std::remove_if(request.features.begin(), request.features.end(), [](const OpenTypeFeature& feature) {
        return feature.tag.empty();
    }), request.features.end());
    request.features = sortedFeatures(std::move(request.features));
    request.stableKey = requestKey(request);
    request.diagnostic = request.canShape() ? "shaping request ready" : "missing text, font family, or font blob";
    return request;
}

}
