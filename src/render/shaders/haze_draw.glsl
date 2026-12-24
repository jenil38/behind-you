// Lays the haze over the picture, which gets blended with it: what is behind shows
// through as far as alpha says. Needs frame.glsl.
layout(location = 0) out vec4 haze_out;
layout(binding = 0) uniform sampler2D depths;
layout(binding = 1) uniform sampler2D distances;  // one for each value of the haze
layout(binding = 2) uniform sampler2D haze_image;
uniform vec2 used;  // pixels of the haze
void main() {
    float here = distance_from(texelFetch(depths, ivec2(gl_FragCoord.xy), 0).r);
    vec2 size = vec2(textureSize(haze_image, 0));
    vec2 at = clamp(gl_FragCoord.xy * 0.25, vec2(0.5), used - 0.5);
    vec4 off = abs(textureGather(distances, at / size) - here) / here;
    if (max(max(off.x, off.y), max(off.z, off.w)) < 0.1) {
        haze_out = textureLod(haze_image, at / size, 0.0);
        return;
    }
    // At an edge take the values that belong to the same side of it.
    ivec2 p = ivec2(floor(at - 0.5));
    vec2 f = at - 0.5 - vec2(p);
    vec4 weights = vec4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y)) + 0.001;
    weights /= 0.03 + off;
    ivec2 last = ivec2(used) - 1;
    haze_out = (texelFetch(haze_image, clamp(p + ivec2(0, 1), ivec2(0), last), 0) * weights.x +
                texelFetch(haze_image, clamp(p + ivec2(1, 1), ivec2(0), last), 0) * weights.y +
                texelFetch(haze_image, clamp(p + ivec2(1, 0), ivec2(0), last), 0) * weights.z +
                texelFetch(haze_image, clamp(p, ivec2(0), last), 0) * weights.w) /
               (weights.x + weights.y + weights.z + weights.w);
}
