#pragma once

#include <array>
#include <vector>

#include "render/mesh_builder.hpp"

namespace render {

// Finds a place for every face of every box in one large image that holds the light
// falling on them.
struct LightAtlas {
    struct Rect {
        int x = 0;
        int y = 0;
        int width = 2;
        int height = 2;
    };

    // `texel` is the wanted size of a light sample in metres. Faces that nobody can
    // see, because they are covered or outside low..high, get next to nothing.
    LightAtlas(const std::vector<SolidBox>& boxes, math::Vec3 low, math::Vec3 high, float texel);

    // Position in the image, 0 to 1, for metres along the two axes of a face.
    std::array<float, 2> place(const SolidBox& box, int face, float s, float t) const;

    int width = 2048;
    int height = 0;
    std::vector<Rect> faces;  // box * 6 + face
};

}  // namespace render
