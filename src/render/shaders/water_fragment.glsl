// Dirty water, up to the ankles. Needs frame.glsl and lighting.glsl.
in vec3 world;
layout(location = 0) out vec4 light_out;
layout(binding = 12) uniform sampler2D mirror_image;
layout(binding = 13) uniform sampler2D stains;
layout(binding = 14) uniform sampler2D drops;

float height_at(vec2 p) {
    // Slow swell with smaller waves crossing it.
    float t = eye.w;
    float h = texture(stains, p / 2.3 + vec2(0.021, 0.013) * t).b * 0.010;
    h += texture(stains, p / 0.9 + vec2(-0.043, 0.031) * t).g * 0.0045;
    for (int i = 0; i < counts.z; ++i) {
        // Rings that spread and die away.
        float d = distance(p, ripples[i].xy);
        float age = ripples[i].z;
        float front = d - age * 1.15;
        h += ripples[i].w * 0.020 * exp(-age * 1.5) * exp(-front * front * 22.0) * sin(front * 24.0) * smoothstep(0.0, 0.1, d);
    }
    return h;
}
void main() {
    vec2 p = world.xz;
    float e = 0.02;
    float h = height_at(p);
    vec3 n = normalize(vec3(h - height_at(p + vec2(e, 0.0)), e, h - height_at(p + vec2(0.0, e))));
    vec3 to_eye = eye.xyz - world;
    float away = length(to_eye);
    vec3 v = to_eye / away;
    n = normalize(mix(n, vec3(0.0, 1.0, 0.0), smoothstep(8.0, 40.0, away) * 0.7));

    Skin s;
    s.albedo = vec3(0.0);
    s.mirror = vec3(0.022);
    s.roughness = 0.06;
    s.n = n;
    s.v = v;
    s.nv = max(dot(n, v), 0.03);

    Air air = air_at(world + vec3(0.0, 0.5, 0.0));
    vec3 light = irradiance(air, vec3(0.0, 1.0, 0.0));
    // Silt and scum drift on it.
    float scum = smoothstep(0.55, 0.80, texture(stains, p / 6.1 + 0.004 * eye.w).r) * smoothstep(0.35, 0.7, texture(stains, p / 0.7).g);
    vec3 silt = mix(vec3(0.016, 0.019, 0.014), vec3(0.085, 0.078, 0.055), scum);
    vec3 result = silt / PI * light;

    vec4 at = mirror_matrix * vec4(world, 1.0);
    vec2 screen = at.xy / at.w * 0.5 + 0.5 + vec2(n.x, n.z * 1.5) * vec2(0.20, 0.34) / (1.0 + away * 0.10);
    float level = 0.6 + min(away * 0.05, 1.5);
    vec2 last = 1.0 - 1.5 * exp2(level) / (vec2(textureSize(mirror_image, 0)) * mirror_point.w);  // of the part that was drawn
    vec3 image = textureLod(mirror_image, clamp(screen, vec2(0.002), last) * mirror_point.w, level).rgb;
    float bounce = 0.022 + 0.978 * pow(1.0 - s.nv, 5.0);
    result += image * bounce * (1.0 - 0.7 * scum);
    for (int i = 0; i < counts.x; ++i) {
        vec3 l;
        vec3 power = spot_light(i, world, vec3(0.0, 1.0, 0.0), l);
        if (power.r > 0.0) result += (respond(s, l, 0.004) + silt / PI * max(0.0, l.y)) * power * PI;
    }
    // The bottom shows where one looks straight down into it.
    float murk = mix(0.55, 0.96, pow(1.0 - s.nv, 1.5));
    light_out = vec4(result, max(murk, scum * 0.9));
}
