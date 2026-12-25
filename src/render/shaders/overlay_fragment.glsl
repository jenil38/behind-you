in vec2 local;
in vec4 color;
flat in vec4 shape;
flat in int kind;
layout(location = 0) out vec4 pixel;
layout(binding = 0) uniform sampler2D letters;

// Distance to a box with round corners, negative inside.
float box(vec2 p, vec2 half_size, float radius) {
    vec2 q = abs(p) - half_size + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}
void main() {
    float cover;
    if (kind == 0) {  // box: half size, radius, softness
        float soft = max(shape.w, 0.5);
        cover = 1.0 - smoothstep(-soft, soft, box(local, shape.xy, shape.z));
    } else if (kind == 1) {  // outline: half size, radius, thickness
        float d = box(local, shape.xy, shape.z);
        cover = clamp(0.5 - abs(d + shape.w * 0.5) + shape.w * 0.5, 0.0, 1.0);
    } else if (kind == 2) {  // arc: radius, half thickness, where it starts, its share of a circle
        cover = clamp(0.5 - abs(length(local) - shape.x) + shape.y, 0.0, 1.0);
        if (shape.w < 1.0) {
            float turn = fract(atan(local.x, -local.y) / 6.2831853 - shape.z);
            float past = turn > 0.5 + shape.w * 0.5 ? turn - 1.0 : turn;
            float pixels = 6.2831853 * length(local);
            cover *= clamp(past * pixels + 0.5, 0.0, 1.0) * clamp((shape.w - past) * pixels + 0.5, 0.0, 1.0);
        }
    } else if (kind == 4) {  // darkness: where the light stands, how far it reaches
        cover = smoothstep(0.12, 1.0, length(local - shape.xy) / shape.z);
    } else if (kind == 5) {  // film: half size, which picture it is, strength
        vec2 off = local / shape.xy;
        float corners = 0.70 * smoothstep(0.35, 2.0, dot(off, off)) * shape.w;
        float speck = fract(sin(dot(floor(gl_FragCoord.xy), vec2(12.9898, 78.233)) + shape.z * 7.13) * 43758.5453) - 0.5;
        float grain = abs(speck) * 0.13 * shape.w;
        // The grain lies over the dark corners; both as one layer.
        float both = 1.0 - (1.0 - corners) * (1.0 - grain);
        pixel = vec4(vec3(step(0.0, speck) * grain / max(both, 1e-4)), color.a * both);
        return;
    } else {
        cover = texture(letters, local).r;
    }
    pixel = vec4(color.rgb, color.a * cover);
}
