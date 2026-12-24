// One tile of water with rain falling on it: the tilt of the surface.
in vec2 uv;
layout(location = 0) out vec4 tilt_out;
uniform float time;
layout(binding = 7) uniform sampler2D randoms;
void main() {
    vec2 tilt = vec2(0.0);
    for (int layer = 0; layer < 3; ++layer) {
        const int cells = 5;
        vec2 p = uv * float(cells) + float(layer) * vec2(0.37, 0.61);
        ivec2 home = ivec2(floor(p));
        for (int i = 0; i < 9; ++i) {
            ivec2 cell = home + ivec2(i % 3, i / 3) - 1;
            ivec2 same = ((cell % cells) + cells) % cells;
            vec4 r = texelFetch(randoms, same + ivec2(layer * 17, layer * 31), 0);
            float age = fract(time * 1.35 + r.z + float(layer) * 0.31);
            vec2 to = p - vec2(cell) - 0.2 - 0.6 * r.xy;
            float d = length(to);
            float ring = (d - age * 0.85) * 30.0;
            float height = sin(ring) * smoothstep(7.0, 0.0, abs(ring)) * (1.0 - age) * (1.0 - age);
            tilt += to / max(d, 0.05) * height;
        }
    }
    tilt_out = vec4(clamp(tilt * 0.5 + 0.5, 0.0, 1.0), 0.0, 1.0);
}
