// How far this point has moved across the picture since the last frame.
in vec4 place_now;
in vec4 place_before;
layout(location = 0) out vec2 motion_out;
void main() { motion_out = (place_now.xy / place_now.w - place_before.xy / place_before.w) * 0.5; }
