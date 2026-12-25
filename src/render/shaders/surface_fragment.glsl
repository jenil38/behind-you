// Everything solid in the world. Needs frame.glsl and lighting.glsl.
layout(binding = 0) uniform sampler2DArray material_color;
layout(binding = 1) uniform sampler2DArray material_surface;
layout(binding = 12) uniform sampler2D mirror_image;  // the world upside down, seen in wet ground
layout(binding = 13) uniform sampler2D stains;        // large soft patterns
layout(binding = 14) uniform sampler2D drops;         // rings of rain drops on water
layout(binding = 15) uniform sampler2D picture;       // lettering

in vec3 world;
in vec3 normal;
in vec3 tangent;
in vec2 uv;
in vec4 tint;
in vec2 light_uv;
flat in uvec3 kind;
layout(location = 0) out vec4 light_out;

uniform vec3 instance_tint;
uniform vec3 instance_glow;
#ifdef MOVING
uniform vec3 instance_outline;
uniform int first_spot;  // what is held in the hand is not in the beam of its own lamp
#else
const int first_spot = 0;
#endif

void main() {
    int material = int(kind.x);
    vec3 at = vec3(uv, float(material));
#ifdef PRINT
    vec4 paint = texture(picture, uv);
    // Old paint wears off in patches.
    float left = texture(stains, (world.xz + world.yy * vec2(1.0, 0.7)) / 1.1).b * 0.6 +
                 texture(stains, (world.xz + world.yy * vec2(0.8, 1.0)) / 0.23).g * 0.4;
    float ink = paint.a * mix(1.0, smoothstep(0.30, 0.52, left), tint.a);
    if (ink < 0.02) discard;
    paint.a = 1.0;
#else
    vec4 paint = texture(material_color, at);
#endif
#ifdef CUTOUT
    // Sharpen the edge of the wire to about a pixel, however far away it is.
    float cover = clamp((paint.a - 0.5) / max(fwidth(paint.a), 0.0001) + 0.5, 0.0, 1.0);
    float distant = smoothstep(9.0, 26.0, distance(world, eye.xyz));
    cover = mix(cover, paint.a, distant);
    if (cover <= dither_now(gl_FragCoord.xy)) discard;  // averages out over a few frames
#endif
    vec4 finish = texture(material_surface, at);
    vec3 v = normalize(eye.xyz - world);
    vec3 n0 = dot(normal, normal) > 1e-8 ? normalize(gl_FrontFacing ? normal : -normal) : v;

    // Seen from very close or at a slant, bumps still have to face the eye.
    vec3 t = tangent - n0 * dot(tangent, n0);
    if (dot(t, t) < 1e-8) t = abs(n0.y) < 0.9 ? vec3(n0.z, 0.0, -n0.x) : vec3(1.0, 0.0, 0.0);
    t = normalize(t);
    vec2 slope = finish.xy * 2.0 - 1.0;
    vec3 n = normalize(t * slope.x + cross(n0, t) * slope.y + n0 * sqrt(max(0.05, 1.0 - dot(slope, slope))));

    vec3 base = tint.rgb * instance_tint;
#if !defined(MOVING) && !defined(PRINT) && !defined(CUTOUT)
    if (material == 3) {
        // Rust keeps to a few places of a large surface, so that tiles do not repeat.
        vec2 spot = abs(n0.y) > 0.6 ? world.xz : vec2(world.x - world.z, world.y);
        float rusty = smoothstep(0.42, 0.62, texture(stains, spot / 7.3 + 0.61).r + 0.25 * exp(-max(world.y, 0.0) * 1.5));
        float sound = (1.0 - paint.a) * (1.0 - rusty);
        paint = mix(paint, vec4(vec3(0.84), 1.0), sound);
        finish.z = mix(finish.z, 0.50, sound);
    }
#endif
#ifdef CUTOUT
    vec3 albedo = paint.rgb * base;
#else
    vec3 albedo = paint.rgb * mix(vec3(1.0), base, paint.a);
#endif
    float roughness = finish.z;
    float metal = finish.w;
#ifdef PRINT
    float open = 1.0;
    metal = 0.0;
    roughness = 0.62;
#else
    float open = tint.a;
#endif
    float pool = 0.0;

#ifndef MOVING
    // Nothing outdoors or underground stays the same colour over many metres.
    vec2 place = abs(n0.y) > 0.6 ? world.xz : vec2(world.x + world.z, world.y);
    vec4 stain = texture(stains, place / 17.0);
    vec4 stain2 = texture(stains, place / 5.3 + 0.37);
    float mottled = 0.62 * stain.r + 0.38 * stain2.g;
    albedo *= mix(1.0, 0.55 + 0.90 * mottled, 0.75);
    roughness = clamp(roughness + 0.22 * (stain2.b - 0.5), 0.03, 1.0);
    if (n0.y < 0.6) {
        // Dirt splashed up from the ground, and more of it in corners.
        float low = exp(-max(world.y, 0.0) * 2.6) * (0.35 + 0.9 * stain2.r);
        float grime = clamp(0.62 * low + 0.55 * (1.0 - open), 0.0, 0.85);
        albedo = mix(albedo, vec3(0.070, 0.060, 0.048), grime * 0.75);
        roughness = mix(roughness, 0.92, grime);
        metal *= 1.0 - grime;
    }
    float damp = 0.0;
#ifdef WET
    float wetness = ground.x;
    if (n0.y > 0.6) {
        // Water gathers in the low spots, and the stones stick out last.
        float depth = stain.g * 0.68 + stain2.r * 0.32 - (1.0 - wetness) * 0.62 - 0.17;
        if (world.y > 0.05) depth -= 0.25;
        damp = smoothstep(-0.16, 0.02, depth);
        pool = smoothstep(0.0, 0.05, depth - 0.045 * paint.a);
    } else {
        damp = wetness * smoothstep(0.35, 0.65, stain2.g + 0.3 * wetness);
    }
#endif
#ifdef FLOODED
    damp = max(damp, smoothstep(ground.y + 0.32, ground.y + 0.02, world.y + 0.16 * (stain2.g - 0.5)));
#endif
    if (damp > 0.0) {
        // Wet things are darker and smoother.
        float soak = damp * (1.0 - metal);
        albedo *= mix(1.0, 0.50, soak * clamp(roughness * 1.3 - 0.2, 0.0, 1.0));
        roughness = mix(roughness, min(roughness, 0.30), damp * 0.85);
    }
    if (pool > 0.0) {
        vec2 rings = (texture(drops, world.xz / 1.7).xy * 2.0 - 1.0) * ground.z;
        vec3 flat_water = normalize(vec3(rings.x * 0.35, 1.0, rings.y * 0.35));
        n = normalize(mix(n, flat_water, pool));
        albedo *= 1.0 - 0.45 * pool;
        roughness = mix(roughness, 0.035, pool);
        metal *= 1.0 - pool;
    }
#endif

    // Normals that vary within a pixel would sparkle; treat them as roughness.
    vec3 dx = dFdx(n);
    vec3 dy = dFdy(n);
    float rough2 = roughness * roughness;
    rough2 = sqrt(rough2 * rough2 + min(0.35 * (dot(dx, dx) + dot(dy, dy)), 0.18));
    roughness = clamp(sqrt(rough2), 0.03, 1.0);

    Skin s;
    s.albedo = albedo * (1.0 - metal);
    s.mirror = mix(vec3(0.04), albedo, metal);
    s.roughness = roughness;
    s.n = n;
    s.v = v;
    s.nv = max(dot(n, v), 0.03);

    Air air = air_at(world + n0 * 0.45);
    vec3 light;
    float sky;
    if (kind.z == 1u) {
        vec4 steady = texture(map_steady, light_uv);
        light = steady.rgb + texture(map_failing, light_uv).rgb * volume_low.w + sky_flash.rgb * steady.a;
        light *= clamp(facing(air, n) / facing(air, n0), 0.35, 1.8);
        sky = steady.a;
    } else {
        light = irradiance(air, n);
        sky = clamp(air.sky * 2.0, 0.0, 1.0);
    }
    float bodies = feet_shade(world, n0);
    float shade = open * bodies;
    // Cracks in bright things are lit by the things themselves.
    vec3 result = s.albedo / PI * light * max(vec3(shade), shade * (1.0 + 0.5 * s.albedo));

    // Reflections of the surroundings, dimmed where little light gets to.
    vec3 r = reflect(-v, n);
    float nearby = luminance(light) / PI;
    vec3 seen;
    if (volume_scale.w > 0.5) {
        seen = surroundings_towards(world, r, roughness) * clamp(nearby / ground.w, 0.03, 1.4);
    } else {
        vec3 far = surroundings_towards(world, r, roughness) + sky_flash.rgb * 0.2 * max(0.0, r.y + 0.2);
        // Low reflections hit whatever stands around, unless the view is open.
        seen = mix(light / PI * 0.45, far, smoothstep(0.05, 0.75, sky + 0.25 * r.y));
    }
#ifdef MIRROR
    if (n0.y > 0.6 && world.y < 0.04 && roughness < 0.62) {
        vec4 at = mirror_matrix * vec4(world, 1.0);
        vec2 screen = at.xy / at.w * 0.5 + 0.5 + vec2(n.x, n.z) * vec2(0.055, 0.10);
        // Uneven wet ground draws lamps out into long streaks.
        float stretch = 0.006 + 0.16 * roughness;
        float level = clamp(roughness * 9.0, 0.5, 5.0);
        // Only a part of the image is drawn each time. The blurred versions near its edge
        // hold some of what lies beyond.
        vec2 last = 1.0 - 1.5 * exp2(level) / (vec2(textureSize(mirror_image, 0)) * mirror_point.w);
        vec3 image = vec3(0.0);
        for (int i = 0; i < 4; ++i) {
            vec2 tap = screen + vec2(0.0, (float(i) - 1.5 + dither_now(gl_FragCoord.xy) - 0.5) * stretch);
            image += textureLod(mirror_image, clamp(tap, vec2(0.002), last) * mirror_point.w, level).rgb;
        }
        image *= 0.25;
        seen = mix(image, seen, smoothstep(0.42, 0.62, roughness));
    }
#endif
    float narrow = clamp(pow(s.nv + shade, exp2(-16.0 * roughness - 1.0)) - 1.0 + shade, 0.0, 1.0);
    result += seen * mirrored(s.mirror, roughness, s.nv) * narrow;

#ifdef SUN
    if (sun_direction.w > 0.0) {
        float visible = dot(n0, sun_direction.xyz) > -0.02 ? sun_visible(world, n0) : 0.0;
        if (visible > 0.0) {
            result += respond(s, sun_direction.xyz, 0.004) * sun_color.rgb * visible * mix(1.0, open, 0.5);
        }
    }
#endif
#ifdef SPOTS
    for (int i = first_spot; i < counts.x; ++i) {
        vec3 l;
        vec3 power = spot_light(i, world, n0, l);
        if (power.r > 0.0) result += respond(s, l, 0.01) * power * PI * mix(1.0, open, 0.5);
    }
#endif

    if (kind.y > 0u) {
        float level = float(kind.y & 127u) / 127.0;
        float power = (kind.y & 128u) != 0u ? volume_low.w : 1.0;
        result = mix(result, vec3(0.0), 0.5) + base * level * level * 60.0 * power;
    }
    result += instance_glow * (0.4 + 0.6 * paint.rgb);
#ifdef MOVING
    // As bright as the surroundings, or it would be lost in the sun and blinding indoors.
    float edge = 1.0 - clamp(dot(n0, v), 0.0, 1.0);
    result += instance_outline * edge * edge * edge * (0.05 + ground.w);
#endif
#ifdef MIRRORED
    result = min(result, vec3(14.0));  // or a lamp would be a hard white spot, however faint the mirror
#endif
    // One invalid number here would grow into a black square in the glow around lights.
    if (!(dot(result, vec3(1.0)) < 1e5)) result = vec3(0.0);
#if defined(PRINT)
    light_out = vec4(result, ink);
#else
    light_out = vec4(result, 1.0);
#endif
}
