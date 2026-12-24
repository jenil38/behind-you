#pragma once

#include <vector>

namespace audio {

inline constexpr int sample_rate = 48000;

// A recorded sound, or one that was calculated. Mono unless `right` has something in it.
struct Clip {
    std::vector<float> left;
    std::vector<float> right;
    float reach = 3.0f;  // metres: how far away it is still about half as loud
};

}  // namespace audio
