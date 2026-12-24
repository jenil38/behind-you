// A block of lumpy, repeating noise that clouds and mist are cut from.
layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;
layout(r8, binding = 0) writeonly uniform image3D block;
layout(binding = 7) uniform sampler2D randoms;
uniform int first_slice;

vec3 random_at(ivec3 cell, int cells, int seed) {
    cell = ((cell % cells) + cells) % cells;
    return texelFetch(randoms, ivec2(cell.x + cell.z * 37 + seed * 73, cell.y + cell.z * 91 + seed * 151) & 255, 0).xyz;
}
float waves(vec3 p, int cells, int seed) {
    p *= float(cells);
    ivec3 cell = ivec3(floor(p));
    vec3 f = fract(p);
    vec3 t = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) {
        ivec3 corner = ivec3(i & 1, (i >> 1) & 1, i >> 2);
        vec3 slope = normalize(random_at(cell + corner, cells, seed) * 2.0 - 1.0 + 1e-3);
        vec3 w = mix(1.0 - t, t, vec3(corner));
        sum += w.x * w.y * w.z * dot(slope, f - vec3(corner));
    }
    return sum;
}
float lumps(vec3 p, int cells, int seed) {
    p *= float(cells);
    ivec3 cell = ivec3(floor(p));
    float nearest = 9.0;
    for (int i = 0; i < 27; ++i) {
        ivec3 at = cell + ivec3(i % 3, i / 3 % 3, i / 9) - 1;
        vec3 to = vec3(at) + random_at(at, cells, seed) - p;
        nearest = min(nearest, dot(to, to));
    }
    return 1.0 - clamp(sqrt(nearest), 0.0, 1.0);
}
void main() {
    ivec3 at = ivec3(gl_GlobalInvocationID) + ivec3(0, 0, first_slice);
    vec3 p = (vec3(at) + 0.5) / vec3(imageSize(block));
    float soft = 0.5 + 0.75 * (waves(p, 4, 1) + 0.5 * waves(p, 8, 2) + 0.25 * waves(p, 16, 3) + 0.12 * waves(p, 32, 4));
    float round_shape = 0.60 * lumps(p, 5, 5) + 0.27 * lumps(p, 10, 6) + 0.13 * lumps(p, 20, 7);
    // Rounded tops from the lumps, connected into banks by the waves.
    float value = clamp(mix(round_shape, 1.0, clamp(soft, 0.0, 1.0) * 0.62), 0.0, 1.0);
    imageStore(block, at, vec4(smoothstep(0.30, 1.0, value)));
}
