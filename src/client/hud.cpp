#include "client/hud.hpp"

#include <algorithm>
#include <cmath>

#include "client/scene.hpp"

namespace client {
namespace {

using render::Color;
using render::Overlay;

constexpr Color white{0.95f, 0.97f, 1.0f, 1.0f};
constexpr Color dim{0.65f, 0.70f, 0.78f, 1.0f};
constexpr Color panel{0.02f, 0.03f, 0.05f, 0.55f};

// Sizes below are for a 720-pixel-high window and scale with it.
float unit(render::Size size) { return static_cast<float>(size.height) / 720.0f; }

Color color_of(sim::PlayerId id) {
    // Lightened, so small text stays readable on dark panels.
    const math::Vec3 c = math::lerp(player_color(id), {1, 1, 1}, 0.3f);
    return {c.x, c.y, c.z, 1.0f};
}

void centered(Overlay& overlay, render::Size size, float y, float scale, const std::string& text,
              Color color) {
    const float x = (static_cast<float>(size.width) - Overlay::text_width(text, scale)) / 2;
    overlay.text(x, y, scale, text, color);
}

std::string seconds_text(int ticks) {
    return std::to_string((ticks + sim::ticks_per_second - 1) / sim::ticks_per_second);
}

}  // namespace

void Hud::on_hit(const sim::HitEvent& hit, sim::PlayerId self, const NameLookup& name_of) {
    if (hit.attacker == self) {
        hit_marker_ = hit.eliminated ? 0.45f : 0.18f;
        marker_is_kill_ = hit.eliminated;
    }
    if (hit.victim == self) {
        damage_flash_ = 0.35f;
        if (hit.eliminated) {
            eliminated_by_ = name_of(hit.attacker);
        }
    }
    if (hit.eliminated) {
        feed_.push_back(
            {hit.attacker, hit.victim, name_of(hit.attacker), name_of(hit.victim), 5.0f});
        if (feed_.size() > 5) {
            feed_.pop_front();
        }
    }
}

void Hud::update(float seconds) {
    hit_marker_ = std::max(0.0f, hit_marker_ - seconds);
    damage_flash_ = std::max(0.0f, damage_flash_ - seconds);
    for (FeedLine& line : feed_) {
        line.seconds_left -= seconds;
    }
    std::erase_if(feed_, [](const FeedLine& line) { return line.seconds_left <= 0.0f; });
}

void Hud::draw(Overlay& overlay, render::Size size, const sim::Snapshot& snapshot,
               sim::PlayerId self, const NameLookup& name_of, bool cursor_captured) const {
    const float u = unit(size);
    const auto width = static_cast<float>(size.width);
    const auto height = static_cast<float>(size.height);
    const float middle_x = width / 2;
    const float middle_y = height / 2;

    const auto me = std::find_if(snapshot.players.begin(), snapshot.players.end(),
                                 [&](const sim::PlayerState& p) { return p.id == self; });
    const int health = me != snapshot.players.end() ? me->health : 0;

    if (damage_flash_ > 0.0f) {
        overlay.rectangle(0, 0, width, height, {0.9f, 0.05f, 0.05f, damage_flash_});
    }

    if (health > 0 && snapshot.phase != sim::Phase::finished) {
        // Crosshair with a gap in the middle.
        const float gap = 5 * u;
        const float arm = 8 * u;
        const float thick = 2 * u;
        overlay.rectangle(middle_x - gap - arm, middle_y - thick / 2, arm, thick, white);
        overlay.rectangle(middle_x + gap, middle_y - thick / 2, arm, thick, white);
        overlay.rectangle(middle_x - thick / 2, middle_y - gap - arm, thick, arm, white);
        overlay.rectangle(middle_x - thick / 2, middle_y + gap, thick, arm, white);

        const float fraction = static_cast<float>(health) / sim::max_health;
        const Color bar{1.0f - fraction * 0.75f, 0.25f + fraction * 0.55f, 0.30f, 1.0f};
        const float bar_y = height - 52 * u;
        overlay.rectangle(24 * u, bar_y - 8 * u, 316 * u, 40 * u, panel);
        overlay.rectangle(32 * u, bar_y, 220 * u, 24 * u, {0.15f, 0.17f, 0.22f, 0.9f});
        overlay.rectangle(32 * u, bar_y, 220 * u * fraction, 24 * u, bar);
        overlay.text(264 * u, bar_y + 1.5f * u, 3 * u, std::to_string(health), white);
    }
    if (hit_marker_ > 0.0f) {
        const Color color = marker_is_kill_ ? Color{1.0f, 0.25f, 0.2f, 1.0f} : white;
        for (int step = 4; step < 10; ++step) {
            const float d = static_cast<float>(step) * 2 * u;
            for (const float sx : {-1.0f, 1.0f}) {
                for (const float sy : {-1.0f, 1.0f}) {
                    overlay.rectangle(middle_x + sx * d - u, middle_y + sy * d - u, 2 * u, 2 * u,
                                      color);
                }
            }
        }
    }

    // Scores, best first.
    std::vector<sim::PlayerState> ranking = snapshot.players;
    std::sort(ranking.begin(), ranking.end(), [](const auto& a, const auto& b) {
        return a.kills != b.kills ? a.kills > b.kills
               : a.deaths != b.deaths ? a.deaths < b.deaths
                                      : a.id < b.id;
    });
    overlay.rectangle(16 * u, 16 * u, 316 * u, (30 + 22 * ranking.size()) * u, panel);
    overlay.text(26 * u, 26 * u, 1.5f * u, "PLAYER", dim);
    overlay.text(228 * u, 26 * u, 1.5f * u, "KILLS", dim);
    overlay.text(286 * u, 26 * u, 1.5f * u, "OUT", dim);
    float row = 44 * u;
    for (const sim::PlayerState& player : ranking) {
        if (player.id == self) {
            overlay.rectangle(20 * u, row - 3 * u, 308 * u, 20 * u, {1, 1, 1, 0.12f});
        }
        overlay.text(26 * u, row, 2 * u, name_of(player.id), color_of(player.id));
        overlay.text(240 * u, row, 2 * u, std::to_string(player.kills), white);
        overlay.text(290 * u, row, 2 * u, std::to_string(player.deaths), white);
        row += 22 * u;
    }

    float feed_y = 22 * u;
    for (const FeedLine& line : feed_) {
        const float scale = 2 * u;
        const std::string verb = " ELIMINATED ";
        const float total =
            Overlay::text_width(line.attacker_name + verb + line.victim_name, scale);
        float x = width - total - 26 * u;
        overlay.rectangle(x - 6 * u, feed_y - 4 * u, total + 12 * u, 22 * u, panel);
        overlay.text(x, feed_y, scale, line.attacker_name, color_of(line.attacker));
        x += static_cast<float>(line.attacker_name.size()) * Overlay::glyph_advance * scale;
        overlay.text(x, feed_y, scale, verb, dim);
        x += static_cast<float>(verb.size()) * Overlay::glyph_advance * scale;
        overlay.text(x, feed_y, scale, line.victim_name, color_of(line.victim));
        feed_y += 26 * u;
    }

    if (snapshot.phase == sim::Phase::finished) {
        const bool won = snapshot.winner == self;
        overlay.rectangle(0, middle_y - 90 * u, width, 150 * u, {0.02f, 0.03f, 0.05f, 0.75f});
        centered(overlay, size, middle_y - 64 * u, 8 * u,
                 won ? "YOU WIN" : name_of(snapshot.winner) + " WINS", color_of(snapshot.winner));
        centered(overlay, size, middle_y + 20 * u, 2.5f * u,
                 "NEXT MATCH IN " + seconds_text(snapshot.phase_ticks), white);
    } else {
        centered(overlay, size, 24 * u, 2.5f * u,
                 snapshot.phase == sim::Phase::waiting
                     ? "WAITING FOR ANOTHER PLAYER"
                     : "FIRST TO " + std::to_string(sim::kills_to_win),
                 white);
        if (me != snapshot.players.end() && health == 0) {
            overlay.rectangle(0, middle_y - 60 * u, width, 110 * u, {0.25f, 0.02f, 0.02f, 0.6f});
            centered(overlay, size, middle_y - 40 * u, 5 * u,
                     eliminated_by_.empty() ? "ELIMINATED" : "ELIMINATED BY " + eliminated_by_,
                     white);
            centered(overlay, size, middle_y + 18 * u, 2.5f * u,
                     "BACK IN " + seconds_text(me->respawn_ticks), white);
        }
    }
    if (!cursor_captured) {
        overlay.rectangle(0, height - 150 * u, width, 74 * u, {0.02f, 0.03f, 0.05f, 0.75f});
        centered(overlay, size, height - 138 * u, 3.5f * u, "CLICK TO PLAY", white);
        centered(overlay, size, height - 102 * u, 2 * u,
                 "WASD MOVE   SPACE JUMP   MOUSE AIM AND FIRE   ESC FREE CURSOR", dim);
    }
}

void Hud::draw_message(Overlay& overlay, render::Size size, const std::string& title,
                       const std::vector<std::string>& lines) {
    const float u = unit(size);
    overlay.rectangle(0, 0, static_cast<float>(size.width), static_cast<float>(size.height),
                      {0.02f, 0.03f, 0.05f, 0.8f});
    float y = static_cast<float>(size.height) * 0.36f;
    centered(overlay, size, y, 6 * u, title, white);
    y += 70 * u;
    for (const std::string& line : lines) {
        centered(overlay, size, y, 2.5f * u, line, dim);
        y += 30 * u;
    }
}

}  // namespace client
