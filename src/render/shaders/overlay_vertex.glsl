// Flat shapes and letters on top of the picture. Places are in pixels from the top left.
layout(location = 0) in vec2 place;
layout(location = 1) in vec2 local_in;  // from the middle of the shape, or in the image
layout(location = 2) in vec4 shape_in;
layout(location = 3) in vec4 color_in;
layout(location = 4) in float kind_in;
uniform vec2 size;
out vec2 local;
out vec4 color;
flat out vec4 shape;
flat out int kind;
void main() {
    gl_Position = vec4(place / size * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
    local = local_in;
    color = color_in;
    shape = shape_in;
    kind = int(kind_in);
}
