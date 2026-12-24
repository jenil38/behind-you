// Bullet holes, a hair's breadth above the surface they were shot in.
struct Mark {
    vec4 place;   // w: size
    vec4 normal;  // w: random number
};
layout(std430, binding = 4) readonly buffer Marks { Mark marks[]; };
uniform mat4 clip;
out vec2 at;
flat out float seed;
void main() {
    Mark mark = marks[gl_InstanceID];
    at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    seed = mark.normal.w;
    vec3 n = mark.normal.xyz;
    vec3 x = normalize(abs(n.y) < 0.9 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0)));
    vec3 y = cross(n, x);
    float turn = seed * 6.2831853;
    vec3 u = x * cos(turn) + y * sin(turn);
    vec3 w = cross(n, u);
    gl_Position = clip * vec4(mark.place.xyz + n * 0.004 + (u * at.x + w * at.y) * mark.place.w, 1.0);
}
