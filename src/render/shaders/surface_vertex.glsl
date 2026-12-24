layout(location = 0) in vec3 position;
layout(location = 1) in uvec4 bone_in;  // two bones and the weight of the second
layout(location = 2) in vec4 normal_in;
layout(location = 3) in vec4 tangent_in;
layout(location = 4) in vec2 uv_in;
layout(location = 5) in vec4 tint_in;
layout(location = 6) in uvec4 kind_in;
layout(location = 7) in vec2 light_uv_in;

uniform mat4 clip;
#ifdef MIRRORED
uniform float cut_height;  // nothing below this belongs in the mirror image
#endif
invariant gl_Position;

#ifdef MOVING
layout(std430, binding = 3) readonly buffer Bones { mat4 bones[]; };
uniform int first_bone;
#endif
#ifdef MOTION
layout(std430, binding = 5) readonly buffer BonesBefore { mat4 bones_before[]; };  // one frame ago
uniform mat4 clip_now;
uniform mat4 clip_before;
out vec4 place_now;
out vec4 place_before;
#endif

#ifndef DEPTH_ONLY
out vec3 world;
out vec3 normal;
out vec3 tangent;
out vec2 uv;
out vec4 tint;
out vec2 light_uv;
flat out uvec3 kind;
#endif

void main() {
#ifdef MOVING
    float weight = float(bone_in.z) / 255.0;
    mat4 bone = bones[first_bone + int(bone_in.x)] * (1.0 - weight) + bones[first_bone + int(bone_in.y)] * weight;
    vec4 place = bone * vec4(position, 1.0);
#else
    vec4 place = vec4(position, 1.0);
#endif
    gl_Position = clip * place;
#ifdef MOTION
    mat4 last = bones_before[first_bone + int(bone_in.x)] * (1.0 - weight) + bones_before[first_bone + int(bone_in.y)] * weight;
    place_now = clip_now * place;
    place_before = clip_before * (last * vec4(position, 1.0));
#endif
#ifdef MIRRORED
    gl_ClipDistance[0] = place.y - cut_height;
#endif
#ifndef DEPTH_ONLY
    world = place.xyz;
#ifdef MOVING
    normal = mat3(bone) * normal_in.xyz;
    tangent = mat3(bone) * tangent_in.xyz;
#else
    normal = normal_in.xyz;
    tangent = tangent_in.xyz;
#endif
    uv = uv_in;
    tint = vec4(tint_in.rgb * tint_in.rgb, tint_in.a);
    light_uv = light_uv_in;
    kind = kind_in.xyz;
#endif
}
