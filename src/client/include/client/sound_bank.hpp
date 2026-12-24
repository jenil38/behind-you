#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "audio/clip.hpp"
#include "client/sounds.hpp"

namespace client {

inline constexpr std::size_t place_count = 4;  // as many as there are levels

// Everything that can be heard. Nothing is recorded: it is all calculated from noise,
// waves and filters when the game starts.
struct SoundBank {
    // Several versions of each, so that steps and shots do not sound like a machine.
    std::array<std::vector<audio::Clip>, static_cast<std::size_t>(Sound::count)> sounds;
    // These go round and round.
    std::array<audio::Clip, place_count> places;  // one for each level
    audio::Clip dread;                            // something is close
    // The music. All pieces are equally long and fit on top of each other.
    audio::Clip menu;
    audio::Clip calm;
    audio::Clip fight;
};

// Takes about a second, and can run on any thread.
SoundBank make_sounds();

}  // namespace client
