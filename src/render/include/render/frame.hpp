#pragma once

#include "render/window.hpp"

namespace render {

// Points OpenGL at the whole framebuffer and clears it.
void begin_frame(Size size, float red, float green, float blue);

}  // namespace render
