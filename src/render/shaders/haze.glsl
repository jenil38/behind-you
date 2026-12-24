// Light scattered by dust and mist between the eye and whatever it looks at. Drawn
// small and blurred, as mist has no fine detail. Needs frame.glsl and lighting.glsl.
in vec2 uv;
layout(location = 0) out vec4 haze_out;  // a: how much of what lies behind gets through
layout(location = 1) out float distance_out;
layout(binding = 0) uniform sampler2D depths;
layout(binding = 1) uniform sampler3D cloud_noise;
uniform vec2 share;
uniform vec3 forward;

void main() {
    vec4 far = from_clip * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 direction = normalize(far.xyz / far.w - eye.xyz);
    distance_out = distance_from(textureLod(depths, uv * share, 0.0).r);
    float depth = distance_out / max(dot(direction, forward), 0.05);
    float reach = min(depth, 46.0);

    const int steps = STEPS;
    float jitter = dither_now(gl_FragCoord.xy);
    float width = reach / float(steps);
    vec3 light = vec3(0.0);
    float through = 1.0;
    for (int i = 0; i < steps; ++i) {
        // Steps are shorter close to the eye.
        float a = (float(i) + jitter) / float(steps);
        float t = reach * a * (0.35 + 0.65 * a);
        width = reach * (0.35 + 1.30 * a) / float(steps);
        vec3 p = eye.xyz + direction * t;
        float wisps = texture(cloud_noise, p * vec3(0.045, 0.07, 0.045) + vec3(eye.w * 0.006, 0.0, eye.w * 0.004)).r;
        float density = haze.w * (0.45 + 1.25 * wisps) * exp(-max(p.y, 0.0) * 0.16);
        vec3 at = (p - volume_low.xyz) * volume_scale.xyz;
        vec4 steady = texture(volume_steady, at);
        vec3 here = (steady.rgb + sky_flash.rgb * steady.a * 0.3 + texture(volume_failing, at).rgb * volume_low.w) * haze.rgb;
#ifdef SUN
        if (sun_direction.w > 0.0) {
            vec3 q = (sun_matrix * vec4(p, 1.0)).xyz;
            float open = any(greaterThan(abs(q - 0.5), vec3(0.5))) ? 1.0 : texture(sun_shadow, q);
            float c = dot(direction, sun_direction.xyz);
            float phase = 0.35 / (4.0 * PI) + 0.65 * (1.0 - 0.49) / (4.0 * PI * pow(1.49 - 1.4 * c, 1.5));
            here += sun_color.rgb * open * phase;
        }
#endif
#ifdef SPOTS
        for (int k = 0; k < counts.x; ++k) {
            vec3 to = spots[k].position.xyz - p;
            float square = dot(to, to);
            vec3 l = to / sqrt(square);
            float strength = beam(-dot(l, spots[k].direction.xyz)) * spots[k].direction.w / (square + 0.6);
            // The own lamp would only fill the picture with fog.
            if (k == 0) strength *= 0.22 * smoothstep(0.4, 3.0, t);
            if (strength < 0.002) continue;
            vec4 q = spots[k].shadow_matrix * vec4(p, 1.0);
            float open = texture(spot_shadow, vec4(q.xy / q.w, float(k), q.z / q.w));
            float c = -dot(direction, l);
            float phase = 0.4 / (4.0 * PI) + 0.6 * (1.0 - 0.36) / (4.0 * PI * pow(1.36 + 1.2 * c, 1.5));
            here += vec3(1.0, 0.94, 0.82) * strength * open * phase * PI;
        }
#endif
        float stopped = 1.0 - exp(-density * width);
        light += through * stopped * here;
        through *= 1.0 - stopped;
    }
    if (depth > reach && depth < 4500.0) {
        // Beyond the level only the thinner air over the whole distance counts.
        vec3 air = texture(volume_steady, vec3(0.5, 1.0, 0.5)).rgb * haze.rgb;
#ifdef SUN
        float c = dot(direction, sun_direction.xyz);
        air += sun_color.rgb * (0.03 + 0.10 * pow(max(c, 0.0), 6.0));
#endif
        float stopped = 1.0 - exp(-(depth - reach) * haze.w * 0.20);
        light += through * stopped * air;
        through *= 1.0 - stopped;
    }
    if (depth >= 4500.0 && haze.w > 0.03) {
        // Real fog hides the sky too, most of all near the horizon.
        float stopped = 1.0 - exp(-haze.w * 9.0 / max(direction.y + 0.10, 0.06));
        light += through * stopped * texture(volume_steady, vec3(0.5, 1.0, 0.5)).rgb * haze.rgb * 0.8;
        through *= 1.0 - stopped;
    }
    haze_out = vec4(light, through);
}
