// What stays the same for a whole frame. Matches FrameData in frame_data.hpp.
struct Spot {
    vec4 position;   // w: reach in metres
    vec4 direction;  // w: power
    mat4 shadow_matrix;
};
layout(std140, binding = 0) uniform Frame {
    mat4 view_projection;
    mat4 from_clip;        // the way back, to world space
    mat4 sun_matrix;       // from the world to the sun's shadow map
    mat4 mirror_matrix;    // from the world to the mirror image, which may be a frame old
    vec4 eye;              // w: seconds
    vec4 sun_direction;    // towards it; w: 1 if it shines
    vec4 sun_color;
    vec4 sky_flash;        // light added to the whole sky by lightning
    vec4 volume_low;       // w: power of the lamps that can fail
    vec4 volume_scale;     // 1 / size; w: 1 if indoors
    vec4 haze;             // colour; w: density per metre
    vec4 ground;           // wetness, height of the water, rain, average light at the mirror point
    vec4 mirror_point;     // w: the share of the mirror image that is in use
    vec4 room_low;
    vec4 room_high;
    vec4 target;           // size of the image being drawn, and 1 / size
    ivec4 counts;          // spots, feet, ripples; number of the frame
    Spot spots[4];
    vec4 feet[16];         // w: radius
    vec4 ripples[16];      // x, z, age, strength
};

const float PI = 3.14159265;

// A pattern without clumps for each pixel, from 0 to 1.
float dither(vec2 pixel) { return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))); }
// The same, but different in every frame, so that it averages out.
float dither_now(vec2 pixel) { return dither(pixel + 5.588238 * float(counts.w)); }
// Metres, from what the depth buffer holds. The number is near_plane in
// world_renderer.cpp.
float distance_from(float depth) { return 0.05 / max(1.0 - depth, 1e-5); }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
