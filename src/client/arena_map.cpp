#include "arena_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "client/hud.hpp"
#include "client/plan.hpp"

namespace client {
namespace {

using math::Vec3;
using render::Color;
using render::Overlay;
using Align = Overlay::Align;

// The region is laid out on a sheet of this size.
constexpr float sheet_width = 1140.0f;
constexpr float sheet_height = 800.0f;
constexpr float metre = 3.1f;

struct Pin {
    float x, y;
};
constexpr std::array pins{Pin{212, 575}, Pin{400, 235}, Pin{650, 590}, Pin{905, 285}};

float coast(float y) { return 92 + 26 * std::sin(y * 0.011f + 0.6f) + 13 * std::sin(y * 0.031f) + 5 * std::sin(y * 0.083f + 1.0f); }
float river(float x) { return 730 - 0.13f * (x - 90) - 34 * std::sin(x * 0.0085f) - 12 * std::sin(x * 0.027f + 1.0f); }

std::string size_of(const sim::Level& level) {
    return std::to_string(static_cast<int>(level.high.x - level.low.x)) + " x " + std::to_string(static_cast<int>(level.high.z - level.low.z)) + " m";
}

}  // namespace

void draw_region(Overlay& draw, Ui& ui, float x, float y, float width, float height, float time, float seconds, MapLamp& lamp, int& chosen) {
    const float k = std::min(width / sheet_width, height / sheet_height);
    const auto px = [&](float sx) { return x + sx * k; };
    const auto py = [&](float sy) { return y + sy * k; };
    const float w = sheet_width * k;
    const float h = sheet_height * k;
    draw.rectangle(x - 8 * k, y - 8 * k, w + 16 * k, h + 16 * k, {0.01f, 0.015f, 0.015f, 0.9f}, 2 * k);
    draw.rectangle(x, y, w, h, {0.20f, 0.235f, 0.20f, 1});
    // The desert begins where the hills end.
    for (int i = 0; i < 14; ++i) {
        const float from = 640 + 20.0f * static_cast<float>(i);
        draw.rectangle(px(from), y, w - from * k, h, {0.50f, 0.39f, 0.24f, 0.10f}, 0);
    }

    // The sea, with lighter water along the shore.
    constexpr int rows = 100;
    const float row = sheet_height / rows;
    for (int i = 0; i < rows; ++i) {
        const float at = row * static_cast<float>(i);
        const float edge = coast(at + row / 2);
        draw.rectangle(x, py(at), edge * k, row * k + 1, {0.15f, 0.30f, 0.37f, 1});
        draw.rectangle(x, py(at), (edge - 14) * k, row * k + 1, {0.105f, 0.23f, 0.30f, 1});
        draw.rectangle(x, py(at), std::max(edge - 46, 0.0f) * k, row * k + 1, {0.07f, 0.17f, 0.24f, 1});
    }
    // Lines of equal height around the hills.
    struct Hill {
        float x, y, size;
        int rings;
    };
    for (const Hill& hill : {Hill{560, 95, 92, 4}, Hill{250, 385, 62, 3}, Hill{505, 420, 78, 4}, Hill{1010, 640, 104, 5}, Hill{800, 735, 56, 3}, Hill{690, 330, 48, 3}, Hill{1085, 60, 60, 3}}) {
        for (int ring = 0; ring < hill.rings; ++ring) {
            const float size = hill.size * (1.0f - 0.21f * static_cast<float>(ring));
            constexpr int pieces = 28;
            const auto at = [&](int i) {
                const float a = 2 * math::pi * static_cast<float>(i % pieces) / pieces;
                const float r = size * (1.0f + 0.13f * std::sin(a * 3 + hill.x) + 0.07f * std::sin(a * 5 + hill.y));
                return Pin{px(hill.x + r * 1.25f * std::cos(a)), py(hill.y + r * std::sin(a))};
            };
            for (int i = 0; i < pieces; ++i) {
                const Pin a = at(i);
                const Pin b = at(i + 1);
                draw.line(a.x, a.y, b.x, b.y, 1.6f * k, {0.10f, 0.09f, 0.05f, 0.30f});
            }
        }
    }
    // The river.
    for (float sx = 1140; sx > 104; sx -= 14) {
        const float next = std::max(sx - 14, coast(river(104)) - 6);
        draw.line(px(sx), py(river(sx)), px(next), py(river(next)), (6.0f + (1140 - sx) * 0.010f) * k, {0.13f, 0.27f, 0.34f, 1});
    }
    // Squares of the grid.
    for (float s = 95; s < sheet_width; s += 95) {
        draw.rectangle(px(s), y, std::max(1.0f, k), h, {1, 1, 1, 0.055f});
        if (s < sheet_height) draw.rectangle(x, py(s), w, std::max(1.0f, k), {1, 1, 1, 0.055f});
    }
    // The way from one to the next.
    for (std::size_t i = 1; i < pins.size(); ++i) {
        const Pin a = pins[i - 1];
        const Pin b = pins[i];
        const float length = std::hypot(b.x - a.x, b.y - a.y);
        const float bend = (i % 2 ? 1.0f : -1.0f) * 42;
        const auto at = [&](float t) {
            const float off = bend * std::sin(math::pi * t);
            return Pin{px(a.x + (b.x - a.x) * t - (b.y - a.y) / length * off), py(a.y + (b.y - a.y) * t + (b.x - a.x) / length * off)};
        };
        for (float s = 0; s < length; s += 17) {
            const Pin p = at(s / length);
            const Pin q = at(std::min((s + 9) / length, 1.0f));
            draw.line(p.x, p.y, q.x, q.y, 6.0f * k, {0.05f, 0.05f, 0.04f, 0.45f});
            draw.line(p.x, p.y, q.x, q.y, 3.6f * k, {0.98f, 0.93f, 0.78f, 0.95f});
        }
    }

    // Night, and one lamp.
    const Pin wanted = pins[std::min(static_cast<std::size_t>(std::max(chosen, 0)), pins.size() - 1)];
    const float follow = lamp.x < 0 ? 1.0f : 1.0f - std::exp(-5.0f * seconds);
    lamp.x += (wanted.x - lamp.x) * follow;
    lamp.y += (wanted.y - lamp.y) * follow;
    const float flicker = 1.0f + 0.012f * std::sin(time * 9.0f) * std::sin(time * 2.3f);
    draw.dusk(x, y, w, h, px(lamp.x), py(lamp.y), 560 * k * flicker, {0.006f, 0.011f, 0.016f, 0.82f});

    const auto levels = sim::levels();
    for (std::size_t i = 0; i < std::min(levels.size(), pins.size()); ++i) {
        const sim::Level& level = levels[i];
        const float across = (level.high.x - level.low.x) * metre;
        const float deep = (level.high.z - level.low.z) * metre;
        const float left = px(pins[i].x - across / 2);
        const float top = py(pins[i].y - deep / 2);
        const Ui::Touch touch = ui.area(left - 14 * k, top - 14 * k, (across + 28) * k, (deep + 74) * k);
        if (touch.clicked) {
            chosen = static_cast<int>(i);
        }
        const bool picked = chosen == static_cast<int>(i);
        draw.rectangle(left - 10 * k + 5 * k, top - 10 * k + 7 * k, (across + 20) * k, (deep + 20) * k, {0, 0, 0, 0.45f}, 2 * k, 7 * k);
        draw.rectangle(left - 10 * k, top - 10 * k, (across + 20) * k, (deep + 20) * k, {0.045f, 0.056f, 0.06f, 1}, 2 * k);
        draw_plan(draw, level, Plan::whole(level, left, top, across * k, deep * k), arena_info(static_cast<int>(i)).ground);
        if (!picked) {
            draw.rectangle(left - 10 * k, top - 10 * k, (across + 20) * k, (deep + 20) * k, {0.012f, 0.018f, 0.022f, touch.hovered ? 0.18f : 0.56f}, 2 * k);
        }
        if (picked || touch.hovered) {
            const float grow = picked ? 3 + 2.0f * std::sin(time * 4.0f) : 0.0f;
            draw.outline(left - (13 + grow) * k, top - (13 + grow) * k, (across + 26 + 2 * grow) * k, (deep + 26 + 2 * grow) * k, 4 * k,
                         picked ? ink::amber : ink::faded(ink::white, 0.8f), 3 * k);
        }
        // Its number and its name.
        const std::string name = level.name;
        const float letters = 34 * k;
        const float text = draw.text_width(letters, name);
        const float plate = text + 74 * k;
        const float plate_x = px(pins[i].x) - plate / 2;
        const float plate_y = top + (deep + 16) * k;
        draw.rectangle(plate_x, plate_y, plate, 46 * k, picked ? ink::amber : Color{0.03f, 0.04f, 0.045f, 0.94f}, 3 * k);
        draw.rectangle(plate_x + 5 * k, plate_y + 5 * k, 36 * k, 36 * k, picked ? Color{0.10f, 0.08f, 0.04f, 1} : Color{0.70f, 0.52f, 0.22f, 1}, 2 * k);
        draw.text(plate_x + 23 * k, plate_y + 7 * k, 32 * k, std::to_string(i + 1), picked ? ink::amber : Color{0.08f, 0.06f, 0.03f, 1}, Align::center);
        draw.text(plate_x + 52 * k, plate_y + 6 * k, letters, name, picked ? Color{0.08f, 0.06f, 0.03f, 1} : touch.hovered ? ink::white : ink::dim);
    }

    // North, and how long 50 metres are for the arenas.
    const float nx = px(sheet_width - 52);
    const float ny = py(sheet_height - 74);
    draw.arc(nx, ny, 30 * k, 3 * k, {0.80f, 0.80f, 0.72f, 0.75f});
    draw.line(nx, ny + 17 * k, nx, ny - 17 * k, 5 * k, {0.80f, 0.80f, 0.72f, 0.85f});
    draw.line(nx, ny - 17 * k, nx - 8 * k, ny - 5 * k, 5 * k, {0.80f, 0.80f, 0.72f, 0.85f});
    draw.line(nx, ny - 17 * k, nx + 8 * k, ny - 5 * k, 5 * k, {0.80f, 0.80f, 0.72f, 0.85f});
    draw.text(nx, ny - 66 * k, 32 * k, "N", {0.80f, 0.80f, 0.72f, 0.9f}, Align::center);
    const float bar = 50 * metre * k;
    draw.rectangle(px(sheet_width - 120) - bar, py(sheet_height - 34), bar, 6 * k, {0.80f, 0.80f, 0.72f, 0.8f});
    draw.text(px(sheet_width - 120) - bar / 2, py(sheet_height - 66), 27 * k, "50 m", {0.80f, 0.80f, 0.72f, 0.9f}, Align::center);
}

void draw_arena_card(Overlay& draw, float x, float y, float width, float u, int index) {
    const sim::Level& level = sim::levels()[static_cast<std::size_t>(index)];
    const ArenaInfo& info = arena_info(index);
    draw.text(x, y - 4 * u, 28 * u, std::string("ARENA ") + std::to_string(index + 1) + "   " + info.where, ink::amber);
    ink::title(draw, x - 3 * u, y + 18 * u, 88 * u, level.name, ink::white);

    // The plan, as large as the space allows.
    const float top = y + 112 * u;
    const float tall = 268 * u;
    ink::plate(draw, x, top, width, tall, u, 0.85f, true);
    const Plan plan = Plan::whole(level, x + 14 * u, top + 14 * u, width - 28 * u, tall - 28 * u);
    draw_plan(draw, level, plan, info.ground);
    const auto dot = [&](Vec3 at, Color color, float size) {
        draw.diamond(plan.across(at), plan.down(at), (size + 3) * u, {0, 0, 0, 0.75f});
        draw.diamond(plan.across(at), plan.down(at), size * u, color);
    };
    for (const Vec3 spot : level.job_spots) dot(spot, ink::amber, 9);
    if (level.job == sim::JobKind::carry) dot(level.delivery, ink::white, 9);
    if (!level.boss) dot(level.exit, ink::green, 9);
    Vec3 start;
    for (const Vec3 p : level.player_spawns) start += p * (1.0f / static_cast<float>(level.player_spawns.size()));
    draw.rectangle(plan.across(start) - 9 * u, plan.down(start) - 9 * u, 18 * u, 18 * u, {0, 0, 0, 0.75f}, 9 * u);
    draw.rectangle(plan.across(start) - 6 * u, plan.down(start) - 6 * u, 12 * u, 12 * u, {0.35f, 0.78f, 1.0f, 1}, 6 * u);

    float line = top + tall + 12 * u;
    // What the marks mean.
    float at = x;
    const auto legend = [&](Color color, const char* words) {
        draw.diamond(at + 8 * u, line + 14 * u, 7 * u, color);
        at += (22 * u) + draw.text(at + 22 * u, line, 25 * u, words, ink::dim) + 22 * u;
    };
    legend({0.35f, 0.78f, 1.0f, 1}, "Start");
    legend(ink::amber, "Job");
    if (level.job == sim::JobKind::carry) legend(ink::white, "Generator");
    if (!level.boss) legend(ink::green, "Exit");
    line += 40 * u;

    const auto fact = [&](const char* label, const std::string& value) {
        draw.text(x, line, 27 * u, label, ink::dim);
        draw.text(x + 130 * u, line, 27 * u, value, ink::white);
        line += 33 * u;
    };
    fact("Goal", level.goal);
    fact("Monsters", info.monsters);
    fact("Light", info.light);
    fact("Size", size_of(level));
    draw.text(x, line, 27 * u, "Danger", ink::dim);
    for (int i = 0; i < 4; ++i) {
        const bool on = i <= level.danger + (level.boss ? 1 : 0);
        draw.rectangle(x + (130 + 34 * static_cast<float>(i)) * u, line + 8 * u, 28 * u, 13 * u, on ? ink::red : Color{1, 1, 1, 0.16f}, 1.5f * u);
    }
}

}  // namespace client
