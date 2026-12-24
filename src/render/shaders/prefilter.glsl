// Blurs the captured surroundings the way a rough surface does when it mirrors them.
in vec2 uv;
layout(location = 0) out vec4 light_out;
layout(binding = 0) uniform samplerCube source;
uniform int side;
uniform float roughness;

const float PI = 3.14159265;
vec3 cube_direction(int f, vec2 at) {
    vec2 p = at * 2.0 - 1.0;
    if (f == 0) return vec3(1.0, -p.y, -p.x);
    if (f == 1) return vec3(-1.0, -p.y, p.x);
    if (f == 2) return vec3(p.x, 1.0, p.y);
    if (f == 3) return vec3(p.x, -1.0, -p.y);
    if (f == 4) return vec3(p.x, -p.y, 1.0);
    return vec3(-p.x, -p.y, -1.0);
}
void main() {
    vec3 n = normalize(cube_direction(side, uv));
    if (roughness < 0.01) {
        light_out = vec4(textureLod(source, n, 0.0).rgb, 1.0);
        return;
    }
    vec3 x = normalize(abs(n.y) < 0.9 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0)));
    vec3 y = cross(n, x);
    float a = roughness * roughness;
    float size = float(textureSize(source, 0).x);
    vec4 sum = vec4(0.0);
    const int samples = 96;
    for (int i = 0; i < samples; ++i) {
        vec2 r = fract(0.5 + float(i) * vec2(0.7548776662, 0.5698402910));
        float angle = 2.0 * PI * r.x;
        float c2 = (1.0 - r.y) / (1.0 + (a * a - 1.0) * r.y);
        vec3 h = normalize(sqrt(1.0 - c2) * (cos(angle) * x + sin(angle) * y) + sqrt(c2) * n);
        vec3 l = 2.0 * dot(n, h) * h - n;
        float nl = dot(n, l);
        if (nl <= 0.0) continue;
        // Read a blurrier version where samples are far apart.
        float d = c2 * (a * a - 1.0) + 1.0;
        float chance = a * a / (PI * d * d) * 0.25;
        float level = 0.5 * log2(6.0 * size * size / (4.0 * PI * float(samples) * chance + 1e-4)) - 0.8;
        sum += vec4(min(textureLod(source, l, max(level, 0.0)).rgb, vec3(60.0)), 1.0) * nl;
    }
    light_out = vec4(sum.rgb / max(sum.a, 1e-4), 1.0);
}
