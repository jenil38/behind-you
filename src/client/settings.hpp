#pragma once

#include <string>

#include "render/world_renderer.hpp"

namespace client {

// What the player has chosen. Kept in a small text file next to the program.
struct Settings {
    std::string name = "Player";
    std::string address;  // of the last friend joined
    render::Quality quality = render::Quality::high;
    bool fullscreen = true;
    float sensitivity = 0.5f;  // 0 to 1
    float volume = 0.8f;
    float music = 0.6f;
    int bots = 2;

    static Settings load();
    void save() const;  // quietly does nothing where it may not write
};

}  // namespace client
