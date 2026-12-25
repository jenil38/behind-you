#include "client/sound_bank.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <random>
#include <thread>

namespace client {
namespace {

using Wave = std::vector<float>;
constexpr float rate = static_cast<float>(audio::sample_rate);
constexpr float tau = 6.2831853f;

std::size_t samples(float seconds) { return static_cast<std::size_t>(seconds * rate); }
float mix(float a, float b, float t) { return a + (b - a) * t; }
// From 0 to 1 and back within `attack` and with half-life-like `decay` seconds.
float strike(float t, float attack, float decay) { return t < 0 ? 0.0f : t < attack ? t / attack : std::exp(-(t - attack) / decay); }

// Runs out softly at the end of its time, so that nothing clicks.
float ending(float t, float length) { return std::min(1.0f, (length - t) / (0.25f * length)); }

// A filter that can change its frequency while it runs, and gives three results.
struct Filter {
    float low = 0.0f, band = 0.0f, high = 0.0f;
    void run(float in, float frequency, float sharpness) {
        const float g = std::tan(3.14159265f * std::min(frequency, 0.45f * rate) / rate);
        const float k = 1.0f / sharpness;
        const float v3 = in - b_;
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v1 = a1 * a_ + g * a1 * v3;
        const float v2 = b_ + g * v1;
        a_ = 2.0f * v1 - a_;
        b_ = 2.0f * v2 - b_;
        low = v2;
        band = v1 * k;
        high = in - k * v1 - v2;
    }

private:
    float a_ = 0.0f, b_ = 0.0f;
};

class Maker {
public:
    explicit Maker(unsigned seed) : random_(seed) {}

    float between(float low, float high) { return std::uniform_real_distribution<float>(low, high)(random_); }
    float hiss() { return between(-1.0f, 1.0f); }

    // Noise through a filter that moves from one frequency to another.
    enum class Pass { low, band, high };
    void noise(Wave& out, float at, float length, Pass pass, float from, float to, float sharpness, float attack, float decay, float loud) {
        Filter filter;
        const std::size_t first = samples(at);
        for (std::size_t i = 0; i < samples(length) && first + i < out.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            filter.run(hiss(), from * std::pow(to / from, t / length), sharpness);
            out[first + i] += loud * strike(t, attack, decay) * ending(t, length) * (pass == Pass::low ? filter.low : pass == Pass::band ? filter.band : filter.high);
        }
    }
    // A tone that slides from one pitch to another.
    void tone(Wave& out, float at, float length, float from, float to, float attack, float decay, float loud) {
        const std::size_t first = samples(at);
        float phase = 0.0f;
        for (std::size_t i = 0; i < samples(length) && first + i < out.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            phase += from * std::pow(to / from, t / length) / rate;
            out[first + i] += loud * strike(t, attack, decay) * ending(t, length) * std::sin(tau * phase);
        }
    }
    // Something hard that rings when hit: a few tones that die away.
    void ring(Wave& out, float at, std::initializer_list<float> pitches, float decay, float loud) {
        float softer = 1.0f;
        for (const float pitch : pitches) {
            const float p = pitch * between(0.985f, 1.015f);
            tone(out, at, decay * 7 * softer, p, p, 0.0004f, decay * softer, loud * softer);
            softer *= 0.72f;
        }
    }
    // Many tiny grains: gravel, sparks, drops.
    void grains(Wave& out, float at, float length, int count, float low, float high, float decay, float loud) {
        for (int i = 0; i < count; ++i) {
            const float when = std::pow(between(0, 1), 1.6f) * length;
            const float pitch = low * std::pow(high / low, between(0, 1));
            noise(out, at + when, decay * 8, Pass::band, pitch, pitch * 0.8f, 3.0f, 0.0004f, decay * between(0.5f, 1.5f), loud * between(0.2f, 1.0f) * (1 - 0.6f * when / length));
        }
    }
    // Air trapped by falling water: a note that rises as it dies.
    void bubble(Wave& out, float at, float pitch, float loud) {
        tone(out, at, 0.09f, pitch, pitch * between(1.3f, 2.1f), 0.001f, 14.0f / pitch + 0.006f, loud);
    }

    struct Throat {
        float seconds = 1.0f;
        float pitch_from = 100.0f, pitch_top = 120.0f, pitch_to = 80.0f;
        float rough = 0.3f;   // how unsteady the voice is
        float breath = 0.3f;  // share of air
        std::array<float, 3> mouth_from{500, 1500, 2500};
        std::array<float, 3> mouth_to{500, 1500, 2500};
        float attack = 0.06f;
        float release = 0.25f;
        float drive = 2.0f;
    };
    // A voice: a buzz from the throat, shaped by the mouth.
    Wave voice(const Throat& v) {
        Wave out(samples(v.seconds));
        std::array<Filter, 3> mouth;
        Filter air;
        float phase = 0.0f;
        float flutter = 0.0f;
        float gurgle = 0.0f;
        float strength = 1.0f;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            const float s = t / v.seconds;
            const float pitch = s < 0.35f ? mix(v.pitch_from, v.pitch_top, std::sin(s / 0.35f * 1.5708f)) : mix(v.pitch_top, v.pitch_to, std::pow((s - 0.35f) / 0.65f, 1.3f));
            flutter += (hiss() - flutter) * 0.004f;
            gurgle += (hiss() - gurgle) * 0.012f;
            phase += pitch * (1.0f + v.rough * flutter * 9.0f) / rate;
            if (phase >= 1.0f) {
                phase -= 1.0f;
                strength = between(1.0f - v.rough, 1.0f);  // every pulse is a little different
            }
            const float pulse = (std::pow(1.0f - phase, 3.0f) - 0.25f) * 1.6f * strength;
            air.run(hiss(), 2600, 0.7f);
            const float source = (pulse * (1 - v.breath) + air.band * v.breath * (0.6f + 0.8f * (1.0f - phase))) * (1.0f + v.rough * gurgle * 14.0f);
            float sum = 0.0f;
            constexpr std::array<float, 3> loud{1.0f, 0.75f, 0.45f};
            for (std::size_t f = 0; f < 3; ++f) {
                mouth[f].run(source, mix(v.mouth_from[f], v.mouth_to[f], s), 5.0f + 1.5f * static_cast<float>(f));
                sum += mouth[f].band * loud[f];
            }
            const float open = std::min(t / v.attack, 1.0f) * std::min((v.seconds - t) / v.release, 1.0f);
            out[i] = std::tanh((sum + 0.16f * source) * v.drive) * open;
        }
        return out;
    }

private:
    std::mt19937 random_;
};
using Pass = Maker::Pass;

void add(Wave& out, const Wave& in, float at, float loud) {
    const std::size_t first = samples(at);
    out.resize(std::max(out.size(), first + in.size()));
    for (std::size_t i = 0; i < in.size(); ++i) {
        out[first + i] += in[i] * loud;
    }
}
void press(Wave& w, float amount) {
    for (float& v : w) v = std::tanh(v * amount);
}
// Small speakers cannot play deep notes. Bent a little, a deep note gets overtones, and
// from those the ear makes up the note itself.
void deepen(Wave& w, float amount) {
    float most = 1e-6f;
    for (const float v : w) most = std::max(most, std::abs(v));
    for (float& v : w) {
        const float x = v / most;
        v = 0.55f * x + 0.45f * (std::tanh(amount * (x + 0.18f)) - std::tanh(amount * 0.18f));
    }
}
void pass(Wave& w, float low_cut, float high_cut) {
    Filter a;
    Filter b;
    for (float& v : w) {
        a.run(v, low_cut, 0.7f);
        b.run(a.high, high_cut, 0.7f);
        v = b.low;
    }
}
// Loudest sample at `peak`, and no click at either end.
audio::Clip finish(Wave w, float peak, float reach) {
    float most = 1e-6f;
    for (const float v : w) most = std::max(most, std::abs(v));
    const std::size_t soft = std::min<std::size_t>(w.size() / 4, 480);
    for (std::size_t i = 0; i < w.size(); ++i) {
        w[i] *= peak / most * std::min(1.0f, static_cast<float>(w.size() - 1 - i) / static_cast<float>(soft));
    }
    return {std::move(w), {}, reach};
}

// ---- Guns ----

Wave gunshot(Maker& m, bool own) {
    Wave w(samples(own ? 1.1f : 0.9f));
    m.noise(w, 0, 0.05f, Pass::high, 1800, 900, 0.7f, 0.0002f, 0.006f, 1.5f);               // the crack
    m.noise(w, 0, 0.35f, Pass::low, m.between(4200, 5200), 260, 0.8f, 0.0006f, 0.045f, 2.2f);  // the blast
    m.tone(w, 0, 0.30f, m.between(165, 185), 42, 0.0008f, 0.060f, 1.3f);                       // felt in the chest
    m.noise(w, 0.02f, 0.8f, Pass::low, 1500, 220, 0.7f, 0.02f, 0.17f, 0.34f);                  // rolling away
    press(w, 2.4f);
    if (own) {  // the bolt, close to the ear
        m.ring(w, 0.030f, {2150, 3370, 5230}, 0.009f, 0.20f);
        m.noise(w, 0.030f, 0.05f, Pass::band, 3800, 3000, 1.5f, 0.0005f, 0.008f, 0.35f);
        m.ring(w, 0.062f, {1480, 2890, 4400}, 0.010f, 0.16f);
    }
    return w;
}
Wave metal_click(Maker& m, float pitch, float loud) {
    Wave w(samples(0.16f));
    m.noise(w, 0, 0.03f, Pass::band, 3600 * pitch, 2500 * pitch, 1.4f, 0.0003f, 0.005f, 0.9f * loud);
    m.ring(w, 0, {1650 * pitch, 2710 * pitch, 4320 * pitch}, 0.011f, 0.30f * loud);
    m.tone(w, 0, 0.05f, 230, 130, 0.0006f, 0.012f, 0.5f * loud);
    return w;
}

// ---- Feet ----

Wave step(Maker& m) {
    Wave w(samples(0.26f));
    const float toe = m.between(0.055f, 0.080f);
    m.noise(w, 0, 0.10f, Pass::low, m.between(420, 560), 130, 0.9f, 0.002f, 0.016f, 1.6f);
    m.tone(w, 0, 0.08f, m.between(95, 120), 55, 0.002f, 0.018f, 0.5f);
    m.grains(w, 0.002f, 0.05f, 9, 1800, 6500, 0.0030f, 0.50f);
    m.noise(w, toe, 0.08f, Pass::band, m.between(900, 1300), 600, 0.8f, 0.004f, 0.014f, 0.55f);
    m.grains(w, toe, 0.07f, 12, 2200, 7500, 0.0026f, 0.34f);
    return w;
}
Wave water_step(Maker& m) {
    Wave w(samples(0.60f));
    m.noise(w, 0, 0.30f, Pass::band, m.between(700, 950), 2300, 0.6f, 0.012f, 0.060f, 1.2f);
    m.noise(w, 0.05f, 0.35f, Pass::high, 2600, 4200, 0.7f, 0.03f, 0.075f, 0.30f);
    m.tone(w, 0, 0.12f, 120, 70, 0.004f, 0.030f, 0.5f);
    for (int i = 0; i < 14; ++i) m.bubble(w, m.between(0.03f, 0.40f), m.between(380, 1500), m.between(0.04f, 0.22f));
    return w;
}
Wave heavy_step(Maker& m) {
    Wave w(samples(0.9f));
    m.tone(w, 0, 0.5f, 88, 30, 0.003f, 0.12f, 1.6f);
    m.noise(w, 0, 0.35f, Pass::low, 700, 90, 0.9f, 0.002f, 0.050f, 1.8f);
    m.grains(w, 0.02f, 0.35f, 34, 500, 3600, 0.006f, 0.34f);
    m.ring(w, 0.01f, {212, 347, 561}, 0.10f, 0.12f);
    deepen(w, 4.0f);
    return w;
}

// ---- Hits ----

Wave impact(Maker& m) {
    Wave w(samples(0.45f));
    m.noise(w, 0, 0.08f, Pass::high, 2200, 1500, 0.7f, 0.0002f, 0.007f, 1.2f);
    m.noise(w, 0, 0.16f, Pass::low, 2400, 300, 0.8f, 0.0005f, 0.022f, 1.3f);
    m.grains(w, 0.02f, 0.30f, 24, 1500, 7000, 0.004f, 0.30f);
    if (m.between(0, 1) < 0.6f) m.tone(w, 0.004f, 0.32f, m.between(2600, 3600), m.between(1100, 1700), 0.002f, 0.07f, 0.12f);  // it whines off
    return w;
}
Wave wound(Maker& m) {
    Wave w(samples(0.5f));
    m.noise(w, 0, 0.12f, Pass::low, 1500, 240, 1.2f, 0.0008f, 0.022f, 1.5f);
    m.tone(w, 0, 0.10f, 170, 70, 0.001f, 0.022f, 0.8f);
    for (int i = 0; i < 8; ++i) m.bubble(w, m.between(0.01f, 0.14f), m.between(260, 800), m.between(0.08f, 0.25f));
    Maker::Throat yelp{.seconds = 0.30f, .pitch_from = 190, .pitch_top = m.between(250, 330), .pitch_to = 120, .rough = 0.7f, .breath = 0.45f,
                       .mouth_from = {620, 1350, 2700}, .mouth_to = {420, 1000, 2300}, .attack = 0.015f, .release = 0.16f};
    add(w, m.voice(yelp), 0.03f, 0.35f);
    return w;
}
Wave struck(Maker& m) {
    Wave w(samples(0.7f));
    m.tone(w, 0, 0.4f, 130, 36, 0.0008f, 0.09f, 1.5f);
    m.noise(w, 0, 0.2f, Pass::low, 1700, 180, 0.9f, 0.0006f, 0.035f, 1.6f);
    for (int i = 0; i < 3; ++i) m.noise(w, 0.012f * static_cast<float>(i), 0.14f, Pass::band, 3300, 1500, 1.0f, 0.004f, 0.022f, 0.6f);  // claws through cloth
    deepen(w, 4.0f);
    Maker::Throat grunt{.seconds = 0.26f, .pitch_from = 165, .pitch_top = 180, .pitch_to = 105, .rough = 0.35f, .breath = 0.35f,
                        .mouth_from = {640, 1150, 2500}, .mouth_to = {480, 950, 2400}, .attack = 0.012f, .release = 0.15f, .drive = 1.6f};
    add(w, m.voice(grunt), 0.05f, 0.40f);
    return w;
}

// ---- Voices ----

Wave hey(Maker& m) {
    Wave w(samples(0.40f));
    m.noise(w, 0, 0.09f, Pass::band, 1600, 2200, 0.8f, 0.03f, 0.05f, 0.45f);
    const float high = m.between(0.94f, 1.10f);
    Maker::Throat word{.seconds = 0.34f, .pitch_from = 200 * high, .pitch_top = 285 * high, .pitch_to = 190 * high, .rough = 0.10f, .breath = 0.12f,
                      .mouth_from = {620, 1750, 2550}, .mouth_to = {340, 2150, 2900}, .attack = 0.035f, .release = 0.11f, .drive = 2.6f};
    add(w, m.voice(word), 0.045f, 1.0f);
    return w;
}

// What people shout to warn each other, over a radio.
Wave shout(Maker& m) {
    const Wave said = hey(m);
    float most = 1e-6f;
    for (const float v : said) most = std::max(most, std::abs(v));
    Wave w(samples(0.05f) + said.size() + samples(0.14f));
    add(w, said, 0.05f, 1.0f / most);
    pass(w, 420, 5200);  // twice, so that hardly any bass is left
    pass(w, 420, 5200);
    press(w, 1.3f);
    m.noise(w, 0.0f, 0.05f, Pass::band, 2400, 2000, 0.8f, 0.001f, 0.012f, 0.4f);  // the button goes down
    m.noise(w, 0.05f + static_cast<float>(said.size()) / rate, 0.12f, Pass::band, 2100, 2600, 0.7f, 0.002f, 0.035f, 0.35f);  // and up
    return w;
}
Wave screech(Maker& m) {
    Maker::Throat v{.seconds = 0.85f, .pitch_from = 130, .pitch_top = m.between(420, 520), .pitch_to = 210, .rough = 0.75f, .breath = 0.40f,
                    .mouth_from = {500, 1500, 2900}, .mouth_to = {900, 2100, 3700}, .attack = 0.05f, .release = 0.30f, .drive = 3.5f};
    Wave w = m.voice(v);
    v.pitch_from = 64, v.pitch_top = 88, v.pitch_to = 50, v.mouth_from = {240, 700, 1500}, v.mouth_to = {330, 900, 1900};
    add(w, m.voice(v), 0, 0.7f);
    return w;
}
Wave chatter(Maker& m) {
    Wave w(samples(0.9f));
    float at = 0.0f;
    for (int i = 0; i < 17; ++i) {
        m.ring(w, at, {m.between(1300, 2100), 2900, 4700}, 0.005f, 0.6f);
        m.noise(w, at, 0.02f, Pass::band, 2600, 1800, 2.0f, 0.0004f, 0.004f, 1.0f);
        at += mix(0.052f, 0.017f, static_cast<float>(i) / 17) * m.between(0.8f, 1.2f);
    }
    Maker::Throat hiss{.seconds = 0.55f, .pitch_from = 240, .pitch_top = 340, .pitch_to = 260, .rough = 0.9f, .breath = 0.85f,
                       .mouth_from = {1100, 3100, 5200}, .mouth_to = {1500, 3900, 6100}, .attack = 0.12f, .release = 0.2f};
    add(w, m.voice(hiss), 0.30f, 0.8f);
    return w;
}
// A friend's voice, but wrong.
Wave false_voice(Maker& m) {
    Maker::Throat v{.seconds = 0.8f, .pitch_from = 210, .pitch_top = 270, .pitch_to = 62, .rough = 0.35f, .breath = 0.2f,
                    .mouth_from = {620, 1750, 2550}, .mouth_to = {760, 1050, 2100}, .attack = 0.03f, .release = 0.25f, .drive = 3.0f};
    Wave w = m.voice(v);
    v.pitch_from *= 1.06f, v.pitch_top *= 0.94f, v.pitch_to *= 1.5f;
    add(w, m.voice(v), 0.012f, 0.8f);
    v.pitch_from = v.pitch_top = 70, v.pitch_to = 40, v.rough = 0.8f;
    add(w, m.voice(v), 0.15f, 0.8f);
    return w;
}
Wave bellow(Maker& m, float seconds, float pitch) {
    Maker::Throat v{.seconds = seconds, .pitch_from = 48 * pitch, .pitch_top = 92 * pitch, .pitch_to = 36 * pitch, .rough = 0.65f, .breath = 0.25f,
                    .mouth_from = {260, 620, 1700}, .mouth_to = {440, 980, 2300}, .attack = 0.10f, .release = seconds * 0.45f, .drive = 4.0f};
    Wave w = m.voice(v);
    v.pitch_from *= 1.52f, v.pitch_top *= 1.47f, v.pitch_to *= 1.60f, v.mouth_from = {380, 1100, 2600}, v.mouth_to = {600, 1400, 3000}, v.rough = 0.85f;
    add(w, m.voice(v), 0.03f, 0.6f);
    m.tone(w, 0, seconds, 62 * pitch, 30 * pitch, seconds * 0.2f, seconds * 0.3f, 0.7f);
    press(w, 1.2f);
    return w;
}
Wave death(Maker& m) {
    Maker::Throat v{.seconds = 1.25f, .pitch_from = 260, .pitch_top = m.between(300, 360), .pitch_to = 48, .rough = 0.8f, .breath = 0.45f,
                    .mouth_from = {800, 1700, 3100}, .mouth_to = {320, 760, 1900}, .attack = 0.02f, .release = 0.7f, .drive = 3.0f};
    Wave w = m.voice(v);
    for (int i = 0; i < 16; ++i) m.bubble(w, m.between(0.35f, 1.1f), m.between(180, 520), m.between(0.05f, 0.18f));
    m.noise(w, 0.55f, 0.4f, Pass::low, 600, 120, 0.9f, 0.003f, 0.05f, 0.9f);
    return w;
}
Wave breath(Maker& m) {
    Wave w(samples(1.9f));
    Maker::Throat in{.seconds = 0.75f, .pitch_from = 58, .pitch_top = 74, .pitch_to = 66, .rough = 0.85f, .breath = 0.72f,
                     .mouth_from = {420, 1250, 2700}, .mouth_to = {620, 1700, 3200}, .attack = 0.30f, .release = 0.25f, .drive = 1.6f};
    add(w, m.voice(in), 0, 0.7f);
    in.seconds = 0.95f, in.pitch_from = 70, in.pitch_top = 58, in.pitch_to = 40, in.mouth_from = {560, 1400, 2600}, in.mouth_to = {300, 900, 2100};
    in.attack = 0.12f, in.release = 0.6f;
    add(w, m.voice(in), 0.88f, 1.0f);
    return w;
}
Wave vanish(Maker& m) {
    Wave w(samples(1.0f));
    // A gust played backwards: it swells, and is gone.
    for (const auto& [low, high, loud] : {std::array{300.0f, 1800.0f, 0.9f}, std::array{90.0f, 260.0f, 1.2f}}) {
        Filter f;
        for (std::size_t i = 0; i < samples(0.72f); ++i) {
            const float s = static_cast<float>(i) / static_cast<float>(samples(0.72f));
            f.run(m.hiss(), low * std::pow(high / low, s), 1.6f);
            w[i] += f.band * std::pow(s, 2.5f) * loud;
        }
    }
    m.tone(w, 0.70f, 0.28f, 70, 34, 0.002f, 0.07f, 0.9f);
    return w;
}

// ---- Things ----

Wave thunder(Maker& m) {
    Wave w(samples(6.0f));
    m.noise(w, 0, 0.5f, Pass::high, 900, 500, 0.7f, 0.002f, 0.06f, 0.5f);
    Filter a;
    Filter b;
    float roll = 0.0f;
    float goal = 1.0f;
    for (std::size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / rate;
        if (m.between(0, 1) < 6.0f / rate) goal = m.between(0.15f, 1.0f);
        roll += (goal - roll) * 0.0006f;
        a.run(m.hiss(), mix(900, 85, std::min(t / 1.6f, 1.0f)), 0.8f);
        b.run(a.low, 26, 0.7f);
        w[i] += b.high * 3.4f * roll * strike(t, 0.03f, 1.5f);
    }
    press(w, 1.4f);
    return w;
}
Wave big_switch(Maker& m) {
    Wave w(samples(1.5f));
    add(w, metal_click(m, 0.45f, 1.2f), 0, 1.0f);
    m.ring(w, 0.0f, {146, 233, 391, 655}, 0.13f, 0.45f);
    m.noise(w, 0.0f, 0.2f, Pass::low, 1600, 200, 0.9f, 0.0008f, 0.03f, 1.2f);
    for (const float p : {100.0f, 200.0f, 300.0f}) m.tone(w, 0.10f, 1.3f, p * 0.55f, p, 0.35f, 0.32f, 24.0f / p);
    return w;
}
Wave power(Maker& m, bool up) {
    Wave w(samples(2.4f));
    add(w, metal_click(m, 0.35f, 1.4f), 0, 1.0f);
    m.noise(w, 0, 0.3f, Pass::low, 1200, 140, 0.9f, 0.001f, 0.05f, 1.3f);
    for (const float p : {100.0f, 151.0f, 203.0f, 401.0f}) m.tone(w, 0.05f, 2.3f, up ? p * 0.25f : p, up ? p : p * 0.16f, up ? 0.9f : 0.02f, up ? 0.5f : 0.7f, 30.0f / p);
    if (up) for (int i = 0; i < 5; ++i) add(w, metal_click(m, 0.8f, 0.5f), 0.35f + 0.21f * static_cast<float>(i), 0.35f);  // lamps
    return w;
}
Wave can_lifted(Maker& m) {
    Wave w(samples(0.8f));
    m.ring(w, 0, {318, 540, 910, 1530}, 0.05f, 0.6f);
    m.noise(w, 0, 0.05f, Pass::band, 2500, 1600, 1.0f, 0.0005f, 0.010f, 0.6f);
    m.noise(w, 0.10f, 0.45f, Pass::low, 500, 800, 1.4f, 0.09f, 0.10f, 0.9f);  // the fuel sloshes
    for (int i = 0; i < 9; ++i) m.bubble(w, m.between(0.12f, 0.55f), m.between(170, 420), m.between(0.06f, 0.18f));
    return w;
}
Wave fall(Maker& m) {
    Wave w(samples(1.1f));
    m.tone(w, 0.05f, 0.4f, 105, 38, 0.003f, 0.07f, 1.3f);
    m.noise(w, 0.05f, 0.3f, Pass::low, 900, 150, 0.9f, 0.003f, 0.05f, 1.3f);
    add(w, metal_click(m, 0.7f, 0.8f), 0.17f, 0.5f);
    Maker::Throat v{.seconds = 0.6f, .pitch_from = 170, .pitch_top = 150, .pitch_to = 85, .rough = 0.4f, .breath = 0.55f,
                    .mouth_from = {620, 1150, 2500}, .mouth_to = {420, 900, 2300}, .attack = 0.02f, .release = 0.4f, .drive = 1.8f};
    add(w, m.voice(v), 0.10f, 0.55f);
    return w;
}
Wave heart(Maker& m) {
    Wave w(samples(0.62f));
    for (const auto& [at, loud] : {std::array{0.0f, 1.0f}, std::array{0.21f, 0.72f}}) {
        m.tone(w, at, 0.22f, 104, 52, 0.005f, 0.045f, loud);
        m.noise(w, at, 0.12f, Pass::low, 420, 140, 0.9f, 0.003f, 0.018f, loud * 1.4f);
    }
    deepen(w, 4.0f);
    return w;
}

// Strings, more or less: each note is several that are slightly out of tune.
Wave chord(Maker& m, float seconds, std::initializer_list<float> notes, float attack, float bright, float bend) {
    Wave w(samples(seconds));
    for (const float note : notes) {
        for (int k = 0; k < 4; ++k) {
            Filter f;
            float phase = m.between(0, 1);
            const float tune = 1.0f + m.between(-0.0045f, 0.0045f);
            for (std::size_t i = 0; i < w.size(); ++i) {
                const float t = static_cast<float>(i) / rate;
                const float s = t / seconds;
                const float open = std::min(t / attack, 1.0f) * std::pow(1.0f - s, 1.5f);
                phase += note * tune * (1.0f + bend * s) / rate;
                phase -= std::floor(phase);
                f.run(phase * 2 - 1, note * 1.5f + bright * open, 0.8f);
                w[i] += f.low * open;
            }
        }
    }
    return w;
}

void make(SoundBank& bank, Sound sound, int versions, float peak, float reach, const auto& how) {
    for (int i = 0; i < versions; ++i) {
        Maker m(static_cast<unsigned>(sound) * 101u + static_cast<unsigned>(i) * 7u + 13u);
        bank.sounds[static_cast<std::size_t>(sound)].push_back(finish(how(m), peak, reach));
    }
}

// ---- Places ----

// To an average loudness.
audio::Clip level_out(Wave left, Wave right, float level) {
    double sum = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i) sum += left[i] * left[i] + right[i] * right[i];
    const float gain = level / std::max(static_cast<float>(std::sqrt(sum / static_cast<double>(2 * left.size()))), 1e-6f);
    for (Wave* side : {&left, &right}) {
        for (float& v : *side) v = std::tanh(v * gain);
    }
    audio::Clip clip;
    clip.left = std::move(left);
    clip.right = std::move(right);
    return clip;
}
// Joins the end to the beginning: what goes past the end fades in at the start.
audio::Clip round(Wave left, Wave right, float seconds, float level) {
    const std::size_t length = samples(seconds);
    for (auto* side : {&left, &right}) {
        const std::size_t extra = side->size() - length;
        for (std::size_t i = 0; i < extra; ++i) {
            const float s = static_cast<float>(i) / static_cast<float>(extra);
            (*side)[i] = (*side)[i] * std::sqrt(s) + (*side)[length + i] * std::sqrt(1.0f - s);
        }
        side->resize(length);
    }
    return level_out(std::move(left), std::move(right), level);
}
void wind(Maker& m, Wave& w, float loud, float low, float high) {
    Filter f;
    Filter whistle;
    float gust = 0.4f;
    float goal = 0.4f;
    for (float& out : w) {
        if (m.between(0, 1) < 0.5f / rate) goal = m.between(0.1f, 1.0f);
        gust += (goal - gust) * 0.00002f;
        const float air = m.hiss();
        f.run(air, mix(low, high, gust), 0.8f);
        whistle.run(air, mix(480, 900, gust), 14.0f);
        out += loud * (f.low * (0.3f + gust) + whistle.band * 0.05f * gust * gust);
    }
}
constexpr float turn_seconds = 20.0f;
constexpr float overlap = 2.0f;

audio::Clip yard_air() {
    std::array<Wave, 2> sides;
    for (unsigned side = 0; side < 2; ++side) {
        Maker m(900 + side);
        Wave& w = sides[side];
        w.assign(samples(turn_seconds + overlap), 0.0f);
        wind(m, w, 1.0f, 160, 520);
        Filter sea;
        for (std::size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            sea.run(m.hiss(), 900, 0.7f);
            w[i] += sea.low * 0.22f * std::pow(0.5f + 0.5f * std::sin(tau * t / 10.0f + 0.7f * static_cast<float>(side)), 2.5f);
        }
    }
    Maker m(950);
    // Ropes and the crane, far off.
    for (int i = 0; i < 5; ++i) {
        Maker::Throat creak{.seconds = m.between(0.6f, 1.4f), .pitch_from = m.between(30, 60), .pitch_top = m.between(60, 110), .pitch_to = m.between(30, 50), .rough = 0.25f, .breath = 0.02f,
                            .mouth_from = {560, 1180, 1900}, .mouth_to = {690, 1320, 2100}, .attack = 0.2f, .release = 0.5f, .drive = 1.0f};
        Wave c = m.voice(creak);
        const float at = 2.0f + 3.4f * static_cast<float>(i) + m.between(0, 1.2f);
        const float to_side = m.between(0.2f, 0.8f);
        for (std::size_t k = 0; k < c.size(); ++k) {
            sides[0][samples(at) + k] += c[k] * 0.030f * (1 - to_side);
            sides[1][samples(at) + k] += c[k] * 0.030f * to_side;
        }
    }
    return round(std::move(sides[0]), std::move(sides[1]), turn_seconds, 0.055f);
}
audio::Clip station_air() {
    std::array<Wave, 2> sides;
    for (unsigned side = 0; side < 2; ++side) {
        Maker m(1000 + side);
        Wave& w = sides[side];
        w.assign(samples(turn_seconds + overlap), 0.0f);
        Filter rumble;
        Filter vent;
        for (std::size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            rumble.run(m.hiss(), 90, 0.8f);
            vent.run(m.hiss(), 420, 0.6f);
            const float hum = std::sin(tau * 50 * t) * 0.35f + std::sin(tau * 100 * t + 0.6f * static_cast<float>(side)) * 0.30f + std::sin(tau * 200 * t) * 0.06f;
            w[i] = rumble.low * 1.0f + vent.low * 0.32f + hum * 0.10f;
        }
        for (int i = 0; i < 26; ++i) {  // it drips, near and far
            const float at = m.between(0.1f, turn_seconds - 0.5f);
            const float pitch = m.between(700, 1900);
            const float loud = m.between(0.02f, 0.14f);
            for (int k = 0; k < 5; ++k) m.bubble(w, at + 0.23f * static_cast<float>(k) * m.between(0.7f, 1.3f), pitch, loud * std::pow(0.36f, static_cast<float>(k)));
        }
        for (int i = 0; i < 420; ++i) m.bubble(w, m.between(0, turn_seconds + 1.8f), m.between(500, 1500), 0.008f);  // trickling
    }
    return round(std::move(sides[0]), std::move(sides[1]), turn_seconds, 0.045f);
}
audio::Clip plant_air() {
    std::array<Wave, 2> sides;
    for (unsigned side = 0; side < 2; ++side) {
        Maker m(1100 + side);
        Wave& w = sides[side];
        w.assign(samples(turn_seconds + overlap), 0.0f);
        wind(m, w, 0.55f, 140, 460);
        Filter low;
        Filter high;
        for (std::size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            low.run(m.hiss(), 950, 0.6f);
            high.run(m.hiss(), 3800, 0.6f);
            const float hum = std::sin(tau * 100 * t) * 0.5f + std::sin(tau * 200 * t + 0.9f * static_cast<float>(side)) * 0.25f + std::sin(tau * 300 * t) * 0.12f;
            w[i] += low.band * 0.35f + high.high * 0.055f + hum * 0.035f;
        }
        for (int i = 0; i < 2600; ++i) {  // single drops close by
            const float pitch = m.between(1400, 5200);
            m.noise(w, m.between(0, turn_seconds + 1.9f), 0.012f, Pass::band, pitch, pitch * 0.7f, 2.0f, 0.0004f, 0.002f, m.between(0.05f, 0.5f));
        }
    }
    return round(std::move(sides[0]), std::move(sides[1]), turn_seconds, 0.075f);
}
audio::Clip airfield_air() {
    std::array<Wave, 2> sides;
    for (unsigned side = 0; side < 2; ++side) {
        Maker m(1150 + side);
        Wave& w = sides[side];
        w.assign(samples(turn_seconds + overlap), 0.0f);
        wind(m, w, 1.0f, 200, 640);
        Filter sand;
        float grit = 0.0f;
        for (std::size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            const float shift = 1.3f * static_cast<float>(side);
            // Insects in the dry grass, in waves.
            const float chirp = std::pow(0.5f + 0.5f * std::sin(tau * 27.0f * t + shift), 4.0f) * std::pow(0.5f + 0.5f * std::sin(tau * t / 6.6f + shift), 3.0f);
            sand.run(m.hiss(), 5200, 0.8f);
            grit += ((m.between(0, 1) < 0.35f ? 1.0f : 0.0f) - grit) * 0.0004f;
            w[i] += std::sin(tau * (4350.0f + 160.0f * static_cast<float>(side)) * t) * chirp * 0.028f + sand.band * grit * 0.05f;
        }
    }
    Maker m(1160);
    const auto place = [&](const Wave& c, float at, float to_side, float loud) {
        for (std::size_t k = 0; k < c.size() && samples(at) + k < sides[0].size(); ++k) {
            sides[0][samples(at) + k] += c[k] * loud * (1 - to_side);
            sides[1][samples(at) + k] += c[k] * loud * to_side;
        }
    };
    for (const float at : {1.8f, 2.5f, 8.9f, 9.3f, 10.3f, 16.2f}) {  // a rope against its pole
        Wave ping(samples(0.9f));
        m.ring(ping, 0, {870, 1410, 2380}, 0.10f, 1.0f);
        place(ping, at + m.between(0, 0.2f), 0.75f, m.between(0.05f, 0.10f));
    }
    for (const float at : {5.4f, 13.6f}) {  // a hawk, high up
        Wave cry(samples(1.1f));
        m.tone(cry, 0, 1.0f, 2900, 1900, 0.05f, 0.45f, 0.8f);
        m.noise(cry, 0, 1.0f, Pass::band, 2900, 1900, 9.0f, 0.05f, 0.45f, 1.2f);
        place(cry, at, 0.3f, 0.055f);
        place(cry, at + 0.42f, 0.6f, 0.018f);
    }
    return round(std::move(sides[0]), std::move(sides[1]), turn_seconds, 0.050f);
}
audio::Clip dread_drone() {
    std::array<Wave, 2> sides;
    for (unsigned side = 0; side < 2; ++side) {
        Maker m(1200 + side);
        Wave& w = sides[side];
        w.assign(samples(turn_seconds + overlap), 0.0f);
        Filter air;
        for (std::size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / rate;
            const float shift = 0.8f * static_cast<float>(side);
            const float swell = 0.65f + 0.35f * std::sin(tau * t / 5.0f + shift);
            const float low = std::sin(tau * 46.25f * t + shift) + 0.8f * std::sin(tau * 49.0f * t) + 0.45f * std::sin(tau * 69.3f * t + shift);
            const float sharp = 0.10f * std::sin(tau * 554.0f * t + 3.0f * std::sin(tau * 0.35f * t)) + 0.09f * std::sin(tau * 587.0f * t + shift);
            air.run(m.hiss(), 700 + 350 * std::sin(tau * t / 4.0f + shift), 6.0f);
            const float body = 0.34f * std::sin(tau * 92.5f * t + shift) + 0.28f * std::sin(tau * 98.0f * t) + 0.22f * std::sin(tau * 138.6f * t + shift) + 0.15f * std::sin(tau * 196.0f * t);
            w[i] = (std::tanh(low * 0.9f) * 0.7f + body * 1.3f) * swell + sharp * swell * swell + air.band * 0.20f * (1.2f - swell);
        }
    }
    return round(std::move(sides[0]), std::move(sides[1]), turn_seconds, 0.16f);
}

// ---- Music ----

// Eight bars of four beats in 20 seconds, in D minor. Everything keeps to the same
// chords, so any piece can fade in over any other.
constexpr float beat = 0.625f;
constexpr float bar = 4 * beat;
struct Chord {
    int root;
    std::array<int, 3> notes;
};
constexpr std::array<Chord, 8> chords{{{38, {62, 65, 69}}, {38, {62, 65, 69}}, {34, {62, 65, 70}}, {36, {60, 64, 67}},
                                       {38, {62, 65, 69}}, {41, {60, 65, 69}}, {31, {62, 67, 70}}, {33, {61, 64, 69}}}};
float pitch_of(int key) { return 440.0f * std::pow(2.0f, static_cast<float>(key - 69) / 12.0f); }

class Band {
public:
    Band(unsigned seed, unsigned side) : m(seed + side), right(side == 1), out(samples(turn_seconds + 4.0f)) {}

    // Slow strings.
    void pad(float at, float length, int key, float bright, float loud) {
        const float note = pitch_of(key);
        for (int k = 0; k < 3; ++k) {
            Filter f;
            // Low notes are the same in both ears, or small speakers would cancel them.
            const bool low = key < 50;
            float phase = low ? 0.33f * static_cast<float>(k) : m.between(0, 1);
            const float tune = 1.0f + (low ? 0.002f * static_cast<float>(k - 1) : m.between(-0.004f, 0.004f));
            const float whole = length + 1.2f;
            each(at, whole, [&](float t) {
                const float open = std::min({1.0f, t / 0.7f, (whole - t) / 1.2f});
                phase += note * tune / rate;
                phase -= std::floor(phase);
                f.run(phase * 2 - 1, note + bright * open, 0.7f);
                return f.low * open * loud;
            });
        }
    }
    // A string that is picked: bright at first, then dull.
    void pluck(float at, int key, float loud, float decay = 0.35f) {
        const float note = pitch_of(key);
        Filter f;
        float phase = 0.0f;
        each(at, decay * 5, [&](float t) {
            phase += note / rate;
            phase -= std::floor(phase);
            const float fall = std::exp(-t / decay);
            f.run((phase < 0.5f ? 1.0f : -1.0f) * 0.6f + (phase * 2 - 1) * 0.4f, note * (1.2f + 6.0f * std::exp(-t / (decay * 0.35f))), 1.2f);
            return f.low * fall * std::min(1.0f, t / 0.003f) * ending(t, decay * 5) * loud;
        });
    }
    void bass(float at, float length, int key, float bright, float loud) {
        const float note = pitch_of(key);
        Filter f;
        float phase = 0.0f;
        each(at, length, [&](float t) {
            phase += note / rate;
            phase -= std::floor(phase);
            f.run((phase * 2 - 1) + 0.7f * std::sin(tau * phase), note * 1.5f + bright * std::exp(-t / 0.09f), 1.5f);
            return std::tanh(f.low * 1.6f) * std::min({1.0f, t / 0.004f, (length - t) / 0.03f}) * loud;
        });
    }
    void drum(float at, float loud, float pitch = 1.0f) {
        m.tone(out, at, 0.55f, 150 * pitch, 44 * pitch, 0.001f, 0.13f, loud);
        m.noise(out, at, 0.05f, Pass::band, 1800, 900, 1.0f, 0.0005f, 0.008f, 0.5f * loud);
    }
    void snare(float at, float loud) {
        m.tone(out, at, 0.18f, 230, 160, 0.0008f, 0.045f, 0.6f * loud);
        m.noise(out, at, 0.30f, Pass::band, 2300, 1500, 0.7f, 0.0008f, 0.060f, 1.2f * loud);
    }
    void hat(float at, float loud) { m.noise(out, at, 0.08f, Pass::high, 7500, 7500, 0.8f, 0.0005f, 0.016f, loud); }

    Maker m;
    bool right;
    Wave out;

private:
    void each(float at, float length, const auto& sample) {
        const std::size_t first = samples(at);
        for (std::size_t i = 0; i < samples(length) && first + i < out.size(); ++i) {
            out[first + i] += sample(static_cast<float>(i) / rate);
        }
    }
};

// What rings on after the last bar is heard over the first again.
audio::Clip piece(unsigned seed, float level, const auto& play) {
    std::array<Wave, 2> sides;
    for (unsigned side = 0; side < 2; ++side) {
        Band band(seed, side);
        play(band);
        const std::size_t length = samples(turn_seconds);
        for (std::size_t i = length; i < band.out.size(); ++i) band.out[i - length] += band.out[i];
        band.out.resize(length);
        sides[side] = std::move(band.out);
    }
    return level_out(std::move(sides[0]), std::move(sides[1]), level);
}

audio::Clip menu_music() {
    return piece(2000, 0.085f, [](Band& b) {
        for (int i = 0; i < 8; ++i) {
            const Chord& c = chords[static_cast<std::size_t>(i)];
            const float at = bar * static_cast<float>(i);
            for (const int key : c.notes) b.pad(at, bar, key, 2200, 0.22f);
            b.pad(at, bar, c.root, 420, 0.13f);
            b.drum(at, 0.34f, 1.0f);
            b.drum(at + 0.5f * beat, 0.20f, 1.0f);  // like a heart
            for (int k = 0; k < 8; ++k) {
                const int key = c.notes[static_cast<std::size_t>(std::array{0, 1, 2, 1, 0, 2, 1, 2}[static_cast<std::size_t>(k)])];
                b.pluck(at + 0.5f * beat * static_cast<float>(k) + (b.right ? 0.012f : 0.0f), key + 12, k % 2 == (b.right ? 1 : 0) ? 0.24f : 0.12f);
            }
        }
        // The tune: beat, key.
        struct Note {
            float at;
            int key;
        };
        for (const Note& n : {Note{0, 74}, Note{3, 72}, Note{4, 69}, Note{8, 70}, Note{10, 69}, Note{12, 67}, Note{15, 69},
                              Note{16, 74}, Note{19, 76}, Note{20, 77}, Note{24, 74}, Note{26, 70}, Note{28, 73}, Note{30, 69}}) {
            b.pluck(beat * n.at, n.key, 0.46f, 0.75f);
            b.pluck(beat * (n.at + 0.75f), n.key, b.right ? 0.20f : 0.08f, 0.6f);  // an echo
        }
    });
}
audio::Clip calm_music() {
    return piece(2100, 0.060f, [](Band& b) {
        for (int i = 0; i < 8; ++i) {
            const Chord& c = chords[static_cast<std::size_t>(i)];
            const float at = bar * static_cast<float>(i);
            b.pad(at, bar, c.root + 12, 500, 0.15f);
            b.pad(at, bar, c.notes[0], 1300, 0.17f);
            b.pad(at, bar, c.notes[2], 1300, 0.14f);
            for (const float when : {0.0f, 1.5f, 3.0f}) b.bass(at + beat * when, 0.32f, c.root + 12, 420, 0.13f);
            b.pluck(at + beat * (i % 2 ? 2.5f : 2.0f), c.notes[static_cast<std::size_t>(i % 3)] + 12, b.right == (i % 2 == 0) ? 0.30f : 0.12f, 0.6f);
            for (int k = 0; k < 8; ++k) b.hat(at + 0.5f * beat * static_cast<float>(k), k % 2 ? 0.12f : 0.06f);
        }
    });
}
audio::Clip fight_music() {
    return piece(2200, 0.110f, [](Band& b) {
        for (int i = 0; i < 8; ++i) {
            const Chord& c = chords[static_cast<std::size_t>(i)];
            const float at = bar * static_cast<float>(i);
            for (int k = 0; k < 16; ++k) {
                const float when = at + 0.25f * beat * static_cast<float>(k);
                if (k % 4 != 1) b.bass(when, 0.13f, c.root + (k % 8 == 6 ? 12 : 0), k % 4 == 0 ? 2600.0f : 1500.0f, 0.24f);
                b.hat(when, k % 4 == 2 ? 0.50f : 0.22f);
            }
            for (const float when : {0.0f, 0.75f, 1.5f, 2.5f}) b.drum(at + beat * when, when == 0.0f ? 0.75f : 0.52f);
            b.snare(at + beat, 0.75f);
            b.snare(at + 3 * beat, 0.85f);
            if (i % 4 == 3) {  // into the next four
                for (int k = 0; k < 6; ++k) b.drum(at + beat * (2.5f + 0.25f * static_cast<float>(k)), 0.35f + 0.06f * static_cast<float>(k), 1.9f - 0.16f * static_cast<float>(k));
            }
            for (const int key : c.notes) {  // short and hard
                b.pad(at, bar, key, 1500, 0.09f);
                b.bass(at, 0.26f, key + 12, 4200, 0.20f);
                b.bass(at + 1.5f * beat, 0.16f, key + 12, 3600, 0.16f);
            }
        }
    });
}

}  // namespace

SoundBank make_sounds() {
    SoundBank bank;
    {
        std::vector<std::jthread> threads;
        threads.emplace_back([&] { bank.places[0] = yard_air(); });
        threads.emplace_back([&] { bank.places[1] = station_air(); });
        threads.emplace_back([&] { bank.places[2] = plant_air(); });
        threads.emplace_back([&] { bank.places[3] = airfield_air(); });
        threads.emplace_back([&] { bank.dread = dread_drone(); });
        threads.emplace_back([&] { bank.menu = menu_music(); });
        threads.emplace_back([&] { bank.calm = calm_music(); });
        threads.emplace_back([&] { bank.fight = fight_music(); });
        // Loudness and reach together say how far something carries.
        make(bank, Sound::own_shot, 4, 0.62f, 8, [](Maker& m) { return gunshot(m, true); });
        make(bank, Sound::shot, 4, 0.80f, 9, [](Maker& m) { return gunshot(m, false); });
        make(bank, Sound::dry_fire, 1, 0.35f, 2, [](Maker& m) { return metal_click(m, 1.25f, 1.0f); });
        make(bank, Sound::magazine_out, 2, 0.32f, 2, [](Maker& m) {
            Wave w = metal_click(m, 0.9f, 1.0f);
            m.noise(w, 0.02f, 0.13f, Pass::band, 1500, 2600, 0.9f, 0.05f, 0.03f, 0.4f);
            return w;
        });
        make(bank, Sound::magazine_in, 2, 0.40f, 2, [](Maker& m) {
            Wave w(samples(0.7f));
            m.noise(w, 0, 0.12f, Pass::band, 2600, 1500, 0.9f, 0.05f, 0.03f, 0.3f);
            add(w, metal_click(m, 0.62f, 1.3f), 0.09f, 1.0f);
            add(w, metal_click(m, 1.05f, 0.9f), 0.34f, 0.9f);  // the bolt goes home
            add(w, metal_click(m, 0.85f, 1.1f), 0.40f, 1.0f);
            return w;
        });
        make(bank, Sound::impact, 5, 0.42f, 4, impact);
        make(bank, Sound::wound, 4, 0.55f, 5, wound);
        make(bank, Sound::step, 8, 0.20f, 3, step);
        make(bank, Sound::step_water, 6, 0.26f, 3.5f, water_step);
        make(bank, Sound::heartbeat, 1, 0.50f, 3, heart);
        make(bank, Sound::warning, 3, 0.55f, 6, shout);
        make(bank, Sound::warned, 2, 0.30f, 6, shout);
        make(bank, Sound::ping, 1, 0.45f, 6, [](Maker& m) {
            Wave w(samples(0.9f));
            m.ring(w, 0, {1046.5f, 2093}, 0.10f, 0.8f);
            m.ring(w, 0.13f, {1396.9f, 2793.8f}, 0.13f, 1.0f);
            return w;
        });
        make(bank, Sound::struck, 3, 0.85f, 3, struck);
        make(bank, Sound::stalker_attack, 3, 0.80f, 6, screech);
        make(bank, Sound::crawler_attack, 3, 0.75f, 6, chatter);
        make(bank, Sound::mimic_attack, 2, 0.75f, 6, false_voice);
        make(bank, Sound::warden_attack, 2, 0.90f, 11, [](Maker& m) { return bellow(m, 1.1f, 1.15f); });
        make(bank, Sound::warden_step, 4, 0.60f, 9, heavy_step);
        make(bank, Sound::warden_smash, 2, 0.95f, 12, [](Maker& m) {
            Wave w = heavy_step(m);
            w.resize(samples(1.8f));
            m.tone(w, 0, 0.8f, 70, 24, 0.002f, 0.22f, 1.5f);
            m.noise(w, 0, 0.5f, Pass::low, 1500, 200, 0.8f, 0.001f, 0.08f, 1.8f);
            deepen(w, 5.0f);
            m.grains(w, 0.05f, 1.3f, 90, 300, 3200, 0.010f, 0.6f);
            return w;
        });
        make(bank, Sound::roar, 2, 0.95f, 16, [](Maker& m) { return bellow(m, 2.8f, 1.0f); });
        make(bank, Sound::monster_dies, 3, 0.70f, 6, death);
        make(bank, Sound::breath, 4, 0.30f, 2.2f, breath);
        make(bank, Sound::vanish, 2, 0.55f, 5, vanish);
        make(bank, Sound::drip, 5, 0.20f, 3, [](Maker& m) {
            Wave w(samples(0.25f));
            m.bubble(w, 0, m.between(650, 1300), 1.0f);
            m.bubble(w, m.between(0.03f, 0.07f), m.between(1200, 2200), 0.35f);
            return w;
        });
        make(bank, Sound::thunder, 3, 0.75f, 20, thunder);
        make(bank, Sound::job_step, 1, 0.60f, 9, big_switch);
        make(bank, Sound::power_down, 1, 0.70f, 9, [](Maker& m) { return power(m, false); });
        make(bank, Sound::power_up, 1, 0.60f, 9, [](Maker& m) { return power(m, true); });
        make(bank, Sound::pick_up, 2, 0.42f, 3, can_lifted);
        make(bank, Sound::down, 2, 0.65f, 5, fall);
        make(bank, Sound::revived, 1, 0.40f, 3, [](Maker& m) {
            Wave w = chord(m, 1.6f, {146.8f, 220.0f, 293.7f}, 0.25f, 1500, 0);
            for (float& v : w) v *= 0.12f;
            Maker::Throat gasp{.seconds = 0.55f, .pitch_from = 120, .pitch_top = 150, .pitch_to = 160, .rough = 0.2f, .breath = 0.92f,
                               .mouth_from = {500, 1400, 2500}, .mouth_to = {700, 1700, 2900}, .attack = 0.22f, .release = 0.12f, .drive = 1.6f};
            add(w, m.voice(gasp), 0, 0.6f);
            return w;
        });
        make(bank, Sound::cleared, 1, 0.42f, 3, [](Maker& m) { return chord(m, 4.5f, {110.0f, 146.8f, 220.0f, 277.2f, 293.7f}, 0.5f, 1700, 0); });
        make(bank, Sound::failed, 1, 0.45f, 3, [](Maker& m) { return chord(m, 4.5f, {55.0f, 58.3f, 110.0f, 116.5f, 164.8f}, 0.05f, 900, -0.12f); });
        make(bank, Sound::won, 1, 0.50f, 3, [](Maker& m) {
            Wave w = chord(m, 3.2f, {73.4f, 146.8f, 220.0f, 293.7f}, 0.4f, 1600, 0);
            add(w, chord(m, 6.0f, {98.0f, 146.8f, 246.9f, 293.7f, 392.0f}, 0.5f, 2300, 0), 1.7f, 1.0f);
            return w;
        });
        make(bank, Sound::intro, 1, 0.50f, 3, [](Maker& m) {
            Wave w(samples(9.6f));
            for (const float at : {0.6f, 3.2f, 5.8f}) {  // something large, far away
                m.tone(w, at, 2.4f, 82, 41, 0.01f, 0.55f, 0.55f);
                m.noise(w, at, 1.6f, Pass::low, 700, 180, 0.8f, 0.01f, 0.35f, 0.35f);
            }
            add(w, chord(m, 9.4f, {73.4f, 110.0f, 146.8f}, 4.0f, 500, 0), 0, 0.055f);
            add(w, chord(m, 5.2f, {311.1f, 293.7f, 587.3f}, 3.6f, 1500, 0.01f), 4.2f, 0.028f);
            m.noise(w, 5.6f, 3.0f, Pass::band, 260, 3800, 1.4f, 2.9f, 0.05f, 0.55f);  // drawn in, up to the title
            Maker::Throat breath{.seconds = 1.6f, .pitch_from = 60, .pitch_top = 72, .pitch_to = 48, .rough = 0.5f, .breath = 0.85f,
                                 .mouth_from = {480, 1100, 2300}, .mouth_to = {620, 1350, 2500}, .attack = 0.5f, .release = 0.7f, .drive = 1.4f};
            add(w, m.voice(breath), 4.6f, 0.30f);
            return w;
        });
        make(bank, Sound::title, 1, 0.75f, 3, [](Maker& m) {
            Wave w(samples(5.0f));
            m.tone(w, 0, 2.6f, 110, 34, 0.002f, 0.65f, 1.3f);
            m.noise(w, 0, 0.9f, Pass::low, 2600, 180, 0.8f, 0.001f, 0.16f, 1.3f);
            m.ring(w, 0, {146.8f, 311.1f, 466.2f}, 0.42f, 0.30f);
            add(w, chord(m, 4.8f, {73.4f, 146.8f, 220.0f, 311.1f}, 0.02f, 1900, 0), 0, 0.07f);
            return w;
        });
        make(bank, Sound::begin, 1, 0.55f, 3, [](Maker& m) {
            Wave w(samples(2.4f));
            m.noise(w, 0, 0.75f, Pass::band, 300, 4200, 1.2f, 0.70f, 0.05f, 0.45f);
            m.tone(w, 0.72f, 1.5f, 95, 36, 0.002f, 0.40f, 1.4f);
            add(w, chord(m, 1.6f, {73.4f, 146.8f, 220.0f, 293.7f}, 0.01f, 2200, 0), 0.72f, 0.05f);
            return w;
        });
        make(bank, Sound::hit, 3, 0.26f, 3, [](Maker& m) {
            Wave w(samples(0.09f));
            m.noise(w, 0, 0.03f, Pass::band, 3400, 2600, 2.0f, 0.0005f, 0.005f, 1.0f);
            m.tone(w, 0, 0.08f, 1750, 1500, 0.0005f, 0.012f, 0.5f);
            return w;
        });
        make(bank, Sound::kill, 1, 0.42f, 3, [](Maker& m) {
            Wave w(samples(0.7f));
            m.tone(w, 0, 0.35f, 190, 60, 0.001f, 0.08f, 1.2f);
            m.ring(w, 0.03f, {880, 1318.5f, 2637}, 0.09f, 0.45f);
            m.noise(w, 0, 0.05f, Pass::band, 2600, 1800, 1.5f, 0.0005f, 0.008f, 0.7f);
            return w;
        });
        make(bank, Sound::hover, 1, 0.08f, 3, [](Maker& m) {
            Wave w(samples(0.05f));
            m.tone(w, 0, 0.04f, 940, 900, 0.001f, 0.007f, 0.6f);
            return w;
        });
        make(bank, Sound::click, 1, 0.16f, 3, [](Maker& m) {
            Wave w(samples(0.06f));
            m.noise(w, 0, 0.02f, Pass::band, 1900, 1500, 1.5f, 0.0008f, 0.004f, 0.8f);
            m.tone(w, 0, 0.05f, 480, 420, 0.001f, 0.009f, 0.5f);
            return w;
        });
        make(bank, Sound::kill_cam, 1, 0.70f, 3, [](Maker& m) {
            Wave w(samples(3.6f));
            // A blow on metal, and strings that shriek and slide away from each other.
            m.tone(w, 0, 0.9f, 220, 82, 0.002f, 0.18f, 0.55f);
            m.noise(w, 0, 0.5f, Pass::band, 3200, 500, 0.9f, 0.001f, 0.07f, 1.0f);
            m.ring(w, 0, {587.3f, 830.6f, 1244.5f, 1864.7f}, 0.45f, 0.26f);
            add(w, chord(m, 1.5f, {1174.7f, 1244.5f, 1396.9f}, 0.015f, 2600, -0.10f), 0, 0.13f);
            add(w, chord(m, 1.5f, {587.3f, 622.3f}, 0.02f, 2200, 0.06f), 0, 0.12f);
            // Then relief: a warm chord opens up under it.
            add(w, chord(m, 2.7f, {146.8f, 220.0f, 293.7f, 370.0f, 440.0f}, 0.7f, 1900, 0), 0.45f, 0.19f);
            // Drawn in, back to the fight.
            m.noise(w, 1.72f, 0.70f, Pass::band, 320, 4300, 1.3f, 0.66f, 0.04f, 0.60f);
            return w;
        });
    }
    return bank;
}

}  // namespace client
