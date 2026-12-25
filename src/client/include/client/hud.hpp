#pragma once

#include <deque>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "client/stage.hpp"
#include "render/overlay.hpp"
#include "sim/world.hpp"

namespace client {

struct Plan;

// Colours of the screen texts.
namespace ink {
inline constexpr render::Color white{0.94f, 0.95f, 0.92f, 1.0f};
inline constexpr render::Color dim{0.68f, 0.70f, 0.68f, 1.0f};
inline constexpr render::Color amber{1.0f, 0.74f, 0.28f, 1.0f};
inline constexpr render::Color red{1.0f, 0.24f, 0.17f, 1.0f};
inline constexpr render::Color green{0.50f, 0.92f, 0.50f, 1.0f};
inline render::Color faded(render::Color c, float share) { return {c.r, c.g, c.b, c.a * share}; }
render::Color of_player(sim::PlayerId id);
// Text with a shadow, readable on any background. Returns its width.
float write(render::Overlay& overlay, float x, float y, float height, std::string_view words, render::Color color,
            render::Overlay::Align align = render::Overlay::Align::left, render::Overlay::Face face = render::Overlay::Face::condensed);
// The same in the lettering of the titles.
float title(render::Overlay& overlay, float x, float y, float height, std::string_view words, render::Color color,
            render::Overlay::Align align = render::Overlay::Align::left);
// The dark plate that everything on the screen is written on. Important ones are
// `marked`: they get brackets at two corners. `u` is a pixel on a screen 1080 high.
void plate(render::Overlay& overlay, float x, float y, float width, float height, float u, float strength = 0.66f, bool marked = false);
// Smoothly from 0 to 1 while x goes from one value to the other.
float ease(float from, float to, float x);
}  // namespace ink

// Everything written over the picture while playing: where to go, who needs help,
// and above all who is being hunted.
class Hud {
public:
    struct Input {
        const sim::Snapshot& view;
        std::span<const sim::Event> events;
        sim::PlayerId me = sim::no_player;
        std::function<std::string(sim::PlayerId)> name_of;
        const Stage& stage;
        render::Size size;
        float seconds = 0.0f;
        bool playing = true;      // the mouse belongs to the game
        std::string invitation;   // how friends can join, while there is still room
        const KillCam* kill_cam = nullptr;
    };
    void draw(render::Overlay& overlay, const Input& input);
    void open_map(bool open) { map_open_ = open; }

    // A full screen for the time before a level can be seen. `texts` fades what is
    // written there, to make room for a menu.
    static void draw_loading(render::Overlay& overlay, render::Size size, int level, float progress, float time, float texts = 1.0f);

private:
    struct Alarm {
        math::Vec3 position;
        sim::PlayerId from = sim::no_player;
        float age = 0.0f;
    };
    struct Line {
        std::string text;
        render::Color color;
        float age = 0.0f;
    };
    struct Frame;

    void notice(const Input& input);
    void everything(const Frame& f);
    void kill_card(const Frame& f, const KillCam& cam);
    void markers(const Frame& f);
    void middle(const Frame& f);
    void corners(const Frame& f);
    void map_marks(const Frame& f, const Plan& plan, float size) const;
    void big_map(const Frame& f);
    void boss_bar(const Frame& f);
    void banners(const Frame& f);
    static void team_table(const Frame& f, float y);

    std::vector<Alarm> alarms_;
    std::vector<Alarm> pings_;  // places that were marked, one for each player
    std::deque<Line> lines_;
    std::vector<sim::PlayerStatus> team_;
    sim::Phase phase_ = sim::Phase::waiting;
    float phase_age_ = 0.0f;
    float hit_ = 0.0f;
    float kill_ = 0.0f;
    float warned_ = 0.0f;
    float health_ = 100.0f;
    float time_ = 0.0f;
    bool monster_seen_ = false;
    bool map_open_ = false;
};

}  // namespace client
