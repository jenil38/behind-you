#pragma once

#include "render/overlay.hpp"
#include "ui.hpp"

namespace client {

// The map of the region, with every arena in its place and to one scale. Clicking an
// arena changes `chosen`.
void draw_region(render::Overlay& draw, Ui& ui, float x, float y, float width, float height, float time, int& chosen);

// All about one arena: its plan with the start, the jobs and the exit marked. `u` is
// the size of a unit of the menus in pixels.
void draw_arena_card(render::Overlay& draw, float x, float y, float width, float u, int level);

}  // namespace client
