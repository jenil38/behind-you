#include "render/frame.hpp"

#include <glad/gl.h>

namespace render {

void begin_frame(Size size, float red, float green, float blue) {
    glViewport(0, 0, size.width, size.height);
    glClearColor(red, green, blue, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

}  // namespace render
