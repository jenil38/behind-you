#pragma once

#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "render/overlay.hpp"
#include "sim/world.hpp"

namespace client {

using NameLookup = std::function<std::string(sim::PlayerId)>;

// Everything drawn flat on the screen: health, scores, messages.
class Hud {
public:
    void on_hit(const sim::HitEvent& hit, sim::PlayerId self, const NameLookup& name_of);
    void update(float seconds);
    void draw(render::Overlay& overlay, render::Size size, const sim::Snapshot& snapshot,
              sim::PlayerId self, const NameLookup& name_of, bool cursor_captured) const;
    // A title and smaller lines on a dark background, for menus and errors.
    static void draw_message(render::Overlay& overlay, render::Size size, const std::string& title,
                             const std::vector<std::string>& lines);

private:
    struct FeedLine {
        sim::PlayerId attacker;
        sim::PlayerId victim;
        std::string attacker_name;
        std::string victim_name;
        float seconds_left;
    };
    std::deque<FeedLine> feed_;
    std::string eliminated_by_;
    float hit_marker_ = 0.0f;
    bool marker_is_kill_ = false;
    float damage_flash_ = 0.0f;
};

}  // namespace client
