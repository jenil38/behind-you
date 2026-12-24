// The sky, drawn once per level onto the six sides of a cube.
in vec2 uv;
layout(location = 0) out vec4 sky_out;  // a: how much it lights up with lightning
layout(binding = 0) uniform sampler3D cloud_noise;
uniform int side;
uniform int stormy;
uniform vec3 sun;

const float PI = 3.14159265;
const float ground_radius = 6360e3;

vec3 cube_direction(int f, vec2 at) {
    vec2 p = at * 2.0 - 1.0;
    if (f == 0) return vec3(1.0, -p.y, -p.x);
    if (f == 1) return vec3(-1.0, -p.y, p.x);
    if (f == 2) return vec3(p.x, 1.0, p.y);
    if (f == 3) return vec3(p.x, -1.0, -p.y);
    if (f == 4) return vec3(p.x, -p.y, 1.0);
    return vec3(-p.x, -p.y, -1.0);
}

// Distance to a shell at this height, for an eye on the ground.
float to_height(vec3 d, float height) {
    float b = ground_radius * d.y;
    return -b + sqrt(b * b + 2.0 * ground_radius * height + height * height);
}
float altitude(vec3 p) { return length(p + vec3(0.0, ground_radius, 0.0)) - ground_radius; }

// Air molecules scatter blue, dust scatters forward, ozone takes out orange.
const vec3 blue = vec3(5.802, 13.558, 33.1) * 1e-6;
const float dust = 7.5e-6;
const vec3 ozone = vec3(0.650, 1.881, 0.085) * 1e-6;
vec3 air_density(float h) {
    return vec3(exp(-h / 8000.0), exp(-h / 1200.0), max(0.0, 1.0 - abs(h - 25000.0) / 15000.0));
}
vec3 dimmed(vec3 amount) { return exp(-(blue * amount.x + vec3(dust * 1.1) * amount.y + ozone * amount.z)); }

// The light of a low sun after its long way through hazy air.
vec3 sunlight_at(vec3 p) {
    vec3 sum = vec3(0.0);
    float step_length = to_height(normalize(sun + vec3(0.0, altitude(p) / 3e5, 0.0)), 60e3) / 10.0;
    for (int i = 0; i < 10; ++i) {
        sum += air_density(altitude(p + sun * (float(i) + 0.5) * step_length)) * step_length;
    }
    return dimmed(sum * vec3(4.2, 2.6, 2.4));
}

// Each layer of noise is turned another way, or its grid would show as rows.
const mat3 turn_a = mat3(0.80, 0.36, -0.48, -0.60, 0.48, -0.64, 0.0, 0.80, 0.60);
const mat3 turn_b = mat3(0.36, 0.48, -0.80, -0.80, 0.60, 0.0, 0.48, 0.64, 0.60);

// With the sun high up the weather is fair: small white clouds in a blue sky.
float fair() { return smoothstep(0.42, 0.70, sun.y); }

// Broken banks of cloud: how much of the sky they fill varies from place to place.
float cloud_at(vec3 p, float low, float high, bool close) {
    float h = (altitude(p) - low) / (high - low);
    if (h < 0.0 || h > 1.0) return 0.0;
    float bank = texture(cloud_noise, turn_b * vec3(p.x, p.y * 0.6, p.z) / 46000.0 + vec3(0.42, 0.21, 0.66)).r;
    float cover = clamp(0.10 + 1.55 * (bank - 0.30 - 0.05 * fair()), 0.0, 0.80 - 0.20 * fair());
    cover *= smoothstep(0.24, 0.44, cover);  // whole banks, and no crumbs between them
    if (cover <= 0.0) return 0.0;
    vec3 q = p * vec3(1.0, 1.35, 1.0);
    float shape = texture(cloud_noise, turn_a * q / 9000.0 + vec3(0.13, 0.0, 0.41)).r * 0.64 +
                  texture(cloud_noise, turn_b * q / 3400.0 + vec3(0.33, 0.6, 0.71)).r * 0.36;
    // Flat bases and domed tops.
    float profile = smoothstep(0.0, 0.08, h) * smoothstep(1.0, 0.20, h + 0.35 * (0.8 - shape));
    float d = shape - (1.0 - cover) * 0.90 - 0.50 * (1.0 - profile);
    if (d <= 0.0) return 0.0;
    float detail = texture(cloud_noise, turn_b * p / 1300.0 + shape * 0.3).r;
    if (close) {
        detail = detail * 0.52 + 0.30 * texture(cloud_noise, turn_a * p / 470.0).r +
                 0.18 * texture(cloud_noise, turn_b * p / 170.0).r;
    }
    // Wisps are eaten away at the edges, not in the middle.
    d -= 0.42 * (1.0 - detail) * (1.0 - smoothstep(0.0, 0.45, d));
    return clamp(d * 5.0, 0.0, 1.0) * 0.018;
}

vec3 sunset(vec3 d) {
    vec3 view = d;
    if (d.y < 0.003) {  // below the horizon, go on with what is just above it
        view = normalize(vec3(normalize(d.xz + 1e-4) , 0.003).xzy);
    }
    float cosine = dot(view, sun);
    float phase_air = 3.0 / (16.0 * PI) * (1.0 + cosine * cosine);
    const float g = 0.78;
    float phase_dust = (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * cosine, 1.5));

    const vec3 sun_power = vec3(26.0);
    vec3 passed = vec3(0.0);
    vec3 light = vec3(0.0);
    float far = to_height(view, 60e3);
    float previous = 0.0;
    for (int i = 0; i < 28; ++i) {
        float t = far * pow((float(i) + 1.0) / 28.0, 2.2);
        float middle = (t + previous) * 0.5;
        float width = t - previous;
        previous = t;
        vec3 p = view * middle;
        vec3 density = air_density(altitude(p));
        passed += density * width * 0.5;
        vec3 sunny = sunlight_at(p);
        // What has bounced several times fills in the shadows of the air itself.
        vec3 often = vec3(0.045, 0.060, 0.090) * mix(vec3(0.6, 0.45, 0.45), vec3(1.0), smoothstep(0.0, 9000.0, altitude(p)));
        light += dimmed(passed) * width * (blue * density.x * (sunny * phase_air + often / (4.0 * PI) * 3.0) +
                                           dust * density.y * (sunny * phase_dust + often / (4.0 * PI)));
        passed += density * width * 0.5;
    }
    light *= sun_power;

    // Thin ice clouds far above, combed out by the wind.
    if (view.y > 0.02) {
        vec2 q = view.xz * to_height(view, 9000.0) / 60000.0;
        q = vec2(0.82 * q.x + 0.57 * q.y, -0.57 * q.x + 0.82 * q.y);
        q.y += 0.10 * texture(cloud_noise, vec3(q * 0.8, 0.31)).r;
        float mask = texture(cloud_noise, vec3(q * 1.1 + 0.2, 0.62)).r;
        float hair = 0.0;
        float weight = 0.5;
        vec2 w = vec2(q.x * 1.3, q.y * 5.5);
        for (int i = 0; i < 4; ++i) {
            hair += weight * texture(cloud_noise, vec3(w, 0.17 + 0.23 * float(i))).r;
            w = w * vec2(2.1, 2.3) + 0.37;
            weight *= 0.5;
        }
        float veil = smoothstep(0.30, 0.95, hair * 0.75 + mask * 0.55) * smoothstep(0.03, 0.22, view.y) * (1.0 - 0.75 * fair());
        light = mix(light, light * 0.75 + sunlight_at(view * 9000.0) * sun_power * (0.050 + 0.10 * pow(max(cosine, 0.0), 10.0)), veil * 0.62);
    }
    // Clouds, marched through step by step.
    const float low = 1700.0;
    const float high = 3300.0;
    if (view.y > 0.004) {
        float from = to_height(view, low);
        float to = min(to_height(view, high), from + 26000.0);
        const int steps = 96;
        float width = (to - from) / float(steps);
        float clear = 1.0;
        vec3 glow = vec3(0.0);
        float start = fract(52.98 * fract(dot(gl_FragCoord.xy, vec2(0.0671, 0.00584))));
        float glint = 0.40 * min(phase_dust, 1.6) + 0.115 + 0.10 * fair();
        vec3 sunny = sunlight_at(view * (from + to) * 0.5) * sun_power;
        vec3 fill = vec3(0.165, 0.195, 0.285) * (1.0 + 4.0 * fair());
        for (int i = 0; i < steps && clear > 0.01; ++i) {
            vec3 p = view * (from + (float(i) + start) * width);
            float density = cloud_at(p, low, high, true);
            if (density <= 0.0) continue;
            float shadow = 0.0;
            float reach = 60.0;
            for (int k = 0; k < 6; ++k) {
                shadow += cloud_at(p + sun * reach, low, high, false) * reach * 0.9;
                reach *= 1.75;
            }
            float h = clamp((altitude(p) - low) / (high - low), 0.0, 1.0);
            // Light that bounces about inside comes out softer; thin edges glow, but the
            // side towards the sun is darker in its folds.
            float lit = 0.80 * exp(-shadow) + 0.30 * exp(-shadow * 0.25) + 0.10 * exp(-shadow * 0.06);
            lit *= 1.0 - 0.45 * exp(-density * 260.0);
            vec3 here = sunny * lit * glint + fill * (0.30 + 0.70 * h);
            float stopped = 1.0 - exp(-density * width);
            glow += clear * stopped * here;
            clear *= 1.0 - stopped;
        }
        // Distant clouds fade into the haze.
        float distant = exp(-from / 34000.0);
        light = mix(light, light * clear + glow, distant);
    }
    return light;
}

// Day, under heavy rain clouds that tear open towards the horizon.
vec4 storm(vec3 d) {
    float up = max(d.y, 0.0);
    vec2 q = d.xz / (up + 0.10);
    vec2 bend = vec2(texture(cloud_noise, vec3(q * 0.05, 0.2)).r, texture(cloud_noise, vec3(q * 0.05, 0.8)).r);
    vec2 w = q * 0.055 + 0.10 * bend;
    float big = texture(cloud_noise, vec3(w, 0.10)).r;
    float mid = texture(cloud_noise, vec3(w * 2.7 + 0.3, 0.45)).r;
    float fine = texture(cloud_noise, vec3(w * 7.0 + 0.1, 0.75)).r;
    float bellies = clamp(big * 0.62 + mid * 0.28 + fine * 0.10, 0.0, 1.0);
    float shape = smoothstep(0.30, 0.85, bellies);
    float toward = 0.5 + 0.5 * dot(normalize(d.xz + 1e-4), normalize(vec2(-0.6, -0.8)));
    vec3 light = mix(vec3(0.150, 0.185, 0.240), vec3(0.460, 0.500, 0.550), shape);
    // Under the edge of the front the sky is clear and bright.
    light = mix(light, vec3(0.95, 0.80, 0.58), exp(-up * 9.0) * (0.25 + 0.70 * toward));
    return vec4(light, (0.15 + 0.85 * shape) * smoothstep(-0.02, 0.10, d.y));
}

void main() {
    vec3 d = normalize(cube_direction(side, uv));
    if (stormy == 1) {
        sky_out = storm(d);
    } else {
        // Below the horizon there is only haze.
        sky_out = vec4(sunset(d) * mix(1.0, 0.35, smoothstep(0.0, -0.4, d.y)), 0.0);
    }
}
