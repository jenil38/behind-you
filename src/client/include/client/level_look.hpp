#pragma once

#include "render/world_renderer.hpp"

namespace client {

// Turns the plain boxes of a level into a place: shapes, materials, lamps and sky.
// `level` counts from 0, as in sim::levels().
render::LevelLook make_look(int level);

}  // namespace client
