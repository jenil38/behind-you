#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

#include "audio/clip.hpp"
#include "math/vec3.hpp"

namespace audio {

struct Listener {
    math::Vec3 position;
    float yaw = 0.0f;
};

// How the place answers to sound.
struct Room {
    float seconds = 1.0f;  // until an echo has died away
    float damping = 0.4f;  // 0 to 1: how much faster high notes die
    float loudness = 0.15f;
};

// One sound to be played.
struct Play {
    const Clip* clip = nullptr;
    math::Vec3 position;
    bool everywhere = false;  // no direction, no distance
    float volume = 1.0f;
    float pitch = 1.0f;
    float delay = 0.0f;  // seconds
};

// Mixes everything into one stereo signal. The game calls the first group of functions
// from its thread while the sound card's thread calls mix(). Clips have to outlive it.
class Mixer {
public:
    static constexpr std::size_t loop_count = 4;

    void play(const Play& what);
    // Keeps a clip going round, fading to this volume. Changing the clip fades over.
    void loop(std::size_t slot, const Clip* clip, float volume);
    void set_listener(const Listener& listener);
    void set_room(const Room& room);
    void set_volume(float volume);
    // 0 is clear, 1 as if under water.
    void set_muffled(float amount);
    void stop_all();

    // Fills with left and right in turn.
    void mix(std::span<float> out);

private:
    static constexpr std::size_t max_voices = 48;
    static constexpr std::size_t lines = 8;

    struct Ear {
        float gain = 0.0f;
        float low = 0.0f;  // state of the filter
        float offset = 0.0f;  // samples this ear hears it later
    };
    struct Voice {
        Play what;
        double at = 0.0;  // samples played
        std::array<Ear, 2> ears;
        bool begun = false;
    };
    struct Loop {
        const Clip* clip = nullptr;
        const Clip* next = nullptr;
        float volume = 0.0f;  // now
        float wanted = 0.0f;
        std::size_t at = 0;
    };
    // What the game wants, handed over at the start of each mix().
    struct Orders {
        std::vector<Play> plays;
        std::array<const Clip*, loop_count> loops{};
        std::array<float, loop_count> loop_volumes{};
        Listener listener;
        Room room;
        float volume = 1.0f;
        float muffled = 0.0f;
        bool stop = false;
    };

    void add_voice(Voice& voice, std::span<float> dry, std::span<float> wet);
    void add_loop(Loop& loop, std::span<float> dry);
    void add_room(std::span<const float> wet, std::span<float> dry);

    std::mutex mutex_;
    Orders orders_;

    // Only touched by mix().
    Orders now_;
    std::vector<Voice> voices_;
    std::array<Loop, loop_count> loops_;
    std::vector<float> wet_;
    std::array<std::vector<float>, lines> delays_;
    std::array<std::size_t, lines> delay_at_{};
    std::array<float, lines> delay_low_{};
    std::array<float, 4> muffle_{};
    float volume_ = 0.0f;
    float muffled_ = 0.0f;
    float pressed_ = 1.0f;  // of the limiter
};

}  // namespace audio
