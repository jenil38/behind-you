#include "title_face.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace render::title_face {
namespace {

// All measures are in line heights.
constexpr float cap_top = 0.17f;
constexpr float cap_height = 0.62f;
constexpr float broad = 0.041f;  // half as wide as a stroke that goes down
constexpr float thin = 0.020f;   // and one that goes across
constexpr float gap = 0.052f;    // between two letters
constexpr float space = 0.19f;

struct Glyph {
    char c;
    float width;  // between the middles of the outer strokes
    // Strokes on a grid of 4 by 8, two digits for a point: "0008" goes from the top left
    // corner to the bottom left one. A stroke behind a star ends in a point.
    std::string_view strokes;
};
constexpr float usual = 0.225f;
constexpr Glyph glyphs[] = {
    {'A', 0.250f, "2008 2048 1535"},
    {'B', usual, "0008 003041433404 3445473808"},
    {'C', usual, "4130100107183847"},
    {'D', usual, "0008 002042462808"},
    {'E', 0.190f, "0008 0040 0434 0848"},
    {'F', 0.190f, "*0009 0040 0434"},
    {'G', usual, "41301001071838474424"},
    {'H', usual, "0008 *4049 0444"},
    {'I', 0.0f, "0008"},
    {'J', 0.190f, "404738180706"},
    {'K', usual, "0008 4004 *1349"},
    {'L', 0.180f, "0008 0848"},
    {'M', 0.310f, "0008 0025 2540 4048"},
    {'N', 0.235f, "*0009 0048 4048"},
    {'O', usual, "103041473818070110"},
    {'P', usual, "*0009 003041443505"},
    {'Q', usual, "103041473818070110 *2649"},
    {'R', usual, "0008 003041433404 *2449"},
    {'S', 0.215f, "413010010314344547381807"},
    {'T', 0.230f, "0040 *2029"},
    {'U', usual, "000718384740"},
    {'V', 0.245f, "0028 4028"},
    {'W', 0.340f, "0018 2318 2338 4038"},
    {'X', 0.235f, "0048 4008"},
    {'Y', 0.240f, "0024 4024 *2429"},
    {'Z', 0.215f, "0040 4008 0848"},
    {'0', 0.210f, "103041473818070110"},
    {'1', 0.090f, "024048"},
    {'2', 0.205f, "01103041430848"},
    {'3', 0.205f, "0110304143344547381807 1434"},
    {'4', 0.215f, "300646 *3039"},
    {'5', 0.205f, "400004344547381807"},
    {'6', 0.210f, "4130100107183847453404"},
    {'7', 0.200f, "0040 *4019"},
    {'8', 0.210f, "103041433414030110 1405071838474534"},
    {'9', 0.210f, "0718384741301001031444"},
    {'.', 0.0f, "0708"},
    {',', 0.0f, "*0709"},
    {':', 0.0f, "0203 0607"},
    {'!', 0.0f, "0005 0708"},
    {'?', 0.200f, "01103041432425 2728"},
    {'\'', 0.0f, "*0002"},
    {'-', 0.120f, "0444"},
    {'+', 0.180f, "2226 0444"},
    {'/', 0.180f, "4008"},
};

const Glyph* find(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    const auto found = std::find_if(std::begin(glyphs), std::end(glyphs), [&](const Glyph& g) { return g.c == c; });
    return found == std::end(glyphs) ? nullptr : &*found;
}

struct Spot {
    float x, y;
};
struct Stroke {
    Spot from, to;
    bool pointed = false;
};
std::vector<Stroke> strokes_of(const Glyph& glyph) {
    std::vector<Stroke> out;
    std::string_view rest = glyph.strokes;
    while (!rest.empty()) {
        const std::size_t end = std::min(rest.find(' '), rest.size());
        std::string_view points = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        const bool pointed = points.front() == '*';
        points.remove_prefix(pointed ? 1 : 0);
        const auto at = [&](std::size_t i) {
            return Spot{broad + glyph.width * static_cast<float>(points[i] - '0') / 4.0f, cap_top + cap_height * static_cast<float>(points[i + 1] - '0') / 8.0f};
        };
        for (std::size_t i = 0; i + 3 < points.size(); i += 2) {
            out.push_back({at(i), at(i + 2), pointed});
        }
    }
    return out;
}

// Smooth random values between 0 and 1, the same ones every time.
float noise(float x, float y) {
    const auto value = [](int ix, int iy) {
        std::uint32_t h = static_cast<std::uint32_t>(ix) * 374761393u + static_cast<std::uint32_t>(iy) * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
    };
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const float tx = (x - fx) * (x - fx) * (3 - 2 * (x - fx));
    const float ty = (y - fy) * (y - fy) * (3 - 2 * (y - fy));
    return std::lerp(std::lerp(value(ix, iy), value(ix + 1, iy), tx), std::lerp(value(ix, iy + 1), value(ix + 1, iy + 1), tx), ty);
}

}  // namespace

float advance(char c) {
    const Glyph* glyph = find(c);
    return glyph ? glyph->width + 2 * broad + gap : space;
}

std::vector<std::uint8_t> draw(char c, int pixels, int left, int top, int width, int height) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);
    const Glyph* glyph = find(c);
    if (!glyph) {
        return out;
    }
    const auto line = static_cast<float>(pixels);
    constexpr float far_away = 1.0f;
    constexpr float margin = 0.03f;
    std::vector<float> distance(out.size(), far_away);
    const auto place = [&](int x, int y) {
        return Spot{(static_cast<float>(x - left) + 0.5f) / line, (static_cast<float>(y - top) + 0.5f) / line};
    };
    for (const Stroke& s : strokes_of(*glyph)) {
        const float dx = s.to.x - s.from.x;
        const float dy = s.to.y - s.from.y;
        const float length = std::hypot(dx, dy);
        const float down = std::abs(dy) / length;
        // A knife in the right hand cuts deeper from the left to the right.
        const float leaning = down < 0.98f && dx * dy < 0 ? 0.70f : 1.0f;
        const float half = std::lerp(thin, broad, down * down) * leaning;
        const float around = broad * 1.2f + margin;
        const int x0 = std::max(left + static_cast<int>((std::min(s.from.x, s.to.x) - around) * line), 0);
        const int x1 = std::min(left + static_cast<int>((std::max(s.from.x, s.to.x) + around) * line) + 1, width);
        const int y0 = std::max(top + static_cast<int>((std::min(s.from.y, s.to.y) - around) * line), 0);
        const int y1 = std::min(top + static_cast<int>((std::max(s.from.y, s.to.y) + around) * line) + 1, height);
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const Spot p = place(x, y);
                const float along = ((p.x - s.from.x) * dx + (p.y - s.from.y) * dy) / length;
                const float aside = std::abs((p.x - s.from.x) * dy - (p.y - s.from.y) * dx) / length;
                float wide = half * std::lerp(1.0f, 1.12f - 0.24f * std::clamp((p.y - cap_top) / cap_height, 0.0f, 1.0f), down);
                if (s.pointed) {
                    wide *= std::clamp((length - along) / (0.42f * length), 0.0f, 1.0f);
                }
                const float past = std::max(-along, along - length) - (s.pointed ? 0.0f : thin);
                float& d = distance[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
                d = std::min(d, std::max(aside - wide, past));
            }
        }
    }

    // Wear and tear. Small letters stay clean, or they could not be read.
    const float worn = std::clamp((line - 30.0f) / 70.0f, 0.0f, 1.0f);
    const float shift = 3.7f * static_cast<float>(c >= 'a' ? c - 'a' + 'A' : c);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
            float d = distance[i];
            if (d > margin) {
                continue;
            }
            const Spot p = place(x, y);
            d += worn * (0.013f * (noise(p.x * 15 + shift, p.y * 15) - 0.5f) + 0.008f * (noise(p.x * 47 + shift, p.y * 47) - 0.5f));
            // Where paint has come off, more of it in some places than in others.
            const float bare = 0.97f - 0.30f * worn * noise(p.x * 6 + shift + 9, p.y * 6);
            d = std::max(d, (noise(p.x * 40 + shift + 5, p.y * 40) - bare) / 40.0f);
            // Long scratches, all in one direction.
            const float across = p.x * 0.93f + p.y * 0.36f;
            const float along = p.y * 0.93f - p.x * 0.36f;
            d = std::max(d, (noise(across * 64 + shift, along * 2.6f) - (1.0f - 0.115f * worn)) / 64.0f);
            out[i] = static_cast<std::uint8_t>(std::clamp(0.5f - d * line, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    }
    return out;
}

}  // namespace render::title_face
