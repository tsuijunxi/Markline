#pragma once

#include "PlaybackPlan.h"
#include "GlyphRunPaint.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace md {

// View-owned presentation clock. It never mutates the document or retained glyphs.
// Source ranges let active fades survive publication replacement/reprojection.
class PlaybackTextFade final {
public:
    struct Entry {
        PlaybackVisualUnit unit;
        double started = 0;
    };

    void reset(int visibleSource = 0) {
        entries_.clear(); frontier_ = visibleSource; clock_ = 0;
    }

    void advance(double elapsed) {
        if (std::isfinite(elapsed) && elapsed > 0) clock_ += elapsed;
    }

    // Query only the suffix needed to reproject currently fading text plus new units.
    int querySource() const {
        int source = frontier_;
        for (const auto& entry : entries_) source = std::min(source, entry.unit.sourceStart);
        return source;
    }

    void observe(const PlaybackFrame& frame, bool enabled, double duration) {
        duration_ = std::isfinite(duration) && duration > 0 ? duration : 0;
        if (!enabled || duration_ == 0) entries_.clear();
        else {
            entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry& entry) {
                return clock_ - entry.started >= duration_;
            }), entries_.end());
            for (const auto& unit : frame.visualUnits) {
                if (unit.attachment || unit.sourceStart < 0 || unit.sourceEnd <= unit.sourceStart) continue;
                auto entry = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& value) {
                    return value.unit.sourceStart == unit.sourceStart && value.unit.sourceEnd == unit.sourceEnd &&
                        value.unit.blockContainerId == unit.blockContainerId;
                });
                if (entry != entries_.end()) entry->unit = unit;
                // A new combining mark/ligature may extend an already visible
                // cluster; never fade that stable prefix back out.
                else if (unit.sourceEnd > frontier_ && unit.sourceStart >= frontier_)
                    entries_.push_back({unit, clock_});
            }
        }
        frontier_ = std::max(frontier_, frame.sourceEnd);
    }

    bool active() const { return !entries_.empty(); }
    const std::vector<Entry>& entries() const { return entries_; }

    std::vector<GlyphOpacityRange> opacity(const std::string& block = {}) const {
        std::vector<GlyphOpacityRange> ranges;
        for (const auto& entry : entries_) {
            if (entry.unit.blockContainerId != block) continue;
            ranges.push_back({{entry.unit.sourceStart, entry.unit.sourceEnd},
                std::max(0.0, std::min(1.0, (clock_ - entry.started) / duration_))});
        }
        return ranges;
    }

private:
    std::vector<Entry> entries_;
    int frontier_ = 0;
    double clock_ = 0;
    double duration_ = 0.3;
};

} // namespace md
