// Multiplies what is already there: dark in the hole, chipped and lighter around it.
in vec2 at;
flat in float seed;
layout(location = 0) out vec4 factor_out;
layout(binding = 13) uniform sampler2D stains;
void main() {
    float d = length(at);
    float angle = atan(at.y, at.x);
    float ragged = 0.16 * sin(angle * 3.0 + seed * 31.0) + 0.12 * sin(angle * 7.0 + seed * 77.0);
    float hole = smoothstep(0.24, 0.14, d + ragged * 0.25);
    float chipped = smoothstep(0.62, 0.42, d + ragged) * (1.0 - hole);
    float soot = smoothstep(1.0, 0.2, d);
    float grit = 0.75 + 0.5 * texture(stains, at * 0.2 + seed).g;
    vec3 factor = vec3(1.0 - 0.30 * soot);
    factor = mix(factor, vec3(1.45, 1.40, 1.30) * grit, chipped * 0.75);
    factor = mix(factor, vec3(0.05), hole);
    factor_out = vec4(factor, 1.0);
}
