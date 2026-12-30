#include "RecordingPolicy.h"

#include <cassert>
#include <vector>

using Layer = md::RecordingLayer;

static std::vector<size_t> split(Layer layer, size_t count) {
    if (!count) return {};
    if (count <= md::recordingThreshold(layer)) return {count};
    std::vector<size_t> segments;
    while (count) {
        const size_t length = md::recordingSpan(layer, count);
        assert(length && length <= count && length <= md::RenderPlan::recordingLimit());
        segments.push_back(length);
        count -= length;
    }
    return segments;
}

int main() {
    md::RecordingBand band;
    assert(!band.outside({0, 300, 10, 1}));
    band.include({0, 10.25, 12, 20});
    band.include({-1, 1.25, 30, 2});
    assert(band.top == 1.25 && band.bottom == 30.25);
    assert(!band.outside({0, 31, 100, 5}));
    assert(!band.outside({0, 0, 100, 1}));
    assert(!band.outside({0, 500, 100, 0}));
    assert(band.outside({0, 32, 100, 5}));
    assert(band.outside({0, -10, 100, 9}));
    using Sizes = std::vector<size_t>;
    assert(split(Layer::Main, 33) == Sizes({32, 1}));
    assert(split(Layer::Hosted, 64) == Sizes({64}));
    assert(split(Layer::Hosted, 65) == Sizes({32, 32, 1}));
    assert(split(Layer::LineNumbers, 10) == Sizes({10}));
    assert(split(Layer::LineNumbers, 16) == Sizes({16}));
    assert(split(Layer::LineNumbers, 17) == Sizes({16, 1}));
    assert(split(Layer::LineNumbers, 21) == Sizes({16, 4, 1}));
    assert(split(Layer::LineNumbers, 31) == Sizes({16, 8, 4, 3}));
    assert(split(Layer::LineNumbers, 32) == Sizes({32}));
    assert(split(Layer::LineNumbers, 33) == Sizes({32, 1}));
    assert(split(Layer::LineNumbers, 63) == Sizes({32, 16, 8, 4, 3}));
    assert(split(Layer::LineNumbers, 64) == Sizes({32, 32}));
    assert(split(Layer::LineNumbers, 65) == Sizes({32, 32, 1}));

    // Appending one line may merge the tail, but all earlier segments keep
    // their boundaries. Even long streams have at most four partial segments.
    Sizes prior;
    for (size_t count = 1; count <= 4096; ++count) {
        const auto current = split(Layer::LineNumbers, count);
        assert(current.size() <= count / 32 + 4);
        for (size_t i = 0; i < count / 32; ++i) assert(current[i] == 32);
        for (size_t i = 0; i + 1 < current.size(); ++i) {
            assert(i < prior.size() && current[i] == prior[i]);
        }
        prior = current;
    }
}
