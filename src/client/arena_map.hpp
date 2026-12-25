#pragma once

#include "render/overlay.hpp"
#include "ui.hpp"

namespace client {

// Where the lamp over the map shines. It follows the arena that is chosen.
struct MapLamp {
    float x = -1.0f;  // on the sheet; below 0: not lit yet
    float y = 0.0f;
};

// The map of the region, with every arena in its place and to one scale. Clicking an
// arena changes `chosen`.
void draw_region(render::Overlay& draw, Ui& ui, float x, float y, float width, float height, float time, float seconds, MapLamp& lamp, int& chosen);

// All about one arena: its plan with the start, the jobs and the exit marked. `u` is
// the size of a unit of the menus in pixels.
void draw_arena_card(render::Overlay& draw, float x, float y, float width, float u, int level);

}  // namespace client
