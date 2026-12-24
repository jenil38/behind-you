// Works out how light from lamps, sun and sky spreads through a level, by following
// rays between its boxes. Each STEP is a separate program, and most are run many
// times over small pieces of the image so that no single one takes long.
struct Box {
    vec4 center;
    vec4 half_size;
    vec4 albedo;
};
struct Panel {
    vec4 center;    // w: 1 if the lamp can fail
    vec4 half_u;
    vec4 half_v;
    vec4 radiance;
};
layout(std430, binding = 0) readonly buffer Boxes { Box boxes[]; };
layout(std430, binding = 1) readonly buffer Rects { ivec4 rects[]; };  // of box * 6 + face
layout(std430, binding = 2) readonly buffer Lamps { Panel lamps[]; };

layout(binding = 0) uniform usampler2D face_ids;  // 1 + box * 6 + face, or 0
layout(binding = 1) uniform sampler2D from_steady;
layout(binding = 2) uniform sampler2D from_failing;
layout(binding = 3) uniform samplerCube sky;
layout(binding = 7) uniform sampler2D randoms;

uniform int box_count;
uniform int lamp_count;
uniform int rays;
uniform int round_number;
uniform int first_row;
uniform vec3 sun;        // direction, zero without one
uniform vec3 sun_light;

const float PI = 3.14159265;
float luminance_of(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

vec4 random4(ivec2 p, int salt) {
    return texelFetch(randoms, (p + ivec2(salt * 73 + (p.y >> 8) * 57, salt * 151 + (p.x >> 8) * 91)) & 255, 0);
}
// Evenly spread pairs of numbers.
vec2 spread(int i, vec2 start) { return fract(start + float(i) * vec2(0.7548776662, 0.5698402910)); }

vec3 across(vec3 n) { return normalize(abs(n.y) < 0.9 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0))); }
vec3 around(vec3 n, vec2 r) {  // more often close to n, as light counts most there
    vec3 x = across(n);
    float angle = 6.2831853 * r.x;
    return normalize(sqrt(r.y) * (cos(angle) * x + sin(angle) * cross(n, x)) + sqrt(1.0 - r.y) * n);
}

struct Hit {
    float distance;
    int box;       // -1 if nothing was hit
    bool buried;   // the start lies inside a box
};
Hit follow(vec3 start, vec3 direction, float limit) {
    vec3 slope = 1.0 / (direction + vec3(1e-6));
    Hit hit = Hit(limit, -1, false);
    for (int i = 0; i < box_count; ++i) {
        vec3 middle = (boxes[i].center.xyz - start) * slope;
        vec3 reach = abs(slope) * boxes[i].half_size.xyz;
        vec3 a = middle - reach;
        vec3 b = middle + reach;
        float enter = max(max(a.x, a.y), a.z);
        float leave = min(min(b.x, b.y), b.z);
        if (enter < leave && leave > 0.0) {
            if (enter < 0.0) hit.buried = true;
            else if (enter < hit.distance) { hit.distance = enter; hit.box = i; }
        }
    }
    return hit;
}
bool blocked(vec3 start, vec3 to) {  // is something between start and start + to?
    vec3 slope = 1.0 / (to + vec3(1e-6));
    for (int i = 0; i < box_count; ++i) {
        vec3 middle = (boxes[i].center.xyz - start) * slope;
        vec3 reach = abs(slope) * boxes[i].half_size.xyz;
        vec3 a = middle - reach;
        vec3 b = middle + reach;
        float enter = max(max(a.x, a.y), a.z);
        if (enter < min(min(b.x, b.y), b.z) && enter > 0.0 && enter < 1.0) return true;
    }
    return false;
}

// Where a point of a box's surface is kept in the image.
vec2 place_of(int box, vec3 p, vec3 direction, out int face) {
    vec3 local = (p - boxes[box].center.xyz) / boxes[box].half_size.xyz;
    vec3 size = abs(local);
    int axis = size.x > size.y && size.x > size.z ? 0 : size.y > size.z ? 1 : 2;
    face = box * 6 + axis * 2 + (local[axis] < 0.0 ? 1 : 0);
    ivec4 rect = rects[face];
    vec2 at = 0.5 + 0.5 * vec2(axis == 0 ? local.z : local.x, axis == 1 ? local.z : local.y);
    return (vec2(rect.xy) + 0.5 + clamp(at, 0.0, 1.0) * vec2(rect.zw - 1)) / vec2(textureSize(face_ids, 0));
}

// The spot in the world that a piece of the image stands for.
struct Texel {
    vec3 p;
    vec3 n;
    vec3 u;  // from one sample to the next
    vec3 v;
};
Texel texel_at(ivec2 pixel, int id) {
    Box box = boxes[id / 6];
    int axis = (id % 6) / 2;
    float side = id % 2 == 0 ? 1.0 : -1.0;
    int s = axis == 0 ? 2 : 0;
    int t = axis == 1 ? 2 : 1;
    ivec4 rect = rects[id];
    vec2 share = vec2(pixel - rect.xy) / vec2(max(rect.zw - 1, ivec2(1)));
    Texel texel;
    texel.p = box.center.xyz;
    texel.p[axis] += side * (box.half_size[axis] + 0.004);
    texel.p[s] += (share.x * 2.0 - 1.0) * box.half_size[s];
    texel.p[t] += (share.y * 2.0 - 1.0) * box.half_size[t];
    texel.n = vec3(0.0);
    texel.n[axis] = side;
    texel.u = vec3(0.0);
    texel.u[s] = 2.0 * box.half_size[s] / float(max(rect.z - 1, 1));
    texel.v = vec3(0.0);
    texel.v[t] = 2.0 * box.half_size[t] / float(max(rect.w - 1, 1));
    return texel;
}
// Somewhere within the area of the texel, but not over the edge of the face.
vec3 scattered(Texel texel, int id, vec2 r) {
    vec3 p = texel.p + texel.u * (r.x - 0.5) + texel.v * (r.y - 0.5);
    vec3 inner = boxes[id / 6].half_size.xyz - 0.003 * (1.0 - abs(texel.n)) + 0.004 * abs(texel.n);
    return clamp(p, boxes[id / 6].center.xyz - inner, boxes[id / 6].center.xyz + inner);
}

#ifdef STEP_DIRECT
// Light straight from the lamps and the sun.
layout(local_size_x = 8, local_size_y = 8) in;
layout(rgba16f, binding = 0) writeonly uniform image2D sun_and_steady;
layout(rgba16f, binding = 1) writeonly uniform image2D failing;
layout(rgba16f, binding = 2) writeonly uniform image2D steady;
void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, first_row);
    int id = int(texelFetch(face_ids, pixel, 0).r) - 1;
    vec3 sum[2] = vec3[2](vec3(0.0), vec3(0.0));
    vec3 sunny = vec3(0.0);
    float valid = 0.0;
    if (id >= 0) {
        Texel texel = texel_at(pixel, id);
        vec4 r = random4(pixel, 3);
        // Points under another box hold no light and are filled in later.
        int open = 0;
        for (int i = 0; i < 4; ++i) {
            vec3 p = scattered(texel, id, vec2(i & 1, i >> 1) * 0.9 + 0.05);
            if (!follow(p, texel.n, 0.01).buried) ++open;
        }
        valid = open > 0 ? 1.0 : 0.0;
        for (int k = 0; k < lamp_count && valid > 0.0; ++k) {
            vec3 middle = lamps[k].center.xyz - texel.p;
            vec3 lamp_n = cross(lamps[k].half_u.xyz, lamps[k].half_v.xyz);
            float area = 4.0 * length(lamp_n);
            lamp_n = normalize(lamp_n);
            float size = length(lamps[k].half_u.xyz) + length(lamps[k].half_v.xyz);
            float square = dot(middle, middle);
            if (dot(middle, texel.n) < -size || dot(middle, lamp_n) > size ||
                luminance_of(lamps[k].radiance.rgb) * area / square < 0.0006) continue;
            // More samples where the lamp looks large.
            int samples = clamp(int(rays * size / sqrt(square)), 6, rays);
            vec3 light = vec3(0.0);
            float used = 0.0;
            for (int i = 0; i < samples; ++i) {
                vec3 p = scattered(texel, id, spread(i, r.zw));
                vec2 q = spread(i, r.xy) * 2.0 - 1.0;
                vec3 to = lamps[k].center.xyz + lamps[k].half_u.xyz * q.x + lamps[k].half_v.xyz * q.y - p;
                float d2 = dot(to, to);
                vec3 l = to / sqrt(d2);
                float strength = max(0.0, dot(l, texel.n)) * max(0.0, -dot(l, lamp_n)) / max(d2, 0.01);
                if (follow(p, texel.n, 0.01).buried) continue;
                used += 1.0;
                if (strength > 0.0 && !blocked(p, to * 0.995)) light += strength;
            }
            sum[int(lamps[k].center.w)] += light * lamps[k].radiance.rgb * area / max(used, 1.0);
        }
        float slant = dot(sun, texel.n);
        if (slant > 0.0 && valid > 0.0) {
            for (int i = 0; i < 8; ++i) {
                vec3 p = scattered(texel, id, spread(i, r.zw));
                if (!blocked(p, sun * 300.0)) sunny += sun_light * slant / 8.0;
            }
        }
    }
    imageStore(sun_and_steady, pixel, vec4(sum[0] + sunny, valid));
    imageStore(failing, pixel, vec4(sum[1], valid));
    imageStore(steady, pixel, vec4(sum[0], valid));
}
#endif

#ifdef STEP_GATHER
// Light that has bounced: look around from every point and add up what is there.
layout(local_size_x = 8, local_size_y = 8) in;
layout(rgba16f, binding = 0) uniform image2D sum_steady;   // a: rays that saw the sky
layout(rgba16f, binding = 1) uniform image2D sum_failing;  // a: rays used
void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, first_row);
    int id = int(texelFetch(face_ids, pixel, 0).r) - 1;
    if (id < 0) return;
    vec4 steady = imageLoad(sum_steady, pixel);
    vec4 failing = imageLoad(sum_failing, pixel);
    Texel texel = texel_at(pixel, id);
    vec4 r = random4(pixel, 11);
    vec4 q = random4(pixel, 12);
    for (int k = 0; k < rays; ++k) {
        int i = k + round_number * rays;
        vec3 p = scattered(texel, id, spread(i, q.xy));
        vec3 direction = around(texel.n, spread(i, r.xy));
        Hit hit = follow(p, direction, 1000.0);
        if (hit.buried) continue;
        failing.a += 1.0;
        if (hit.box < 0) {
            steady.rgb += PI * textureLod(sky, direction, 3.0).rgb;
            steady.a += 1.0;
        } else {
            int face;
            vec2 at = place_of(hit.box, p + direction * hit.distance, direction, face);
            vec3 albedo = boxes[hit.box].albedo.rgb;
            steady.rgb += albedo * textureLod(from_steady, at, 0.0).rgb;
            failing.rgb += albedo * textureLod(from_failing, at, 0.0).rgb;
        }
    }
    imageStore(sum_steady, pixel, steady);
    imageStore(sum_failing, pixel, failing);
}
#endif

#ifdef STEP_COMBINE
// Direct light plus the bounced light so far, smoothed over neighbours when asked.
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 4) uniform sampler2D direct_steady;
layout(binding = 5) uniform sampler2D direct_failing;
layout(binding = 6) uniform sampler2D sum_steady;
layout(binding = 8) uniform sampler2D sum_failing;
layout(rgba16f, binding = 0) writeonly uniform image2D out_steady;
layout(rgba16f, binding = 1) writeonly uniform image2D out_failing;  // a: 1 if known
uniform int smoothing;
void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, first_row);
    uint id = texelFetch(face_ids, pixel, 0).r;
    vec4 steady = vec4(0.0);
    vec3 failing = vec3(0.0);
    float weights = 0.0;
    for (int y = -smoothing; y <= smoothing; ++y) {
        for (int x = -smoothing; x <= smoothing; ++x) {
            ivec2 at = pixel + ivec2(x, y);
            if (at.x < 0 || at.y < 0 || texelFetch(face_ids, at, 0).r != id) continue;
            vec4 b = texelFetch(sum_failing, at, 0);
            if (b.a < 1.0) continue;
            float weight = exp(-float(x * x + y * y) / max(0.8 * float(smoothing * smoothing), 0.1));
            steady += weight * texelFetch(sum_steady, at, 0) / b.a;
            failing += weight * b.rgb / b.a;
            weights += weight;
        }
    }
    vec4 direct_a = texelFetch(direct_steady, pixel, 0);
    vec4 direct_b = texelFetch(direct_failing, pixel, 0);
    if (weights > 0.0) {
        steady /= weights;
        failing /= weights;
    }
    float known = id > 0u && direct_a.a > 0.0 ? 1.0 : 0.0;
    imageStore(out_steady, pixel, vec4(direct_a.rgb + steady.rgb, steady.a) * known);
    imageStore(out_failing, pixel, vec4(direct_b.rgb + failing, 1.0) * known);
}
#endif

#ifdef STEP_FILL
// Points hidden under something take over the light next to them, so that it does
// not get darker towards the edge of whatever covers them.
layout(local_size_x = 8, local_size_y = 8) in;
layout(rgba16f, binding = 0) writeonly uniform image2D out_steady;
layout(rgba16f, binding = 1) writeonly uniform image2D out_failing;
void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, first_row);
    uint id = texelFetch(face_ids, pixel, 0).r;
    vec4 a = texelFetch(from_steady, pixel, 0);
    vec4 b = texelFetch(from_failing, pixel, 0);
    if (id > 0u && b.a == 0.0) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                ivec2 at = pixel + ivec2(x, y);
                if (at.x < 0 || at.y < 0 || texelFetch(face_ids, at, 0).r != id) continue;
                vec4 c = texelFetch(from_failing, at, 0);
                a += texelFetch(from_steady, at, 0) * c.a;
                b += c;
            }
        }
        if (b.a > 0.0) {
            a /= b.a;
            b /= b.a;
        }
    }
    imageStore(out_steady, pixel, a);
    imageStore(out_failing, pixel, b);
}
#endif

#ifdef STEP_AIR
// Light passing through points in the air, for everything that moves.
layout(local_size_x = 4, local_size_y = 1, local_size_z = 4) in;
layout(rgba16f, binding = 0) writeonly uniform image3D out_steady;
layout(rgba16f, binding = 1) writeonly uniform image3D out_steady_from;
layout(rgba16f, binding = 2) writeonly uniform image3D out_failing;
layout(rgba16f, binding = 3) writeonly uniform image3D out_failing_from;
uniform vec3 low;
uniform vec3 step_size;
void main() {
    ivec3 cell = ivec3(gl_GlobalInvocationID) + ivec3(0, first_row, 0);
    vec3 p = low + (vec3(cell) + 0.5) * step_size;
    // Move out of boxes, through the nearest side.
    for (int turn = 0; turn < 3; ++turn) {
        for (int i = 0; i < box_count; ++i) {
            vec3 to = p - boxes[i].center.xyz;
            vec3 inner = boxes[i].half_size.xyz + 0.12 - abs(to);
            if (all(greaterThan(inner, vec3(0.0)))) {
                int axis = inner.x < inner.y && inner.x < inner.z ? 0 : inner.y < inner.z ? 1 : 2;
                if (axis == 1 && boxes[i].center.y < 0.0) to.y = 1.0;
                p[axis] += inner[axis] * (to[axis] < 0.0 ? -1.0 : 1.0);
            }
        }
    }
    vec3 light[2] = vec3[2](vec3(0.0), vec3(0.0));
    vec3 from[2] = vec3[2](vec3(0.0), vec3(0.0));
    float open = 0.0;
    vec4 r = random4(cell.xz + cell.y * 31, 21);
    for (int i = 0; i < rays; ++i) {
        vec2 q = spread(i, r.xy);
        float z = q.x * 2.0 - 1.0;
        float angle = 6.2831853 * q.y;
        vec3 direction = vec3(sqrt(1.0 - z * z) * vec2(cos(angle), sin(angle)), z).xzy;
        Hit hit = follow(p, direction, 1000.0);
        vec3 seen[2] = vec3[2](vec3(0.0), vec3(0.0));
        if (hit.box < 0) {
            seen[0] = textureLod(sky, direction, 3.0).rgb;
            open += 1.0;
        } else {
            int face;
            vec2 at = place_of(hit.box, p + direction * hit.distance, direction, face);
            vec3 albedo = boxes[hit.box].albedo.rgb / PI;
            seen[0] = albedo * textureLod(from_steady, at, 0.0).rgb;
            seen[1] = albedo * textureLod(from_failing, at, 0.0).rgb;
        }
        for (int k = 0; k < 2; ++k) {
            light[k] += seen[k] / float(rays);
            from[k] += direction * luminance_of(seen[k]) / float(rays);
        }
    }
    for (int k = 0; k < lamp_count; ++k) {
        vec3 lamp_n = cross(lamps[k].half_u.xyz, lamps[k].half_v.xyz);
        float area = 4.0 * length(lamp_n);
        lamp_n = normalize(lamp_n);
        for (int i = 0; i < 8; ++i) {
            vec2 q = spread(i, r.zw) * 2.0 - 1.0;
            vec3 to = lamps[k].center.xyz + lamps[k].half_u.xyz * q.x + lamps[k].half_v.xyz * q.y - p;
            float d2 = dot(to, to);
            vec3 l = to / sqrt(d2);
            float share = max(0.0, -dot(l, lamp_n)) * area / max(d2, 0.09) / (4.0 * PI) / 8.0;
            if (share > 1e-6 && !blocked(p, to * 0.99)) {
                int which = int(lamps[k].center.w);
                light[which] += lamps[k].radiance.rgb * share;
                from[which] += l * luminance_of(lamps[k].radiance.rgb) * share;
            }
        }
    }
    imageStore(out_steady, cell, vec4(light[0], open / float(rays)));
    imageStore(out_steady_from, cell, vec4(from[0] / (luminance_of(light[0]) + 1e-6), 0.0));
    imageStore(out_failing, cell, vec4(light[1], 0.0));
    imageStore(out_failing_from, cell, vec4(from[1] / (luminance_of(light[1]) + 1e-6), 0.0));
}
#endif
