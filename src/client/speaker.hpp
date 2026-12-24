#pragma once

#include <random>

#include "audio/mixer.hpp"
#include "audio/output.hpp"
#include "client/sound_bank.hpp"
#include "client/stage.hpp"

namespace client {

// Turns what happens on the stage into sound.
class Speaker {
public:
    explicit Speaker(SoundBank bank);

    // `level` is the place that is shown, or -1 for silence around the player.
    void update(Stage& stage, int level, float volume);
    void click(float volume = 1.0f);

private:
    const audio::Clip* any(Sound sound);

    SoundBank bank_;
    audio::Mixer mixer_;
    audio::Output output_{mixer_};  // last: it uses the others until it is gone
    std::minstd_rand random_{7};
    std::array<const audio::Clip*, static_cast<std::size_t>(Sound::count)> last_{};
    int level_ = -2;
};

}  // namespace client
