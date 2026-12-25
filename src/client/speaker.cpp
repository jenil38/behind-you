#include "speaker.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace client {
namespace {

// A yard, a tiled underground hall, a yard between concrete walls, and open desert.
constexpr std::array<audio::Room, place_count> rooms{{{0.7f, 0.65f, 0.045f}, {2.6f, 0.45f, 0.17f}, {1.7f, 0.55f, 0.09f}, {0.9f, 0.70f, 0.030f}}};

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

void Speaker::update(Stage& stage, const Mood& mood, float seconds) {
    const render::Scene& scene = stage.scene();
    const bool there = mood.level >= 0 && static_cast<std::size_t>(mood.level) < place_count;
    const auto place = static_cast<std::size_t>(there ? mood.level : 0);
    mixer_.set_volume(mood.volume * mood.volume);  // ears judge loudness roughly this way
    mixer_.set_listener({scene.camera.position, scene.camera.yaw});
    mixer_.set_muffled(0.55f * scene.gray);
    if (mood.level != level_) {
        level_ = mood.level;
        mixer_.stop_all();
        if (there) {
            mixer_.set_room(rooms[place]);
        }
    }
    const float stillness = mood.still ? 0.12f : 1.0f;
    mixer_.loop(0, there ? &bank_.places[place] : nullptr, stillness * (1.0f - 0.5f * scene.dread));
    mixer_.loop(1, &bank_.dread, there ? 0.75f * scene.dread * scene.dread : 0.0f);

    // The music. It steps back when something is behind the player, who has to listen then.
    const bool menu = mood.menu || !there;
    const float wanted = menu ? 0.0f : stage.heat();
    heat_ += (wanted - heat_) * (1.0f - std::exp(-seconds / (wanted > heat_ ? 1.2f : 5.0f)));
    const float music = mood.music * mood.music * 1.6f;
    const float room = stillness * (1.0f - 0.75f * scene.dread);
    mixer_.loop(2, mood.hush ? nullptr : &bank_.menu, menu ? music : 0.0f);
    mixer_.loop(3, &bank_.calm, menu ? 0.0f : music * room);
    mixer_.loop(4, &bank_.fight, menu ? 0.0f : music * room * heat_);

    for (const Cue& cue : stage.take_cues()) {
        if (there) {
            mixer_.play({any(cue.sound), cue.position, cue.everywhere, cue.volume, cue.pitch, cue.delay});
        }
    }
}

}  // namespace client
