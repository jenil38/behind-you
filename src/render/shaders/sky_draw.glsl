// The sky behind everything. Needs frame.glsl.
in vec2 uv;
layout(location = 0) out vec4 light_out;
layout(binding = 0) uniform samplerCube sky;
uniform float flash;
uniform vec3 lightning;
void main() {
    vec4 far = from_clip * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 d = normalize(far.xyz / far.w - eye.xyz);
    vec4 c = texture(sky, d);
    if (sun_direction.w > 0.0 && flash <= 0.0) {
        float off = acos(clamp(dot(d, sun_direction.xyz), -1.0, 1.0));
        c.rgb += sun_color.rgb * (9.0 * smoothstep(0.013, 0.010, off) + 0.10 * exp(-off * 28.0));
    }
    if (flash > 0.0) {
        float near_bolt = pow(max(0.0, dot(d, normalize(lightning * vec3(1.0, 0.6, 1.0)))), 5.0);
        c.rgb += vec3(0.62, 0.72, 1.0) * flash * c.a * (0.10 + 1.6 * near_bolt);
    }
    light_out = vec4(c.rgb, 1.0);
}
