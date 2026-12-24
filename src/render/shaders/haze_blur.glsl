// Smooths the haze, but not across the edges of things.
layout(location = 0) out vec4 haze_out;
layout(binding = 0) uniform sampler2D source;
layout(binding = 1) uniform sampler2D distances;
uniform vec2 used;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 last = ivec2(used) - 1;
    float middle = texelFetch(distances, p, 0).r;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = clamp(p + ivec2(x, y), ivec2(0), last);
            float weight = 1.0 / (0.02 + abs(texelFetch(distances, q, 0).r - middle) / middle);
            sum += texelFetch(source, q, 0) * weight;
            weights += weight;
        }
    }
    haze_out = sum / weights;
}
