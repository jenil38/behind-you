// Light, and how surfaces answer to it. Needs frame.glsl.
layout(binding = 2) uniform sampler2D map_steady;      // light on surfaces; a: how much sky they see
layout(binding = 3) uniform sampler2D map_failing;     // the same from lamps that can fail
layout(binding = 4) uniform sampler3D volume_steady;   // light in the air; a: sky
layout(binding = 5) uniform sampler3D volume_steady_from;   // where most of it comes from
layout(binding = 6) uniform sampler3D volume_failing;
layout(binding = 8) uniform sampler3D volume_failing_from;
layout(binding = 9) uniform sampler2DShadow sun_shadow;
layout(binding = 10) uniform sampler2DArrayShadow spot_shadow;
layout(binding = 11) uniform samplerCube surroundings;

// Light in the air around a point. Works for any direction a surface may face.
struct Air {
    vec3 color;  // average over all directions
    vec3 from;   // length 0: from everywhere alike, 1: all from one side
    float sky;
};
Air air_at(vec3 p) {
    vec3 at = (p - volume_low.xyz) * volume_scale.xyz;
    // Beyond the walls everything stands in the open.
    if (any(greaterThan(abs(at.xz - 0.5), vec2(0.53)))) at = vec3(0.5, 0.98, 0.5);
    vec4 a = texture(volume_steady, at);
    vec4 b = texture(volume_failing, at);
    vec3 from_a = texture(volume_steady_from, at).xyz;
    vec3 from_b = texture(volume_failing_from, at).xyz;
    a.rgb += sky_flash.rgb * a.a * 0.35;
    b.rgb *= volume_low.w;
    float bright_a = luminance(a.rgb) + 1e-6;
    float bright_b = luminance(b.rgb);
    return Air(a.rgb + b.rgb, (from_a * bright_a + from_b * bright_b) / (bright_a + bright_b), a.a);
}
float facing(Air air, vec3 n) { return max(0.08, 1.0 + 2.0 * dot(air.from, n)); }
vec3 irradiance(Air air, vec3 n) { return PI * air.color * facing(air, n); }

float sun_visible(vec3 p, vec3 n) {
    float slant = 1.0 - max(0.0, dot(n, sun_direction.xyz));
    vec3 at = (sun_matrix * vec4(p + n * (0.012 + 0.035 * slant) + sun_direction.xyz * 0.015, 1.0)).xyz;
    if (any(greaterThan(abs(at - 0.5), vec3(0.5)))) return 1.0;
    // Four smooth samples that together weigh a 3 x 3 neighbourhood like a tent.
    vec2 size = vec2(textureSize(sun_shadow, 0));
    vec2 p0 = at.xy * size + 0.5;
    vec2 cell = floor(p0);
    vec2 f = p0 - cell;
    vec2 base = cell - 0.5;
    vec2 w0 = 3.0 - 2.0 * f;
    vec2 w1 = 1.0 + 2.0 * f;
    vec2 u0 = (2.0 - f) / w0 - 1.0;
    vec2 u1 = f / w1 + 1.0;
    float sum = w0.x * w0.y * texture(sun_shadow, vec3((base + vec2(u0.x, u0.y)) / size, at.z)) +
                w1.x * w0.y * texture(sun_shadow, vec3((base + vec2(u1.x, u0.y)) / size, at.z)) +
                w0.x * w1.y * texture(sun_shadow, vec3((base + vec2(u0.x, u1.y)) / size, at.z)) +
                w1.x * w1.y * texture(sun_shadow, vec3((base + vec2(u1.x, u1.y)) / size, at.z));
    return sum / 16.0;
}

// The beam of a flashlight: a bright middle, rings from the reflector, a soft edge.
float beam(float cosine) {
    float angle = acos(clamp(cosine, -1.0, 1.0));
    float core = exp(-angle * angle / 0.012);
    float spill = (1.0 - smoothstep(0.24, 0.58, angle)) * (0.27 - 0.16 * angle + 0.008 * sin(angle * 60.0));
    return core + spill;
}
// Light from one flashlight arriving at p, and the direction towards it.
vec3 spot_light(int i, vec3 p, vec3 n, out vec3 l) {
    vec3 to = spots[i].position.xyz - p;
    float square = dot(to, to);
    l = to / sqrt(square);
    float strength = beam(-dot(l, spots[i].direction.xyz));
    float reach = spots[i].position.w;
    float fade = clamp(1.0 - square * square / (reach * reach * reach * reach), 0.0, 1.0);
    // A wide reflector: up close the light no longer grows without end.
    strength *= fade * fade * spots[i].direction.w * 1.3 / (square + 5.0);
    if (strength < 1e-4) return vec3(0.0);
    vec4 at = spots[i].shadow_matrix * vec4(p + n * 0.03 + l * 0.02, 1.0);
    vec3 q = at.xyz / at.w;
    float texel = 0.8 / float(textureSize(spot_shadow, 0).x);
    float open = 0.25 * (texture(spot_shadow, vec4(q.xy + vec2(-texel, -texel), float(i), q.z)) +
                         texture(spot_shadow, vec4(q.xy + vec2(texel, -texel), float(i), q.z)) +
                         texture(spot_shadow, vec4(q.xy + vec2(-texel, texel), float(i), q.z)) +
                         texture(spot_shadow, vec4(q.xy + vec2(texel, texel), float(i), q.z)));
    return vec3(1.0, 0.94, 0.82) * strength * open;
}

struct Skin {  // of anything: what light needs to know about a surface
    vec3 albedo;
    float roughness;
    vec3 mirror;  // colour of a reflection seen head-on
    vec3 n;
    vec3 v;
    float nv;
};
// Light bounced towards the eye out of light coming from l.
vec3 respond(Skin s, vec3 l, float softness) {
    float nl = dot(s.n, l);
    if (nl <= 0.0) return vec3(0.0);
    vec3 h = normalize(l + s.v);
    float nh = clamp(dot(s.n, h), 0.0, 1.0);
    float lh = clamp(dot(l, h), 0.0, 1.0);
    float a = max(s.roughness * s.roughness, 0.0025) + softness;
    float a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float spread = a2 / (PI * d * d);
    float shade = 0.5 / mix(2.0 * nl * s.nv, nl + s.nv, a);
    vec3 fresnel = s.mirror + (1.0 - s.mirror) * pow(1.0 - lh, 5.0);
    return (s.albedo / PI + spread * shade * fresnel) * nl;
}
// Share of the surroundings that a surface mirrors, by angle and roughness.
vec3 mirrored(vec3 mirror, float roughness, float nv) {
    vec4 r = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a + r.zw;
    return mirror * ab.x + ab.y;
}
vec3 surroundings_towards(vec3 p, vec3 r, float roughness) {
    if (volume_scale.w > 0.5) {
        // Indoors the reflection comes from the walls, not from far away.
        r = mix(r, vec3(1e-4), lessThan(abs(r), vec3(1e-4)));
        vec3 far = max((room_high.xyz - p) / r, (room_low.xyz - p) / r);
        r = p + r * max(0.0, min(min(far.x, far.y), far.z)) - mirror_point.xyz;
    }
    return textureLod(surroundings, r, roughness * 6.0).rgb;
}
// Darkness around feet, wheels and other things that touch the ground.
float feet_shade(vec3 p, vec3 n) {
    float open = 1.0;
    for (int i = 0; i < counts.y; ++i) {
        vec3 to = feet[i].xyz - p;
        float square = dot(to, to);
        float r2 = feet[i].w * feet[i].w;
        if (square < r2 * 30.0) {
            float covered = max(0.0, dot(n, to)) / sqrt(square) * r2 / max(square, r2);
            open *= 1.0 - 0.85 * covered;
        }
    }
    return open;
}
