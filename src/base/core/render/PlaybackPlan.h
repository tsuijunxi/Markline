//
//  PlaybackPlan.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTypes.h"

#include <algorithm>
#include <memory>
#include <string>
#include <limits>
#include <unordered_map>
#include <vector>

namespace md {

class RenderSnapshot;
namespace textgeometry { struct PlaybackBuildScratch; }

// Horizontal body interval in unscrolled document-content coordinates.
// The pinned gutter is excluded; vertical clipping does not affect pacing.
struct PlaybackViewport {
    std::string blockContainerId;
    double left = 0.0;
    double right = 0.0;
};

// A shaped/grapheme unit in logical document coordinates. Attachments never fade.
struct PlaybackVisualUnit {
    FrameRect rect;
    int sourceStart = -1;
    int sourceEnd = -1;
    double progress = 0.0;
    bool rightToLeft = false;
    bool attachment = false;
    std::string blockContainerId;
};

struct PlaybackFrame {
    double progress = 0.0;
    double total = 0.0;
    // Progress of the next visible unit; infinity once complete.
    double nextProgress = std::numeric_limits<double>::infinity();
    double contentHeight = 0.0;
    double rowTop = 0.0;
    int sourceEnd = 0;
    bool complete = true;
    std::vector<FrameRect> clips;
    // The active native block shows its row chrome independently of glyphs.
    // Empty outside a partially revealed code/table row. Coordinates stay in
    // document content space, including horizontally overflowing glyphs.
    std::string activeBlockContainerId;
    std::vector<FrameRect> chromeClips;
    std::string text;
    // Insertion edge of the last revealed unit; width is zero. Hosts place the
    // indicator without adding a character to Markdown or changing layout.
    FrameRect trailingCaret;
    bool hasTrailingCaret = false;
    bool trailingRightToLeft = false;
    std::string trailingBlockContainerId;
    // Opt-in geometry for revealed units intersecting a source suffix. The host
    // retains timestamps; a new publication can reproject the same active suffix.
    std::vector<PlaybackVisualUnit> visualUnits;
};

// Immutable geometry index; the host owns the clock and displayed documents.
class PlaybackPlan final {
public:
    // Optional prefix sharing is for the stream builder after source, layout
    // environment and playback geometry inputs have been verified unchanged.
    static PlaybackPlan build(const RenderSnapshot& layout, const PlaybackPlan* previous = nullptr, double reusableBottom = 0.0, int reusableSourceEnd = 0);
    // Geometry-only queries skip the visible-prefix string allocation.
    PlaybackFrame frame(double progress, int resumeSource = -1, bool includeText = true, int visualSourceStart = std::numeric_limits<int>::max()) const;
    // Spends budget only on visible units; hidden ready units advance for free.
    // Overrides reflect user scrolling; absent entries use the layout viewport.
    // Optional unspent budget can continue into the next publication in this tick.
    double advance(double progress, double budget, const std::vector<PlaybackViewport>& overrides = {}, double* remainingBudget = nullptr) const;
#if defined(DEBUG) && DEBUG
    size_t reusedRows() const { return reusedRows_; }
#endif
private:
#if defined(DEBUG) && DEBUG
    size_t reusedRows_ = 0;
#endif
    friend class RenderDocument;
    // Group rows and validate playback cuts with the same rounding tolerance.
    static constexpr double rowOverlapTolerance = 0.01;
    static PlaybackPlan buildWithScratch(const RenderSnapshot& layout, const PlaybackPlan* previous,
                                         double reusableBottom, int reusableSourceEnd, textgeometry::PlaybackBuildScratch& scratch);
    struct Unit {
        double x = 0.0;
        double width = 0.0;
        double end = 0.0;
        size_t textEnd = 0;
        int sourceEnd = 0;
        int sourceStart = -1;
        bool rightToLeft = false;
        bool attachment = false;
        bool blankLine = false;
    };
    // Owns one row, never a prior document/plan. Coordinates stay absolute;
    // reuse requires the stable block's position and environment to match.
    struct RowData {
        // Most glyphs on a line share the exact vertical span. Preserve
        // full precision for mixed fonts, attachments and raised text.
        struct Vertical { double y, height; };
        Vertical common = {};
        std::unique_ptr<Vertical[]> mixed;
        std::vector<Unit> units;
        void append(const FrameRect& rect, size_t count, double cost, int end, int start,
                    bool rtl, bool attachment, bool blank = false) {
            const Vertical span{rect.y, rect.height};
            if (units.empty()) common = span;
            else if (!mixed && (common.y != span.y || common.height != span.height)) {
                mixed.reset(new Vertical[count]);
                std::fill_n(mixed.get(), units.size(), common);
            }
            if (mixed) mixed[units.size()] = span;
            units.push_back({rect.x, rect.width, cost, text.size(), end, start, rtl, attachment, blank});
        }
        FrameRect rectAt(size_t index) const {
            const auto& span = mixed ? mixed[index] : common;
            return {units[index].x, span.y, units[index].width, span.height};
        }
        std::vector<FrameRect> decorations;
        std::string container;
        std::string text;
        double top = 0.0;
        double bottom = 0.0;
        bool wholeRow = false;
    };
    struct RowEntry {
        std::shared_ptr<const RowData> data;
        double end = 0.0;
        int sourceEnd = 0;
    };
    // Only complete pages are shared. No prefix slice retains its parent plan,
    // the old tail, or a sibling page. Positions are logical, never pointers
    // subtracted or ordered across separate allocations.
    class RowIndex {
        using Page = std::vector<RowEntry>;
        static constexpr size_t capacity = 64;
        std::vector<std::shared_ptr<const Page>> pages_;
        Page tail_;
    public:
        size_t size() const { return pages_.size() * capacity + tail_.size(); }
        bool empty() const { return pages_.empty() && tail_.empty(); }
        const RowEntry& operator[](size_t i) const {
            const size_t page = i / capacity;
            return page < pages_.size() ? (*pages_[page])[i % capacity] : tail_[i % capacity];
        }
        const RowEntry& back() const { return tail_.empty() ? pages_.back()->back() : tail_.back(); }
        void prepare(const RowIndex* previous, size_t prefix, size_t expected);
        void append(RowEntry entry, size_t expected);
        template<typename T>
        size_t upperBound(T value, T RowEntry::*field) const {
            size_t first = 0, end = size();
            while (first < end) {
                const size_t mid = first + (end - first) / 2;
                if (value < ((*this)[mid].*field)) end = mid;
                else first = mid + 1;
            }
            return first;
        }
    };
    RowIndex rows_;
    std::unordered_map<std::string, PlaybackViewport> blockViewports_;
    double width_ = 0.0;
    double paintWidth_ = 0.0;
    double height_ = 0.0;
};

} // namespace md
