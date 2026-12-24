// Random patterns, the raw material of every texture. All of them repeat exactly
// at the edge of a tile, so textures join up without a seam. `uv` runs from 0 to 1
// across the tile and `cells` says how many features fit in it.

// 256 x 256 random numbers. Looking them up is far quicker than computing them.
layout(binding = 7) uniform sampler2D randoms;

ivec2 wrap(ivec2 cell, ivec2 cells) { return ((cell % cells) + cells) % cells; }

// Every seed reads the same table from a different place.
ivec2 table_offset(int seed) { return ivec2(seed * 73 + 19, seed * 151 + 7); }

// Three independent numbers from 0 to 1, always the same for the same cell.
vec3 random3(ivec2 cell, int seed) {
    return texelFetch(randoms, (cell + table_offset(seed)) & 255, 0).xyz;
}

// Smooth noise, from -1 to 1.
float noise(vec2 uv, ivec2 cells, int seed) {
    vec2 p = uv * vec2(cells);
    ivec2 cell = wrap(ivec2(floor(p)), cells);
    vec2 f = fract(p);
    vec2 t = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec4 angle;  // of the slope at each corner: top left, top right, bottom right, bottom left
    if (any(equal(cell, cells - 1))) {
        ivec2 next = wrap(cell + 1, cells);
        angle = vec4(random3(ivec2(cell.x, next.y), seed).x, random3(next, seed).x,
                     random3(ivec2(next.x, cell.y), seed).x, random3(cell, seed).x);
    } else {
        angle = textureGather(randoms, vec2(cell + table_offset(seed) + 1) / 256.0, 0);
    }
    angle *= 6.2831853;
    vec4 height = cos(angle) * (vec4(0.0, 1.0, 1.0, 0.0) * -1.0 + f.x) +
                  sin(angle) * (vec4(1.0, 1.0, 0.0, 0.0) * -1.0 + f.y);
    return 1.45 * mix(mix(height.w, height.z, t.x), mix(height.x, height.y, t.x), t.y);
}

// Noise with ever finer detail on top: the look of clouds, stains and rock.
float fbm(vec2 uv, ivec2 cells, int octaves, int seed) {
    float sum = 0.0;
    float amplitude = 0.55;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * noise(uv, cells, seed * 31 + i);
        cells *= 2;
        amplitude *= 0.5;
    }
    return sum;
}

// Scattered points and the distances to them: stones, bubbles, cracks.
struct Cell {
    float nearest;  // in cells
    float second;
    vec3 random;    // belongs to the nearest point
};
Cell scatter(vec2 uv, ivec2 cells, int seed) {
    vec2 p = uv * vec2(cells);
    ivec2 home = ivec2(floor(p));
    Cell result = Cell(9.0, 9.0, vec3(0.0));
    ivec2 owner = home;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 cell = home + ivec2(x, y);
            vec3 r = random3(wrap(cell, cells), seed);
            float d = distance(p, vec2(cell) + r.xy);
            if (d < result.nearest) {
                result.second = result.nearest;
                result.nearest = d;
                owner = cell;
            } else {
                result.second = min(result.second, d);
            }
        }
    }
    result.random = random3(wrap(owner, cells), seed + 1000);
    return result;
}

// Fine straight scratches, each `reach` cells long. Mostly along u if `level` is 1.
float scratches(vec2 uv, ivec2 cells, int seed, float reach, float width, float level) {
    vec2 p = uv * vec2(cells);
    ivec2 home = ivec2(floor(p));
    float result = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 cell = home + ivec2(x, y);
            vec3 r = random3(wrap(cell, cells), seed);
            vec3 q = random3(wrap(cell, cells), seed + 500);
            float angle = (r.z - 0.5) * mix(6.2831853, 1.0, level);
            vec2 along = vec2(cos(angle), sin(angle));
            vec2 to = p - vec2(cell) - r.xy;
            float half_length = reach * (0.2 + 0.8 * q.x);
            float t = clamp(dot(to, along), -half_length, half_length);
            float fade = 1.0 - abs(t) / half_length;
            float line = smoothstep(width, width * 0.3, length(to - along * t));
            result = max(result, line * fade * step(0.45, q.y));
        }
    }
    return result;
}
