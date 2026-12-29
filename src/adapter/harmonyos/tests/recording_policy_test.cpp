#include "HarmonyRecording.h"

#include <cassert>
#include <vector>

using Layer = md::HarmonyRecordingLayer;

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
