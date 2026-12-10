//
//  MLCustomViewGenerator.h
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <jni.h>
#include "View_Android.h"
#include "CustomContentMeasure.h"
#include <map>
#include <mutex>
#include <tuple>
#include <unordered_set>

namespace md {
class MLCustomViewGenerator final {
public:
    explicit MLCustomViewGenerator(jobject globalGenerator);
    ~MLCustomViewGenerator();

    bool interceptTag(const std::string& name) const;

    jobject createView(const std::string& name, const std::map<std::string, std::string>& attributes) const;

    std::tuple<double, double, double> layoutView(const std::string& name, const std::map<std::string, std::string>& attributes) const;

    bool supportsConstrainedMeasurement(const std::string& name) const;
    ResourceSize measureView(const std::string& name, const std::map<std::string, std::string>& attributes, const CustomContentMeasureContext& context) const;

    void registerName(const std::string& name);
private:
    jobject generator_ = nullptr;
    mutable std::mutex namesMutex_;
    std::unordered_set<std::string> names_;
};
} // namespace md
