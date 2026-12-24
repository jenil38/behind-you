// Smoke, sparks and drops: flat squares that turn towards the eye. Needs frame.glsl
// and lighting.glsl.
struct Particle {
    vec4 place;    // w: size
    vec4 stretch;  // w: opacity
    vec4 color;    // w: kind
};
layout(std430, binding = 4) readonly buffer Particles { Particle particles[]; };
uniform vec3 eye_right;
uniform vec3 eye_up;
out vec2 at;
out vec4 color;
flat out int kind;
flat out float seed;
void main() {
    Particle particle = particles[gl_InstanceID];
    at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    kind = int(particle.color.w);
    seed = fract(particle.place.w * 91.7 + float(gl_InstanceID) * 0.618);
    vec3 middle = particle.place.xyz;
    vec3 x = eye_right * particle.place.w;
    vec3 y = eye_up * particle.place.w;
    float drawn_out = length(particle.stretch.xyz);
    if (drawn_out > 0.001) {
        vec3 along = particle.stretch.xyz / drawn_out;
        x = normalize(cross(along, eye.xyz - middle)) * particle.place.w;
        y = along * (drawn_out * 0.5 + particle.place.w);
    }
    color = vec4(particle.color.rgb, particle.stretch.w);
    if (kind == 0 || kind == 2) {  // these only show the light that falls on them
        Air air = air_at(middle);
        color.rgb *= air.color * (kind == 2 ? 2.5 : 1.0);
        if (sun_direction.w > 0.0) color.rgb += particle.color.rgb * sun_color.rgb * 0.06;
    }
    gl_Position = view_projection * vec4(middle + x * at.x + y * at.y, 1.0);
}
