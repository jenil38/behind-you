// Four large soft patterns in one image, used wherever a surface should vary.
// Needs noise.glsl.
in vec2 uv;
layout(location = 0) out vec4 stains_out;
void main() {
    float a = fbm(uv, ivec2(4), 6, 201);
    float b = fbm(uv, ivec2(5), 7, 202);
    float c = fbm(uv, ivec2(7), 5, 203);
    float d = fbm(uv, ivec2(12), 5, 204);
    stains_out = clamp(vec4(a, b, c, d) * 0.85 + 0.5, 0.0, 1.0);
}
