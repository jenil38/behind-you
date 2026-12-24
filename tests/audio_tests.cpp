#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "audio/mixer.hpp"
#include "client/sound_bank.hpp"
#include "sim/level.hpp"

namespace {

audio::Clip noise() {
    audio::Clip clip;
    unsigned value = 1;
    for (int i = 0; i < audio::sample_rate; ++i) {
        value = value * 1664525u + 1013904223u;
        clip.left.push_back(static_cast<float>(value >> 16) / 65536.0f - 0.5f);
    }
    return clip;
}

struct Heard {
    double left = 0, right = 0, loudest = 0;
};
Heard listen(audio::Mixer& mixer, int blocks = 60) {
    Heard heard;
    std::vector<float> out(960);
    for (int i = 0; i < blocks; ++i) {
        mixer.mix(out);
        for (std::size_t k = 0; k < out.size(); k += 2) {
            heard.left += out[k] * out[k];
            heard.right += out[k + 1] * out[k + 1];
            heard.loudest = std::max({heard.loudest, std::abs(static_cast<double>(out[k])), std::abs(static_cast<double>(out[k + 1]))});
        }
    }
    return heard;
}

// Facing -Z, with one sound at this place.
Heard at(const audio::Clip& clip, math::Vec3 place, float yaw = 0.0f) {
    audio::Mixer mixer;
    mixer.set_room({.loudness = 0.0f});
    mixer.set_listener({{}, yaw});
    mixer.play({.clip = &clip, .position = place});
    return listen(mixer);
}

}  // namespace

TEST_CASE("a sound is louder in the ear it is closer to") {
    const audio::Clip clip = noise();
    const Heard right = at(clip, {4, 0, 0});
    CHECK(right.right > 2 * right.left);
    const Heard left = at(clip, {-4, 0, 0});
    CHECK(left.left > 2 * left.right);
    const Heard ahead = at(clip, {0, 0, -4});
    CHECK(ahead.left == doctest::Approx(ahead.right));
    // Turned to the left, what was ahead is on the right.
    const Heard turned = at(clip, {0, 0, -4}, math::pi / 2);
    CHECK(turned.right > 2 * turned.left);
}

TEST_CASE("distance makes quieter, and what is behind sounds duller") {
    const audio::Clip clip = noise();
    CHECK(at(clip, {0, 0, -2}).left > 3 * at(clip, {0, 0, -14}).left);
    CHECK(at(clip, {0, 0, -90}).left == doctest::Approx(0.0));
    CHECK(at(clip, {0, 0, 4}).left < 0.95 * at(clip, {0, 0, -4}).left);
}

TEST_CASE("a delayed sound waits") {
    const audio::Clip clip = noise();
    audio::Mixer mixer;
    mixer.play({.clip = &clip, .everywhere = true, .delay = 0.5f});
    CHECK(listen(mixer, 40).left == doctest::Approx(0.0));
    CHECK(listen(mixer, 60).left > 1.0);
}

TEST_CASE("many loud sounds together do not overload") {
    const audio::Clip clip = noise();
    audio::Mixer mixer;
    for (int i = 0; i < 200; ++i) {
        mixer.play({.clip = &clip, .everywhere = true, .volume = 2.0f});
    }
    CHECK(listen(mixer).loudest <= 0.9001);
}

TEST_CASE("every sound of the game exists and is clean") {
    const client::SoundBank bank = client::make_sounds();
    const auto check = [](const std::vector<float>& wave) {
        REQUIRE(!wave.empty());
        CHECK(std::all_of(wave.begin(), wave.end(), [](float v) { return std::isfinite(v) && std::abs(v) <= 1.0f; }));
    };
    for (std::size_t i = 0; i < bank.sounds.size(); ++i) {
        CAPTURE(i);
        REQUIRE(!bank.sounds[i].empty());
        for (const audio::Clip& clip : bank.sounds[i]) {
            check(clip.left);
            CHECK(std::abs(clip.left.back()) < 0.01f);  // no click at the end
        }
    }
    for (const audio::Clip& place : bank.places) {
        check(place.left);
        CHECK(place.left.size() == place.right.size());
        // Goes round without a jump.
        CHECK(std::abs(place.left.front() - place.left.back()) < 0.2f);
    }
    check(bank.dread.left);
    CHECK(bank.places.size() == sim::levels().size());
    // The pieces of music have to stay on the beat together.
    for (const audio::Clip* music : {&bank.menu, &bank.calm, &bank.fight}) {
        check(music->left);
        check(music->right);
        CHECK(music->left.size() == bank.menu.left.size());
        CHECK(std::abs(music->left.front() - music->left.back()) < 0.2f);
    }
}
