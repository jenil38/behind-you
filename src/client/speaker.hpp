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

    struct Mood {
        int level = -1;     // the place that is shown, or -1 for silence around the player
        bool menu = false;  // nobody is playing
        bool hush = false;  // no music yet; it starts from its beginning afterwards
        bool still = false;  // the world holds its breath
        float volume = 1.0f;  // of everything
        float music = 1.0f;
    };
    void update(Stage& stage, const Mood& mood, float seconds);
    // For the menus.
    void hover() { play_flat(Sound::hover); }
    void click() { play_flat(Sound::click); }
    void intro() { play_flat(Sound::intro); }
    void title() {
        mixer_.stop_all();  // whatever led up to it
        play_flat(Sound::title);
    }

private:
    const audio::Clip* any(Sound sound);
    void play_flat(Sound sound) { mixer_.play({.clip = any(sound), .everywhere = true}); }

    SoundBank bank_;
    audio::Mixer mixer_;
    audio::Output output_{mixer_};  // last: it uses the others until it is gone
    std::minstd_rand random_{7};
    std::array<const audio::Clip*, static_cast<std::size_t>(Sound::count)> last_{};
    int level_ = -2;
    float heat_ = 0.0f;  // how much of a fight the music is in
};

}  // namespace client
