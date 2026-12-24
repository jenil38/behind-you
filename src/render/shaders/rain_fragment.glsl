in vec2 at;
in vec4 color;
layout(location = 0) out vec4 light_out;
layout(location = 1) out vec4 fresh_out;
void main() {
    float shape = (1.0 - at.x * at.x) * (1.0 - at.y * at.y);
    light_out = vec4(color.rgb * color.a * shape, color.a * shape * 0.5);
    fresh_out = vec4(clamp(color.a * shape * 8.0, 0.0, 0.9));
}
