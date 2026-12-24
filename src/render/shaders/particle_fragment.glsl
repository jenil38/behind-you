in vec2 at;
in vec4 color;
flat in int kind;
flat in float seed;
layout(location = 0) out vec4 light_out;
layout(location = 1) out vec4 fresh_out;  // earlier frames know nothing about these
layout(binding = 13) uniform sampler2D stains;
void main() {
    float d = length(at);
    if (kind == 0) {
        float lumps = texture(stains, at * 0.10 + seed * 7.3).b;
        float shape = smoothstep(1.0, 0.1, d + 0.9 * (lumps - 0.35));
        light_out = vec4(color.rgb, color.a * shape);
    } else if (kind == 3) {
        // Muzzle flash: a white core with ragged tongues of fire.
        float angle = atan(at.y, at.x) + seed * 6.28;
        float tongues = 0.85 * pow(abs(sin(angle * 2.5 + seed * 9.0)), 5.0) + 0.55 * pow(abs(sin(angle * 1.5 + seed * 23.0)), 9.0);
        float reach = 0.15 + 0.75 * tongues * (0.65 + 0.35 * sin(angle + seed * 50.0));
        float ragged = texture(stains, at * 0.22 + seed * 3.7).b;
        float fire = smoothstep(reach, reach * 0.10, d + 0.22 * (ragged - 0.4));
        float core = exp(-d * d * 55.0);
        light_out = vec4((color.rgb * vec3(1.0, 0.72, 0.45) * fire * 0.7 + color.rgb * core * 1.8) * color.a, 0.0);
    } else {
        float shape = exp(-at.x * at.x * 4.0) * smoothstep(1.0, 0.55, abs(at.y));
        light_out = kind == 1 ? vec4(color.rgb * shape * color.a, 0.0) : vec4(color.rgb, color.a * shape);
    }
    light_out.rgb = kind == 0 || kind == 2 ? light_out.rgb * light_out.a : light_out.rgb;
    float seen = kind == 0 ? light_out.a * 0.5 : clamp(max(light_out.a, max(light_out.r, light_out.b)) * 1.5, 0.0, 1.0);
    fresh_out = vec4(seen);
}
