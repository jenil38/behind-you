#pragma once

#include <thread>

#include "audio/mixer.hpp"

namespace audio {

// Plays a mixer through the computer's speakers from a thread of its own. Without any
// speakers it stays silent, and it moves along when headphones are plugged in.
class Output {
public:
    explicit Output(Mixer& mixer);

private:
    std::jthread thread_;
};

}  // namespace audio
