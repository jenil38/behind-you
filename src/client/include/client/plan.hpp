#pragma once

#include "render/overlay.hpp"
#include "sim/level.hpp"

namespace client {

// What the screens say about an arena beyond its rules.
struct ArenaInfo {
    const char* where;
    const char* light;
    const char* monsters;
    const char* tip;      // the last line before it starts
    const char* machine;  // what a job is called on the screen
    render::Color ground;
};
const ArenaInfo& arena_info(int level);

// A window onto an arena seen from straight above: north, -z, is up.
struct Plan {
    float x = 0, y = 0, width = 0, height = 0;  // in pixels
    float scale = 1.0f;                         // pixels per metre
    float middle_x = 0, middle_z = 0;           // the spot in the middle, in metres

    // Shows all of the arena.
    static Plan whole(const sim::Level& level, float x, float y, float width, float height);
    // Follows somebody, at no less than `least` pixels per metre, without looking
    // further over the edge than needed.
    static Plan around(const sim::Level& level, float x, float y, float width, float height, float least, math::Vec3 center);

    float across(math::Vec3 p) const { return x + width / 2 + (p.x - middle_x) * scale; }
    float down(math::Vec3 p) const { return y + height / 2 + (p.z - middle_z) * scale; }
    // The same, but things outside wait at the edge.
    float across_inside(math::Vec3 p, float margin) const;
    float down_inside(math::Vec3 p, float margin) const;
};

// Draws the ground and everything that stands on it.
void draw_plan(render::Overlay& draw, const sim::Level& level, const Plan& plan, render::Color ground, float strength = 1.0f);

}  // namespace client
