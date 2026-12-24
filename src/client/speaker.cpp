#include "speaker.hpp"

#include <algorithm>
#include <utility>

namespace client {
namespace {

// Open air, a tiled underground hall, and a yard between concrete walls.
constexpr std::array<audio::Room, 3> rooms{{{0.7f, 0.65f, 0.045f}, {2.6f, 0.45f, 0.17f}, {1.7f, 0.55f, 0.09f}}};

}  // namespace

Speaker::Speaker(SoundBank bank) : bank_(std::move(bank)) {}

// Not the same version twice in a row.
const audio::Clip* Speaker::any(Sound sound) {
    const auto which = static_cast<std::size_t>(sound);
    const std::vector<audio::Clip>& versions = bank_.sounds[which];
    if (versions.empty()) {
        return nullptr;
    }
    const audio::Clip* chosen = &versions[random_() % versions.size()];
    if (chosen == last_[which]) {
        chosen = &versions[(static_cast<std::size_t>(chosen - versions.data()) + 1) % versions.size()];
    }
    last_[which] = chosen;
    return chosen;
}

void Speaker::click(float volume) { mixer_.play({.clip = any(Sound::click), .everywhere = true, .volume = volume}); }

void Speaker::update(Stage& stage, int level, float volume) {
    const render::Scene& scene = stage.scene();
    mixer_.set_volume(volume * volume);  // ears judge loudness roughly this way
    mixer_.set_listener({scene.camera.position, scene.camera.yaw});
    mixer_.set_muffled(0.55f * scene.gray);
    if (level != level_) {
        level_ = level;
        mixer_.stop_all();
        if (level >= 0) {
            mixer_.set_room(rooms[static_cast<std::size_t>(level)]);
        }
    }
    mixer_.loop(0, level < 0 ? nullptr : &bank_.places[static_cast<std::size_t>(level)], 1.0f - 0.5f * scene.dread);
    mixer_.loop(1, &bank_.dread, level < 0 ? 0.0f : 0.75f * scene.dread * scene.dread);
    for (const Cue& cue : stage.take_cues()) {
        if (level < 0) {
            continue;
        }
        mixer_.play({any(cue.sound), cue.position, cue.everywhere, cue.volume, cue.pitch, cue.delay});
    }
}

}  // namespace client
