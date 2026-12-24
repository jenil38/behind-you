#pragma once

#include "gl_objects.hpp"

namespace render {

// The table of random numbers that noise.glsl reads, on texture unit 7.
Texture make_random_table();

// Two texture arrays with one layer per Material, drawn by the GPU itself: the game
// ships no image files.
struct MaterialTextures {
    explicit MaterialTextures(int size);
    Texture color;    // sRGB colour, and how much of an object's own tint shows
    Texture surface;  // the direction the surface faces (x, y), roughness, metal
};

}  // namespace render
