#pragma once

#include <array>
#include <vector>

#include "audio/clip.hpp"
#include "client/sounds.hpp"

namespace client {

// Everything that can be heard. Nothing is recorded: it is all calculated from noise,
// waves and filters when the game starts.
struct SoundBank {
    // Several versions of each, so that steps and shots do not sound like a machine.
    std::array<std::vector<audio::Clip>, static_cast<std::size_t>(Sound::count)> sounds;
    // These go round and round.
    std::array<audio::Clip, 3> places;  // one for each level
    audio::Clip dread;                  // something is close
};

// Takes about a second, and can run on any thread.
SoundBank make_sounds();

}  // namespace client
