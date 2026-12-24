// Streaks of rain that fill a block of air around the eye. Needs frame.glsl and
// lighting.glsl.
layout(binding = 7) uniform sampler2D randoms;
out vec2 at;
out vec4 color;
void main() {
    const vec3 block = vec3(26.0, 12.0, 26.0);
    vec4 r = texelFetch(randoms, ivec2(gl_InstanceID & 255, (gl_InstanceID >> 8) & 255), 0);
    vec4 q = texelFetch(randoms, ivec2((gl_InstanceID + 91) & 255, ((gl_InstanceID >> 8) + 57) & 255), 0);
    vec3 fall = vec3(1.1 + 0.5 * q.x, -9.5 - 2.0 * q.y, 0.4);
    vec3 p = vec3(r.xyz + q.xyz / 256.0) * block + fall * eye.w;
    vec3 low = eye.xyz - block * vec3(0.5, 0.35, 0.5);
    p = low + mod(p - low, block);
    at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    vec3 along = normalize(fall);
    vec3 to_eye = eye.xyz - p;
    vec3 x = normalize(cross(along, to_eye));
    float away = length(to_eye);
    float width = max(0.0022, away * 0.00055);
    Air air = air_at(p);
    vec3 light = air.color * 2.2 + sky_flash.rgb * 0.05;
    for (int i = 0; i < counts.x; ++i) {
        vec3 to = spots[i].position.xyz - p;
        float square = dot(to, to);
        light += vec3(1.0, 0.94, 0.82) * beam(-dot(to / sqrt(square), spots[i].direction.xyz)) * spots[i].direction.w / (square + 1.0) * 0.8;
    }
    float fade = smoothstep(0.35, 1.2, away) * smoothstep(13.0, 7.0, away) * (p.y > 0.0 ? 1.0 : 0.0);
    color = vec4(light, 0.30 * fade * 0.0022 / width);
    gl_Position = view_projection * vec4(p + x * at.x * width + along * at.y * 0.17, 1.0);
}
