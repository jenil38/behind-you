// Halves an image, blurring it a little. The first step tames single bright pixels.
in vec2 uv;
layout(location = 0) out vec3 light_out;
layout(binding = 0) uniform sampler2D source;
uniform vec2 texel;
uniform int first;

vec3 read(vec2 offset) { return textureLod(source, uv + offset * texel, 0.0).rgb; }
vec3 group(vec3 a, vec3 b, vec3 c, vec3 d) {
    vec3 average = (a + b + c + d) * 0.25;
    return first == 1 ? average / (1.0 + 0.25 * max(average.r, max(average.g, average.b))) : average;
}
void main() {
    vec3 a = read(vec2(-2, -2)), b = read(vec2(0, -2)), c = read(vec2(2, -2));
    vec3 d = read(vec2(-2, 0)), e = read(vec2(0, 0)), f = read(vec2(2, 0));
    vec3 g = read(vec2(-2, 2)), h = read(vec2(0, 2)), i = read(vec2(2, 2));
    light_out = 0.5 * group(read(vec2(-1, -1)), read(vec2(1, -1)), read(vec2(-1, 1)), read(vec2(1, 1))) +
                0.125 * (group(a, b, d, e) + group(b, c, e, f) + group(d, e, g, h) + group(e, f, h, i));
}
