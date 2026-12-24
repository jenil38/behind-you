// Doubles an image smoothly, to be added to the next larger one.
in vec2 uv;
layout(location = 0) out vec3 light_out;
layout(binding = 0) uniform sampler2D source;
uniform vec2 texel;
uniform float strength;
vec3 read(vec2 offset) { return textureLod(source, uv + offset * texel, 0.0).rgb; }
void main() {
    vec3 sum = 4.0 * read(vec2(0)) + 2.0 * (read(vec2(-1, 0)) + read(vec2(1, 0)) + read(vec2(0, -1)) + read(vec2(0, 1))) +
               read(vec2(-1, -1)) + read(vec2(1, -1)) + read(vec2(-1, 1)) + read(vec2(1, 1));
    light_out = sum / 16.0 * strength;
}
