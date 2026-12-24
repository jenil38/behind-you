#include "audio/mixer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace audio {
namespace {

using math::Vec3;

constexpr float rate = static_cast<float>(sample_rate);

float read(const std::vector<float>& data, double at) {
    if (at < 0.0) {
        return 0.0f;
    }
    const auto i = static_cast<std::size_t>(at);
    if (i + 1 >= data.size()) {
        return 0.0f;
    }
    const auto part = static_cast<float>(at - static_cast<double>(i));
    return data[i] + (data[i + 1] - data[i]) * part;
}

// Share of the way a filter goes with each sample, to let through up to this frequency.
float filter_step(float frequency) { return 1.0f - std::exp(-2.0f * math::pi * std::min(frequency, 0.45f * rate) / rate); }

// Lengths without common divisors, so echoes do not line up into a tone.
constexpr std::array<std::size_t, 8> room_lengths{1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};

}  // namespace

void Mixer::play(const Play& what) {
    if (!what.clip || what.volume <= 0.0f) {
        return;
    }
    const std::scoped_lock lock(mutex_);
    orders_.plays.push_back(what);
}
void Mixer::loop(std::size_t slot, const Clip* clip, float volume) {
    const std::scoped_lock lock(mutex_);
    orders_.loops[slot] = clip;
    orders_.loop_volumes[slot] = volume;
}
void Mixer::set_listener(const Listener& listener) {
    const std::scoped_lock lock(mutex_);
    orders_.listener = listener;
}
void Mixer::set_room(const Room& room) {
    const std::scoped_lock lock(mutex_);
    orders_.room = room;
}
void Mixer::set_volume(float volume) {
    const std::scoped_lock lock(mutex_);
    orders_.volume = volume;
}
void Mixer::set_muffled(float amount) {
    const std::scoped_lock lock(mutex_);
    orders_.muffled = amount;
}
void Mixer::stop_all() {
    const std::scoped_lock lock(mutex_);
    orders_.plays.clear();
    orders_.stop = true;
}

// Two ears: the far one hears a sound a little later, quieter and duller, and both hear
// what comes from behind duller. That is how one knows where something is.
void Mixer::add_voice(Voice& voice, std::span<float> dry, std::span<float> wet) {
    const Clip& clip = *voice.what.clip;
    const std::size_t frames = dry.size() / 2;
    std::array<float, 2> gains{0.8f, 0.8f};
    std::array<float, 2> offsets{};
    std::array<float, 2> steps{1.0f, 1.0f};
    float echo = 0.25f;
    if (!voice.what.everywhere) {
        const Vec3 to = voice.what.position - now_.listener.position;
        const float distance = math::length(to);
        const float c = std::cos(now_.listener.yaw);
        const float s = std::sin(now_.listener.yaw);
        const float flat = std::max(distance, 0.4f);
        const float side = (to.x * c - to.z * s) / flat;    // 1: to the right
        const float ahead = (-to.x * s - to.z * c) / flat;  // -1: behind
        const float loud = clip.reach / (clip.reach + distance) * std::clamp((70.0f - distance) / 20.0f, 0.0f, 1.0f);
        const float air = 18000.0f / (1.0f + distance * 0.045f);
        const float behind = 1.0f - 0.62f * std::max(0.0f, -ahead);
        for (std::size_t ear = 0; ear < 2; ++ear) {
            const float facing = ear == 0 ? -side : side;  // 1: straight into this ear
            gains[ear] = loud * (0.72f + 0.38f * facing);
            offsets[ear] = std::max(0.0f, -facing) * 0.00068f * rate;
            steps[ear] = filter_step(air * behind * (facing < 0.0f ? 1.0f + 0.78f * facing : 1.0f));
        }
        echo = 0.35f + 0.65f * clip.reach / (clip.reach + distance);
        echo *= loud > 0.0f ? 0.5f / std::max(loud, 0.35f) + 0.5f : 0.0f;
        echo *= loud;
    }
    if (!voice.begun) {
        voice.begun = true;
        for (std::size_t ear = 0; ear < 2; ++ear) {
            voice.ears[ear].gain = gains[ear];
            voice.ears[ear].offset = offsets[ear];
        }
    }
    const double pitch = voice.what.pitch;
    const float volume = voice.what.volume;
    const float glide = 1.0f / static_cast<float>(frames);
    for (std::size_t ear = 0; ear < 2; ++ear) {
        Ear& state = voice.ears[ear];
        const std::vector<float>& data = ear == 1 && !clip.right.empty() ? clip.right : clip.left;
        const float gain_step = (gains[ear] - state.gain) * glide;
        const float offset_step = (offsets[ear] - state.offset) * glide;
        double at = voice.at;
        for (std::size_t i = 0; i < frames; ++i, at += pitch) {
            const float heard = read(data, at - static_cast<double>(state.offset));
            state.low += (heard - state.low) * steps[ear];
            const float out = state.low * volume;
            dry[i * 2 + ear] += out * state.gain;
            wet[i] += out * echo * 0.5f;
            state.gain += gain_step;
            state.offset += offset_step;
        }
    }
    voice.at += pitch * static_cast<double>(frames);
}

void Mixer::add_loop(Loop& loop, std::span<float> dry) {
    const std::size_t frames = dry.size() / 2;
    constexpr float fade = 1.0f / (0.8f * rate);  // full to silent in 0.8 s
    for (std::size_t i = 0; i < frames; ++i) {
        const float goal = loop.clip == loop.next ? loop.wanted : 0.0f;
        loop.volume += std::clamp(goal - loop.volume, -fade, fade);
        if (loop.clip != loop.next && loop.volume <= 0.0f) {
            loop.clip = loop.next;
            loop.at = 0;
        }
        if (!loop.clip || loop.clip->left.empty()) {
            continue;
        }
        const std::vector<float>& right = loop.clip->right.empty() ? loop.clip->left : loop.clip->right;
        dry[i * 2] += loop.clip->left[loop.at] * loop.volume;
        dry[i * 2 + 1] += right[loop.at] * loop.volume;
        loop.at = (loop.at + 1) % loop.clip->left.size();
    }
}

// Eight delays that feed into each other, each losing a little every time round.
void Mixer::add_room(std::span<const float> wet, std::span<float> dry) {
    std::array<float, lines> keep{};
    for (std::size_t l = 0; l < lines; ++l) {
        if (delays_[l].empty()) {
            delays_[l].assign(room_lengths[l], 0.0f);
        }
        keep[l] = std::pow(0.001f, static_cast<float>(room_lengths[l]) / (std::max(now_.room.seconds, 0.05f) * rate));
    }
    const float step = 1.0f - now_.room.damping * 0.85f;
    for (std::size_t i = 0; i < wet.size(); ++i) {
        std::array<float, lines> heard{};
        float sum = 0.0f;
        for (std::size_t l = 0; l < lines; ++l) {
            delay_low_[l] += (delays_[l][delay_at_[l]] - delay_low_[l]) * step;
            heard[l] = delay_low_[l] * keep[l];
            sum += heard[l];
        }
        sum *= 2.0f / static_cast<float>(lines);
        float left = 0.0f;
        float right = 0.0f;
        for (std::size_t l = 0; l < lines; ++l) {
            // The tiny number keeps values from getting so small that they slow the CPU.
            delays_[l][delay_at_[l]] = heard[l] - sum + wet[i] + 1e-18f;
            delay_at_[l] = (delay_at_[l] + 1) % room_lengths[l];
            (l % 2 == 0 ? left : right) += (l & 2 ? -heard[l] : heard[l]);
        }
        dry[i * 2] += left * now_.room.loudness;
        dry[i * 2 + 1] += right * now_.room.loudness;
    }
}

void Mixer::mix(std::span<float> out) {
    std::fill(out.begin(), out.end(), 0.0f);
    {
        const std::scoped_lock lock(mutex_);
        std::swap(now_.plays, orders_.plays);
        orders_.plays.clear();
        now_.loops = orders_.loops;
        now_.loop_volumes = orders_.loop_volumes;
        now_.listener = orders_.listener;
        now_.room = orders_.room;
        now_.volume = orders_.volume;
        now_.muffled = orders_.muffled;
        now_.stop = std::exchange(orders_.stop, false);
    }
    const std::size_t frames = out.size() / 2;
    if (frames == 0) {
        return;
    }
    if (now_.stop) {
        voices_.clear();
    }
    for (const Play& what : now_.plays) {
        if (voices_.size() >= max_voices) {
            voices_.erase(voices_.begin());  // the oldest is the least missed
        }
        Voice voice;
        voice.what = what;
        voice.at = -static_cast<double>(what.delay) * rate * what.pitch;
        voices_.push_back(voice);
    }
    wet_.assign(frames, 0.0f);
    for (Voice& voice : voices_) {
        add_voice(voice, out, wet_);
    }
    std::erase_if(voices_, [](const Voice& v) { return v.at > static_cast<double>(v.what.clip->left.size()) + 64.0; });
    for (std::size_t i = 0; i < loop_count; ++i) {
        loops_[i].next = now_.loops[i];
        loops_[i].wanted = now_.loop_volumes[i];
        add_loop(loops_[i], out);
    }
    add_room(wet_, out);

    for (std::size_t i = 0; i < frames; ++i) {
        volume_ += (now_.volume - volume_) * 0.0008f;
        muffled_ += (now_.muffled - muffled_) * 0.0003f;
        const float step = filter_step(20000.0f * std::pow(0.02f, muffled_));
        std::array<float, 2> v{out[i * 2], out[i * 2 + 1]};
        if (muffled_ > 0.01f) {
            for (std::size_t ear = 0; ear < 2; ++ear) {
                muffle_[ear] += (v[ear] - muffle_[ear]) * step;
                muffle_[ear + 2] += (muffle_[ear] - muffle_[ear + 2]) * step;
                v[ear] = muffle_[ear + 2];
            }
        } else {
            muffle_ = {v[0], v[1], v[0], v[1]};
        }
        // Loud moments push everything down for an instant instead of crackling.
        const float peak = std::max(std::abs(v[0]), std::abs(v[1]));
        const float allowed = peak > 0.9f ? 0.9f / peak : 1.0f;
        pressed_ = allowed < pressed_ ? allowed : pressed_ + (allowed - pressed_) * 0.00012f;
        out[i * 2] = v[0] * pressed_ * volume_;
        out[i * 2 + 1] = v[1] * pressed_ * volume_;
    }
}

}  // namespace audio
