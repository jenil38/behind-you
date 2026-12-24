// Draws one tile of one material. Colours are linear and roughly those of the real
// thing; heights are in metres, so the bumps made from them have the right depth.
in vec2 uv;
uniform int material;
layout(location = 0) out vec4 color_out;    // colour, mask
layout(location = 1) out vec4 surface_out;  // height, roughness, metallic

struct Surface {
    vec3 color;
    float mask;  // how much of an object's own tint shows here
    float height;
    float roughness;
    float metallic;
};

float ramp(float low, float high, float x) { return clamp((x - low) / (high - low), 0.0, 1.0); }

Surface asphalt() {
    float wear = fbm(uv, ivec2(4), 5, 1);
    Cell stone = scatter(uv, ivec2(150), 2);
    Cell chip = scatter(uv, ivec2(330), 3);
    float dome = smoothstep(0.62, 0.20, stone.nearest) * step(0.30, stone.random.x);
    float small_dome = smoothstep(0.60, 0.15, chip.nearest) * step(0.35, chip.random.x);
    float grit = noise(uv, ivec2(512), 4);

    vec3 rock = mix(vec3(0.075, 0.074, 0.073), vec3(0.235, 0.225, 0.205),
                    stone.random.y * stone.random.y);
    rock = mix(rock, vec3(0.19, 0.14, 0.10), 0.7 * step(0.90, stone.random.z));
    vec3 small_rock = vec3(mix(0.06, 0.17, chip.random.y));
    vec3 binder = vec3(0.046, 0.045, 0.045) * (1.0 + 0.5 * wear);

    Surface s;
    s.color = mix(binder, small_rock, small_dome * (0.50 + 0.25 * wear));
    s.color = mix(s.color, rock, dome * clamp(0.62 + 0.5 * wear, 0.0, 1.0));
    s.color *= 1.0 + 0.10 * grit;
    s.height = 0.0022 * dome + 0.0011 * small_dome + 0.0004 * grit;
    s.roughness = 0.90 - 0.10 * dome;
    s.metallic = 0.0;
    s.mask = clamp(s.height / 0.0033, 0.0, 1.0);  // here: height, for water to fill
    return s;
}

Surface concrete() {
    float clouds = fbm(uv, ivec2(3), 6, 11);
    float mottling = fbm(uv, ivec2(13), 5, 12);
    float sand = noise(uv, ivec2(480), 13);
    float sand_coarse = noise(uv, ivec2(210), 14);

    Surface s;
    s.color = vec3(0.385, 0.370, 0.345);
    s.color = mix(s.color, vec3(0.33, 0.325, 0.315), ramp(-0.2, 0.5, clouds));
    s.color *= 1.0 + 0.20 * clouds + 0.17 * mottling + 0.07 * sand + 0.05 * sand_coarse;
    s.height = 0.0009 * mottling + 0.00025 * sand + 0.00025 * sand_coarse;
    s.roughness = 0.88 + 0.10 * mottling;

    // Holes left by air bubbles when it was cast.
    Cell bubble = scatter(uv, ivec2(44), 15);
    float radius = 0.022 + 0.11 * pow(bubble.random.y, 5.0);
    float hole = smoothstep(radius, radius * 0.55, bubble.nearest) * step(0.60, bubble.random.x);
    s.color *= 1.0 - 0.62 * hole;
    s.height -= 0.0022 * hole;

    // Hairline cracks that come and go.
    vec2 bent = uv + 0.022 * vec2(fbm(uv, ivec2(7), 5, 16), fbm(uv, ivec2(7), 5, 17));
    Cell plate = scatter(bent, ivec2(3), 18);
    float crack = smoothstep(0.011, 0.001, plate.second - plate.nearest) *
                  smoothstep(0.05, 0.30, fbm(uv, ivec2(3), 3, 19));
    s.color *= 1.0 - 0.55 * crack;
    s.height -= 0.0016 * crack;

    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

Surface brick() {
    const vec2 pitch = vec2(0.225, 0.075);  // a brick and its mortar
    vec2 wobble = vec2(fbm(uv, ivec2(40), 3, 21), fbm(uv, ivec2(40), 3, 22)) * 0.0040;
    vec2 p = uv * 1.8 + wobble;
    float row = floor(p.y / pitch.y);
    float along = p.x + 0.5 * pitch.x * mod(row, 2.0);
    float column = floor(along / pitch.x);
    ivec2 id = wrap(ivec2(column, row), ivec2(8, 24));
    vec3 r = random3(id, 23);
    vec3 q = random3(id, 24);

    float grit = fbm(uv, ivec2(85), 4, 25);
    float sand = noise(uv, ivec2(500), 26);
    float blotch = fbm(uv, ivec2(15), 5, 27);

    // Distance to the brick's outline, negative inside, with worn, chipped edges.
    vec2 local = vec2(along - (column + 0.5) * pitch.x, p.y - (row + 0.5) * pitch.y);
    vec2 size = vec2(0.1078, 0.0328) - r.xy * 0.0022;
    vec2 d = abs(local) - size + 0.005;
    float outline = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - 0.005;
    outline += 0.016 * smoothstep(0.22, 0.62, fbm(uv, ivec2(34), 5, 28));
    float face = smoothstep(0.0012, -0.0030, outline);

    vec3 clay = mix(vec3(0.245, 0.088, 0.055), vec3(0.350, 0.150, 0.088), r.z);
    clay = mix(clay, vec3(0.135, 0.066, 0.052), 0.85 * step(0.87, q.x));
    clay = mix(clay, vec3(0.430, 0.265, 0.170), 0.60 * step(0.92, q.y));
    clay *= 0.76 + 0.46 * q.z;
    clay *= 1.0 + 0.45 * blotch + 0.28 * grit + 0.06 * sand;
    Cell pit = scatter(uv, ivec2(150), 29);
    float pits = smoothstep(0.34, 0.12, pit.nearest) * step(0.80, pit.random.x);
    clay *= 1.0 - 0.45 * pits;

    vec3 mortar = vec3(0.325, 0.300, 0.265) * (1.0 + 0.30 * blotch + 0.25 * grit + 0.10 * sand);
    // Dirt settles where the mortar meets the brick.
    mortar *= mix(0.55, 1.0, smoothstep(0.0, 0.0045, outline));

    Surface s;
    s.color = mix(mortar, clay, face);
    float lean = dot(local, q.xy - 0.5) * 0.035;  // no two bricks sit quite flat
    s.height = mix(-0.0075 + 0.0016 * grit,
                   0.0011 * grit + 0.0002 * sand - 0.0022 * pits + lean + 0.0018 * (r.x - 0.5),
                   face);
    s.roughness = mix(0.96, 0.84 + 0.12 * grit, face);
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

// Where the paint has come off: ragged spots that keep to a few places.
float chips(vec2 at, int octaves) {
    return smoothstep(0.62, 0.68, fbm(at, ivec2(22), octaves, 36) + 0.75 * fbm(at, ivec2(4), 3, 35) + 0.10);
}

Surface painted_metal() {
    float fade = fbm(uv, ivec2(3), 5, 31);
    float blotch = fbm(uv, ivec2(12), 5, 32);
    float speck = noise(uv, ivec2(300), 33);
    float runs = fbm(uv, ivec2(52, 2), 4, 34);
    float rust = chips(uv, 6);
    // Rust water runs down from every chip.
    float bleed = 0.0;
    for (int i = 1; i <= 8; ++i) {
        vec2 above = uv + vec2(0.004 * runs, 0.016 * float(i));
        bleed = max(bleed, chips(above, 4) * (1.0 - float(i) / 9.0));
    }
    bleed *= smoothstep(-0.25, 0.35, runs) * (1.0 - rust);
    float scratch = scratches(uv, ivec2(9), 37, 0.55, 0.0050, 0.6);

    vec3 rust_color = mix(vec3(0.070, 0.026, 0.014), vec3(0.190, 0.072, 0.028),
                          ramp(-0.5, 0.5, blotch + 0.5 * speck));
    Surface s;
    s.color = vec3(0.90) * (1.0 + 0.10 * fade + 0.07 * blotch + 0.02 * speck);
    s.color *= 1.0 - 0.20 * ramp(0.0, 0.6, runs);  // rain leaves streaks of grime
    s.color = mix(s.color, vec3(0.20, 0.085, 0.036), bleed * 0.62);
    s.color = mix(s.color, vec3(0.24, 0.22, 0.20), 0.55 * scratch);
    s.color = mix(s.color, rust_color, rust);
    s.mask = (1.0 - rust) * (1.0 - 0.62 * bleed) * (1.0 - 0.55 * scratch);
    s.height = 0.0016 * fbm(uv, ivec2(4), 3, 38) + 0.00012 * speck;  // dented sheet
    s.height += rust * (0.0004 * blotch + 0.0003 * speck - 0.0002) - 0.0002 * scratch;
    s.roughness = mix(0.44 + 0.16 * fade + 0.10 * blotch, 0.90, max(rust, bleed * 0.7));
    s.metallic = 0.0;
    return s;
}

Surface steel() {
    float patches = fbm(uv, ivec2(5), 6, 41);
    float brushed = fbm(uv, ivec2(6, 260), 3, 42);
    float scratch = scratches(uv, ivec2(14), 43, 0.8, 0.010, 0.0);
    float grime = smoothstep(-0.15, 0.65, fbm(uv, ivec2(9), 6, 44));

    Surface s;
    s.color = vec3(0.50, 0.505, 0.51) * (1.0 + 0.14 * patches + 0.07 * brushed);
    s.color = mix(s.color, vec3(0.66), 0.6 * scratch);
    s.color = mix(s.color, vec3(0.105, 0.088, 0.070), 0.70 * grime);
    s.height = 0.00006 * brushed - 0.00012 * scratch + 0.00035 * patches;
    s.roughness = 0.40 + 0.16 * patches + 0.05 * brushed - 0.10 * scratch + 0.30 * grime;
    s.metallic = 1.0 - 0.55 * grime;
    s.mask = 1.0;
    return s;
}

Surface wood() {
    // Growth lines run along u and swerve around knots.
    vec2 p = uv + vec2(0.0, 0.012 * fbm(uv, ivec2(2, 6), 4, 51));
    float knot = 0.0;
    for (int i = 0; i < 7; ++i) {
        vec3 r = random3(ivec2(i, 0), 52);
        vec2 to = fract(uv - r.xy + 0.5) - 0.5;
        float size = 0.010 + 0.013 * r.z;
        float d = length(to * vec2(0.55, 1.0)) / size;
        p.y += sign(to.y) * size * 0.95 * exp(-d * 0.75);
        knot = max(knot, smoothstep(1.15, 0.55, d));
    }
    float rings = fbm(p, ivec2(2, 34), 3, 53);
    float lines = 0.5 + 0.5 * sin((p.y * 58.0 + 2.6 * rings) * 6.2831853);
    float fibre = fbm(uv, ivec2(7, 280), 3, 54);
    float tone = fbm(uv, ivec2(2, 7), 4, 55);
    float split = smoothstep(0.48, 0.62, fbm(p, ivec2(3, 90), 3, 56));

    Surface s;
    s.color = mix(vec3(0.385, 0.255, 0.145), vec3(0.225, 0.130, 0.066), lines * lines * 0.75);
    s.color *= 1.0 + 0.28 * tone + 0.26 * fibre;
    // Weather turns bare wood grey.
    s.color = mix(s.color, vec3(dot(s.color, vec3(0.34))) * vec3(1.06, 1.0, 0.94),
                  0.28 + 0.35 * ramp(-0.3, 0.6, tone));
    s.color = mix(s.color, vec3(0.085, 0.048, 0.028), knot * 0.8);
    s.color *= 1.0 - 0.65 * split;
    s.height = 0.00035 * lines + 0.00035 * fibre - 0.0014 * split;
    s.roughness = 0.80 + 0.10 * fibre;
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

// Glazed wall tiles, once white, laid like bricks.
Surface tiles() {
    const vec2 pitch = vec2(0.15, 0.075);
    vec2 p = uv * 1.2;
    float row = floor(p.y / pitch.y);
    float along = p.x + 0.5 * pitch.x * mod(row, 2.0);
    float column = floor(along / pitch.x);
    ivec2 id = wrap(ivec2(column, row), ivec2(8, 16));
    vec3 r = random3(id, 61);
    vec3 q = random3(id, 62);

    float grime = fbm(uv, ivec2(3), 6, 63);
    float streaks = fbm(uv, ivec2(34, 2), 4, 64);
    float fine = fbm(uv, ivec2(60), 4, 65);

    vec2 local = vec2(along - (column + 0.5) * pitch.x, p.y - (row + 0.5) * pitch.y);
    vec2 size = vec2(0.0732, 0.0357);
    vec2 d = abs(local) - size + 0.003;
    float outline = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - 0.003;
    // Chipped corners, and here and there a tile that has come off.
    float chip = smoothstep(0.30, 0.55, fbm(uv, ivec2(26), 5, 66)) * step(0.55, r.x);
    outline += 0.020 * chip;
    float missing = step(0.975, r.y);
    float face = smoothstep(0.0006, -0.0006, outline) * (1.0 - missing);
    // Glaze thins towards the rounded edge.
    float edge = smoothstep(-0.0065, 0.0, outline);

    vec3 glaze = mix(vec3(0.600, 0.605, 0.560), vec3(0.690, 0.685, 0.640), r.z);
    glaze = mix(glaze, vec3(0.500, 0.500, 0.430), 0.6 * step(0.90, q.x));
    glaze *= 1.0 - 0.10 * edge;
    // Hairline crazing in the old glaze.
    Cell craze = scatter(uv + 0.006 * vec2(fine, -fine), ivec2(46), 67);
    float line = smoothstep(0.030, 0.006, craze.second - craze.nearest) * step(0.45, q.y);
    glaze *= 1.0 - 0.16 * line;
    float dirt = ramp(-0.05, 0.75, grime + 0.45 * streaks);
    glaze = mix(glaze, vec3(0.225, 0.195, 0.140), 0.62 * dirt);

    vec3 grout = vec3(0.150, 0.138, 0.115) * (1.0 + 0.4 * fine) * (1.0 - 0.35 * dirt);
    vec3 bare = vec3(0.330, 0.315, 0.285) * (1.0 + 0.35 * fine);
    grout = mix(grout, bare, missing);

    Surface s;
    s.color = mix(grout, glaze, face);
    s.height = mix(-0.0022 + 0.0006 * fine, 0.0, face);
    s.height -= 0.0016 * smoothstep(-0.0040, 0.0, outline) * face;
    s.height += face * dot(local, q.xy - 0.5) * 0.045;  // none sits quite flat
    s.roughness = mix(0.93, 0.13 + 0.50 * dirt + 0.05 * fine + 0.10 * line, face);
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

// Threads passing over and under each other.
float weave(vec2 p, out float across) {
    vec2 cell = floor(p);
    vec2 f = fract(p) - 0.5;
    across = mod(cell.x + cell.y, 2.0);
    vec2 g = across > 0.5 ? f.yx : f;
    float round_thread = sqrt(max(0.0, 1.0 - 4.0 * g.x * g.x));
    return round_thread * (0.62 + 0.38 * cos(g.y * 3.1415927));
}

// Heavy work cloth. The colour comes from whoever wears it.
Surface fabric() {
    float across;
    float thread = weave(uv * 260.0, across);
    // Twill: each row of threads is shifted, which shows as fine diagonals.
    float twill = 0.5 + 0.5 * sin((uv.x + uv.y) * 65.0 * 6.2831853);
    float worn = fbm(uv, ivec2(5), 6, 71);
    float creases = fbm(uv + 0.05 * vec2(worn, -worn), ivec2(4, 3), 4, 72);
    float sharp = 1.0 - abs(fbm(uv, ivec2(6, 5), 4, 73)) * 2.6;
    float stain = smoothstep(0.18, 0.55, fbm(uv, ivec2(3), 6, 74));

    Surface s;
    s.color = vec3(0.78 + 0.16 * thread + 0.06 * twill + 0.16 * worn);
    s.color *= 1.0 + 0.10 * max(0.0, sharp);  // folds fade first
    s.color *= mix(vec3(1.0), vec3(0.52, 0.46, 0.38), 0.75 * stain);
    s.height = 0.00020 * thread + 0.0036 * creases + 0.0010 * max(0.0, sharp);
    s.roughness = 0.90 + 0.05 * worn - 0.12 * stain;
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

Surface polymer() {
    float stipple = noise(uv, ivec2(170), 81);
    float worn = fbm(uv, ivec2(4), 6, 82);
    float scratch = scratches(uv, ivec2(8), 83, 0.5, 0.008, 0.0);
    Surface s;
    s.color = vec3(0.92 + 0.14 * worn + 0.05 * stipple) + 0.35 * scratch;
    s.height = 0.00004 * stipple - 0.00004 * scratch;
    s.roughness = 0.50 + 0.16 * worn + 0.05 * stipple;
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

Surface glass() {
    float dust = fbm(uv, ivec2(5), 6, 91);
    float runs = fbm(uv, ivec2(60, 3), 4, 92);
    float dirt = ramp(0.0, 0.8, dust + 0.5 * runs);
    Surface s;
    s.color = mix(vec3(0.018, 0.022, 0.024), vec3(0.16, 0.15, 0.13), 0.35 * dirt);
    s.height = 0.0006 * fbm(uv, ivec2(3), 2, 93);
    s.roughness = 0.05 + 0.30 * dirt;
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

// Something that has not seen the sun for a long time.
Surface skin() {
    float patches = fbm(uv, ivec2(4), 6, 101);
    float mottling = fbm(uv, ivec2(17), 5, 102);
    Cell pore = scatter(uv, ivec2(150), 103);
    float pores = smoothstep(0.42, 0.05, pore.nearest);
    // Veins: thin ridges of noise, wandering and branching.
    vec2 bent = uv + 0.05 * vec2(fbm(uv, ivec2(5), 4, 104), fbm(uv, ivec2(5), 4, 105));
    float thick = smoothstep(0.055, 0.0, abs(fbm(bent, ivec2(5), 3, 106)));
    float thin = smoothstep(0.050, 0.0, abs(fbm(bent, ivec2(12), 3, 107))) * 0.6;
    float vein = max(thick, thin) * smoothstep(-0.25, 0.35, patches);
    float wrinkle = fbm(uv + 0.02 * vec2(mottling), ivec2(9, 60), 4, 108);
    float sore = smoothstep(0.34, 0.50, fbm(uv, ivec2(6), 5, 109));

    Surface s;
    s.color = mix(vec3(0.340, 0.315, 0.275), vec3(0.250, 0.215, 0.205), ramp(-0.4, 0.5, patches));
    s.color *= 1.0 + 0.24 * mottling + 0.12 * wrinkle;
    s.color = mix(s.color, vec3(0.145, 0.095, 0.120), 0.55 * vein);
    s.color = mix(s.color, vec3(0.200, 0.060, 0.045), 0.75 * sore);
    s.color *= 1.0 - 0.25 * pores;
    s.height = 0.0011 * vein + 0.0009 * wrinkle - 0.0003 * pores + 0.0012 * mottling - 0.0010 * sore;
    s.roughness = 0.52 + 0.14 * mottling + 0.10 * pores - 0.24 * sore - 0.06 * vein;
    s.metallic = 0.0;
    s.mask = 1.0;
    return s;
}

// Cracked, horny plates with something darker between them.
Surface hide() {
    vec2 bent = uv + 0.018 * vec2(fbm(uv, ivec2(9), 4, 111), fbm(uv, ivec2(9), 4, 112));
    Cell plate = scatter(bent, ivec2(15), 113);
    Cell scale = scatter(bent, ivec2(52), 114);
    float gap = smoothstep(0.02, 0.17, plate.second - plate.nearest);
    float small_gap = smoothstep(0.02, 0.22, scale.second - scale.nearest);
    float grain = fbm(uv, ivec2(70), 4, 115);
    float tone = fbm(uv, ivec2(4), 5, 116);

    Surface s;
    s.color = mix(vec3(0.060, 0.050, 0.044), vec3(0.150, 0.122, 0.098), plate.random.x * 0.7 + 0.3 * scale.random.y);
    s.color *= 1.0 + 0.35 * tone + 0.30 * grain;
    s.color *= mix(0.55, 1.0, small_gap);
    s.color = mix(vec3(0.040, 0.016, 0.013), s.color, gap);
    s.height = 0.0050 * gap * (0.7 + 0.6 * plate.random.y) + 0.0014 * small_gap + 0.0006 * grain;
    s.roughness = mix(0.34, 0.60 + 0.16 * grain, gap);
    s.metallic = 0.0;
    s.mask = gap;
    return s;
}

// Chain-link fence. The mask is the shape of the wires.
Surface wire() {
    vec2 p = uv * 8.0;  // diamonds per tile
    float strand = 9.0;
    float height = 0.0;
    for (int way = 0; way < 2; ++way) {
        // Wires run diagonally and bend round each other where they cross.
        float across = way == 0 ? p.x + p.y : p.x - p.y;
        float along = way == 0 ? p.x - p.y : p.x + p.y;
        float bend = 0.055 * sin(along * 6.2831853);
        float d = abs(fract(across + bend) - 0.5) / 1.41421;
        if (d < strand) {
            strand = d;
            height = cos(along * 3.1415927 + float(way) * 1.5707963);
        }
    }
    float grey = fbm(uv, ivec2(9), 4, 121);
    float rust = smoothstep(0.12, 0.45, fbm(uv, ivec2(5), 5, 122));
    Surface s;
    s.color = mix(vec3(0.33, 0.335, 0.335) * (1.0 + 0.3 * grey), vec3(0.16, 0.075, 0.035), 0.75 * rust);
    s.mask = clamp(0.5 + (0.042 - strand) * 16.0, 0.0, 1.0);
    s.height = 0.0020 * sqrt(max(0.0, 1.0 - strand * strand / 0.0018)) + 0.0006 * height;
    s.roughness = mix(0.45, 0.85, rust);
    s.metallic = 1.0 - rust;
    return s;
}

void main() {
    Surface s;
    if (material == ASPHALT) s = asphalt();
    else if (material == CONCRETE) s = concrete();
    else if (material == BRICK) s = brick();
    else if (material == PAINTED_METAL) s = painted_metal();
    else if (material == STEEL) s = steel();
    else if (material == WOOD) s = wood();
    else if (material == TILES) s = tiles();
    else if (material == FABRIC) s = fabric();
    else if (material == POLYMER) s = polymer();
    else if (material == SKIN) s = skin();
    else if (material == HIDE) s = hide();
    else if (material == GLASS) s = glass();
    else if (material == WIRE) s = wire();
    else s = Surface(vec3(0.5), 1.0, 0.0, 0.6, 0.0);
    color_out = vec4(clamp(s.color, 0.0, 1.0), clamp(s.mask, 0.0, 1.0));
    surface_out = vec4(s.height, clamp(s.roughness, 0.04, 1.0), clamp(s.metallic, 0.0, 1.0), 1.0);
}
