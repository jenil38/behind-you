uniform mat4 clip;
uniform vec2 low;
uniform vec2 high;
uniform float level;
out vec3 world;
void main() {
    vec2 at = mix(low, high, vec2(gl_VertexID & 1, gl_VertexID >> 1));
    world = vec3(at.x, level, at.y);
    gl_Position = clip * vec4(world, 1.0);
}
