// The last step: glow around lights, then from real light to what a screen can show.
// Needs frame.glsl.
in vec2 uv;
layout(location = 0) out vec4 pixel_out;
layout(binding = 0) uniform sampler2D light;
layout(binding = 3) uniform sampler2D glow;
uniform float exposure;
uniform float hurt;
uniform float dread;
uniform float gray;
uniform float fade;
uniform float night;
uniform float sharpness;

vec3 read(vec2 offset) { return textureLod(light, uv + offset / vec2(textureSize(light, 0)), 0.0).rgb; }

// How film answers to light: soft in the brightest parts, which also lose colour.
vec3 film(vec3 c) {
    const mat3 mix_in = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                             0.0784335999999992, 0.878468636469772, 0.0784336,
                             0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 mix_out = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                              -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                              -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    c = mix_in * c;
    c = clamp((log2(max(c, vec3(1e-10))) + 12.47393) / (4.026069 + 12.47393), 0.0, 1.0);
    vec3 x2 = c * c;
    vec3 x4 = x2 * x2;
    c = 15.5 * x4 * x2 - 40.14 * x4 * c + 31.96 * x4 - 6.868 * x2 * c + 0.4298 * x2 + 0.1191 * c - 0.00232;
    // A little more contrast and colour than the neutral curve.
    float l = luminance(c);
    c = pow(max(c, vec3(0.0)), vec3(1.16));
    c = l + (c - l) * 1.18;
    return clamp(mix_out * c, 0.0, 1.0);
}

void main() {
    vec3 c = read(vec2(0));
    vec3 blur = 0.25 * (read(vec2(1, 0)) + read(vec2(-1, 0)) + read(vec2(0, 1)) + read(vec2(0, -1)));
    vec3 detail = (c - blur) / (1.0 + c + blur);
    c = max(c + detail * sharpness * (1.0 + c), vec3(0.0));
    c = mix(c, textureLod(glow, uv, 0.0).rgb, 0.075);

    vec2 centered = uv * 2.0 - 1.0;
    float rim = dot(centered, centered);
    c *= mix(1.0, 0.82, smoothstep(0.5, 2.0, rim));
    c *= 1.0 - dread * 0.50 * smoothstep(0.15, 1.5, rim);
    c = mix(c, vec3(luminance(c)) * vec3(0.95, 0.98, 1.05), gray);
    c = mix(c, vec3(luminance(c)) * vec3(1.5, 0.10, 0.06) + vec3(0.010, 0.0, 0.0), hurt * smoothstep(0.1, 1.6, rim));

    // The sun becomes the moon: little light, and hardly any colour but blue.
    c = mix(c, mix(vec3(luminance(c)), c, 0.12) * vec3(0.19, 0.30, 0.42), night);
    c *= 1.0 - night * 0.55 * smoothstep(0.3, 1.7, rim);

    c = film(c * exposure * fade);
    c = mix(c, pow(c, vec3(1.62, 1.36, 1.12)) * 1.12, night);
    // Fine grain also hides the steps between dark shades.
    float grain = dither(gl_FragCoord.xy + 5.588 * mod(floor(eye.w * 24.0), 64.0)) - 0.5;
    c += grain * (0.016 + 0.018 * (1.0 - smoothstep(0.0, 0.4, luminance(c)))) * fade;
    pixel_out = vec4(c, 1.0);
}
