// Turns the heights of a tile into the direction each point faces, by comparing
// neighbours. Packs that with the roughness and metal values.
uniform sampler2D heights;
uniform float texel_metres;
out vec4 packed_out;

float height_at(ivec2 p) {
    ivec2 size = textureSize(heights, 0);
    return texelFetch(heights, ((p % size) + size) % size, 0).r;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float dx = height_at(p + ivec2(1, 0)) - height_at(p - ivec2(1, 0));
    float dy = height_at(p + ivec2(0, 1)) - height_at(p - ivec2(0, 1));
    vec3 normal = normalize(vec3(-dx, -dy, 2.0 * texel_metres));
    vec4 surface = texelFetch(heights, p, 0);
    packed_out = vec4(normal.xy * 0.5 + 0.5, surface.g, surface.b);
}
