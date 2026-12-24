// Builds the picture up over several frames. Each frame looks through slightly
// different points of the pixels, and what earlier frames saw is moved along with the
// things in it and averaged in. That smooths edges and small shiny details far better
// than a single frame could, and fills in what was not drawn when a frame is made of
// fewer pixels than the screen has. Needs frame.glsl.
in vec2 uv;
layout(location = 0) out vec4 light_out;  // a: how many looks are in it
layout(binding = 0) uniform sampler2D light;
layout(binding = 1) uniform sampler2D depths;
layout(binding = 2) uniform sampler2D motion;  // of things that move by themselves; above 100: none
layout(binding = 3) uniform sampler2D fresh;   // how little the past says about a pixel
layout(binding = 4) uniform sampler2D past;
layout(binding = 5) uniform sampler2D past_depths;
uniform mat4 to_past;  // from a place in this picture to the same place in the last one
uniform vec2 jitter;   // of this frame, in its pixels
uniform vec2 drawn;    // the size of this frame
uniform vec2 drawn_before;
uniform bool known;    // whether there is a past

// One bright lamp must not count for more than everything around it.
vec3 squeeze(vec3 c) {
    c /= 1.0 + max(c.r, max(c.g, c.b));
    // Brightness and two colour differences: boxes around colours fit tighter this way.
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}
vec3 unsqueeze(vec3 y) {
    vec3 c = max(vec3(y.x + y.y - y.z, y.x + y.z, y.x - y.y - y.z), vec3(0.0));
    return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3);
}

// Reads between pixels without going soft: a smooth curve through four of them.
vec4 read_past(vec2 at) {
    vec2 size = vec2(textureSize(past, 0));
    vec2 p = at * size;
    vec2 middle = floor(p - 0.5) + 0.5;
    vec2 f = p - middle;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 p0 = (middle - 1.0) / size;
    vec2 p3 = (middle + 2.0) / size;
    vec2 p12 = (middle + w2 / w12) / size;
    vec4 sum = textureLod(past, vec2(p12.x, p0.y), 0.0) * w12.x * w0.y +
               textureLod(past, vec2(p0.x, p12.y), 0.0) * w0.x * w12.y +
               textureLod(past, vec2(p12.x, p12.y), 0.0) * w12.x * w12.y +
               textureLod(past, vec2(p3.x, p12.y), 0.0) * w3.x * w12.y +
               textureLod(past, vec2(p12.x, p3.y), 0.0) * w12.x * w3.y;
    float total = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / total, vec4(0.0));
}

void main() {
    ivec2 most = ivec2(drawn) - 1;
    vec2 at = uv * drawn + jitter;  // where this pixel is in the new frame
    ivec2 p = ivec2(floor(at));
    vec2 density = vec2(textureSize(past, 0)) / drawn;

    vec4 sum = vec4(0.0);
    vec3 mean = vec3(0.0);
    vec3 squares = vec3(0.0);
    vec3 low = vec3(1e9);
    vec3 high = vec3(-1e9);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = clamp(p + ivec2(x, y), ivec2(0), most);
            vec3 c = squeeze(texelFetch(light, q, 0).rgb);
            vec2 off = (vec2(p + ivec2(x, y)) + 0.5 - at) * density;
            float weight = exp(-2.3 * dot(off, off));
            sum += vec4(c, 1.0) * weight;
            mean += c;
            squares += c * c;
            low = min(low, c);
            high = max(high, c);
        }
    }
    vec3 now = sum.rgb / max(sum.a, 1e-4);
    float looks = sum.a;

    // An edge moves with whatever is in front.
    vec2 texel = 1.0 / vec2(textureSize(depths, 0));
    ivec2 corner_a = clamp(p, ivec2(1), most);
    ivec2 corner_b = clamp(p + 1, ivec2(1), most);
    vec4 a = textureGather(depths, vec2(corner_a) * texel);
    vec4 b = textureGather(depths, vec2(corner_b) * texel);
    vec2 least = min(min(vec2(a.x, b.x), vec2(a.y, b.y)), min(vec2(a.z, b.z), vec2(a.w, b.w)));
    bool first = least.x < least.y;
    float nearest = first ? least.x : least.y;
    vec4 four = first ? a : b;
    ivec2 front = (first ? corner_a : corner_b) - 1 +
                  (four.w == nearest ? ivec2(0, 0) : four.z == nearest ? ivec2(1, 0) : four.x == nearest ? ivec2(0, 1) : ivec2(1, 1));
    float expected = distance_from(nearest);  // how far away this was one frame ago
    vec2 moved = texelFetch(motion, front, 0).xy;
    if (moved.x > 100.0) {
        vec2 place = (vec2(front) + 0.5 - jitter) / drawn * 2.0 - 1.0;
        vec4 before = to_past * vec4(place, nearest * 2.0 - 1.0, 1.0);
        moved = (place - before.xy / before.w) * 0.5;
        expected *= before.w;
    }
    vec2 from = uv - moved;
    if (!known || any(lessThan(from, vec2(0.0))) || any(greaterThan(from, vec2(1.0)))) {
        light_out = vec4(unsqueeze(now), looks);
        return;
    }
    vec4 old = read_past(from);

    // What was seen before may be hidden or lit differently now. It has to stay
    // within the range of what surrounds the pixel in the new frame.
    mean /= 9.0;
    vec3 spread = sqrt(max(squares / 9.0 - mean * mean, vec3(0.0))) * 1.25;
    low = max(low, mean - spread);
    high = min(high, mean + spread);
    vec3 middle = 0.5 * (low + high);
    vec3 off = squeeze(old.rgb) - middle;
    vec3 over = abs(off) / max(0.5 * (high - low), vec3(1e-4));
    vec3 bent = middle + off / max(1.0, max(over.x, max(over.y, over.z)));

    float speed = length(moved * vec2(textureSize(past, 0)));
    float trust = min(old.a, mix(16.0, 7.0, clamp(speed / 12.0, 0.0, 1.0)));
    trust *= 1.0 - texelFetch(fresh, clamp(p, ivec2(0), most), 0).r;
    // Something nearer stood in front of it: then the past says nothing.
    vec4 was = textureGather(past_depths, clamp(from * drawn_before, vec2(1.0), drawn_before - 1.0) * texel);
    if (distance_from(max(max(was.x, was.y), max(was.z, was.w))) < expected * 0.9 - 0.05) trust = 0.0;
    vec3 c = mix(bent, now, looks / (looks + trust));
    light_out = vec4(unsqueeze(c), looks + trust);
}
