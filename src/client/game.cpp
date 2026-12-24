#include "game.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <random>
#include <stdexcept>

#include "arena_map.hpp"
#include "sim/level.hpp"

namespace client {
namespace {

using render::Key;
using Align = render::Overlay::Align;

constexpr std::array quality_names{"Low", "Medium", "High", "Ultra"};
// The opening, in seconds: the title appears, then it makes way for the menu.
constexpr float title_at = 8.6f;
constexpr float menu_at = 12.4f;
constexpr float opening_length = 13.8f;
float ease(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
constexpr double loading_slice = 0.060;  // seconds of work a frame while there is nothing to see
constexpr double playing_slice = 0.004;

struct Address {
    std::string host;
    std::uint16_t port = net::default_port;
};
// "host" or "host:port".
Address parse_address(std::string text) {
    std::erase(text, ' ');
    Address out;
    const auto colon = text.find(':');
    out.host = text.substr(0, colon);
    if (colon != std::string::npos) {
        const char* end = text.data() + text.size();
        const auto [stopped, error] = std::from_chars(text.data() + colon + 1, end, out.port);
        if (error != std::errc{} || stopped != end || out.port == 0) {
            throw net::NetError("Not a valid address: " + text);
        }
    }
    if (out.host.empty()) {
        throw net::NetError("Type the address of your friend's computer");
    }
    return out;
}

}  // namespace

Game::Game(const Launch& launch)
    : launch_(launch), settings_(Settings::load()), window_({.width = 1600, .height = 900}), ui_(overlay_, window_), level_(launch.level) {
    if (!launch.name.empty()) {
        settings_.name = launch.name.substr(0, net::max_name_length);
    }
    if (settings_.fullscreen && !launch.windowed) {
        window_.set_fullscreen(true);
    }
    shaping_ = std::async(std::launch::async, make_models);
    recording_ = std::async(std::launch::async, make_sounds);
    levels_.prepare(launch.solo ? level_ : 0);
    opening_ = !launch.solo && launch.address.empty();
}

void Game::make_renderer() {
    stage_.reset();
    levels_.use(nullptr);
    renderer_.reset();
    renderer_ = std::make_unique<render::WorldRenderer>(settings_.quality);
    renderer_->set_frame_time(static_cast<float>(window_.refresh_interval()));
    levels_.use(renderer_.get());
    stage_ = std::make_unique<Stage>(*renderer_, *models_);
}

void Game::run() {
    double previous = window_.time_seconds();
    int frames = 0;
    while (!window_.should_close() && !quit_) {
        window_.poll_events();
        const double now = window_.time_seconds();
        const auto seconds = static_cast<float>(std::clamp(now - previous, 0.0001, 0.25));
        previous = now;
        frame(seconds);
        overlay_.flush(window_.framebuffer_size());
        if (window_.key_pressed(Key::f12)) {
            window_.save_picture("behind-you-" + std::to_string(++pictures_) + ".bmp");
        }
        window_.swap_buffers();
        // Starting the renderer takes a moment; let the title appear first.
        if (!renderer_ && ++frames > 2 && shaping_.valid() && shaping_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            models_ = shaping_.get();
            speaker_ = std::make_unique<Speaker>(recording_.get());
            make_renderer();
            if (launch_.solo) {
                start_hosted(false);
            } else if (!launch_.address.empty()) {
                join(launch_.address);
            }
        }
    }
    if (session_) {
        leave();
    }
}

void Game::frame(float seconds) {
    const render::Size size = window_.framebuffer_size();
    if (size.width == 0 || size.height == 0) {
        return;  // minimised
    }
    if (window_.key_pressed(Key::f11)) {
        window_.set_fullscreen(!window_.fullscreen());
        settings_.fullscreen = window_.fullscreen();
        settings_.save();
    }
    if (window_.key_pressed(Key::f3)) {
        show_timing_ = !show_timing_;
    }
    if (!renderer_) {
        const float u = static_cast<float>(size.height) / 1080.0f;
        overlay_.rectangle(0, 0, static_cast<float>(size.width), static_cast<float>(size.height), {0.012f, 0.014f, 0.014f, 1.0f});
        // The title is kept for the opening.
        overlay_.text(static_cast<float>(size.width) / 2, static_cast<float>(size.height) * 0.48f, 28 * u, "Best with headphones", ink::faded(ink::dim, 0.7f), Align::center);
        return;
    }
    heard_level_ = -1;
    if (session_) {
        play(seconds);
    } else {
        backdrop(seconds);
        if (!opening_) {
            menu();
        }
    }
    speaker_->update(*stage_, {.level = heard_level_, .menu = !session_, .hush = opening_ && intro_ < title_at, .volume = settings_.volume, .music = settings_.music}, seconds);
    if (cue_ == Cue::intro) speaker_->intro();
    if (cue_ == Cue::title) speaker_->title();
    cue_ = Cue::none;
    const bool moved = ui_.moved();
    if (ui_.pressed()) {
        speaker_->click();
    } else if (moved) {
        speaker_->hover();
    }
    frame_times_[frames_++ % frame_times_.size()] = seconds;
    if (show_timing_) {
        draw_timing(size);
    }
}

void Game::draw_timing(render::Size size) {
    const float u = static_cast<float>(size.height) / 1080.0f;
    float y = 440 * u;
    const auto write = [&](float height, render::Color color, const char* format, auto... values) {
        char line[96];
        std::snprintf(line, sizeof(line), format, values...);
        ink::write(overlay_, 46 * u, y, height * u, line, color);
        y += (height + 4) * u;
    };
    const float sum = std::accumulate(frame_times_.begin(), frame_times_.end(), 0.0f);
    const float worst = *std::max_element(frame_times_.begin(), frame_times_.end());
    write(26, ink::white, "%.0f frames a second, the slowest took %.0f ms", static_cast<float>(frame_times_.size()) / sum, worst * 1000.0f);
    write(24, ink::white, "drawn at %.0f %%", renderer_->resolution() * 100.0f);
    float total = 0.0f;
    for (const render::Timing& t : renderer_->timings()) {
        write(22, ink::dim, "%.2f  %s", t.milliseconds, t.name);
        total += t.milliseconds;
    }
    write(22, ink::dim, "%.2f  together", total);
}

void Game::play(float seconds) {
    const render::Size size = window_.framebuffer_size();
    const bool paused = page_ == Page::paused || page_ == Page::options;
    if (launch_.demo) {
        // Nothing to steer, so the mouse stays free.
        if (!paused && window_.key_pressed(Key::escape)) open(Page::paused);
    } else if (!window_.focused()) {
        window_.capture_cursor(false);
        if (!paused) open(Page::paused);
    } else if (!paused) {
        window_.capture_cursor(true);
        if (window_.key_pressed(Key::escape)) {
            window_.capture_cursor(false);
            open(Page::paused);
        }
    }

    const float turn = 0.0022f * std::exp2((settings_.sensitivity - 0.5f) * 4.0f);
    session_->update(window_, turn, seconds);
    if (session_->closed()) {
        fail(session_->close_reason());
        return;
    }
    stage_->scene().night = 0.0f;
    stage_->scene().mist = 1.0f;
    const auto& view = session_->view();
    if (!view) {
        overlay_.rectangle(0, 0, static_cast<float>(size.width), static_cast<float>(size.height), {0.012f, 0.014f, 0.014f, 1.0f});
        return;
    }
    // The next place can already be built while the results are on the screen.
    const bool moving_on = view->phase == sim::Phase::cleared && view->level + 1u < sim::levels().size();
    levels_.prepare(moving_on ? view->level + 1 : view->phase == sim::Phase::won ? 0 : view->level);
    const bool there = levels_.show(view->level);
    heard_level_ = there ? view->level : -1;
    window_.set_waits_for_screen(there);
    levels_.work(!there ? loading_slice : view->phase == sim::Phase::playing ? playing_slice : playing_slice * 2.5);
    // Even unseen, everything has to keep moving, or it would jump later.
    session_->show(*stage_, seconds);
    if (there) {
        renderer_->draw(stage_->scene(), size);
        hud_.open_map(window_.key_down(Key::tab));
        session_->show(hud_, overlay_, *stage_, size, !paused, invitation_, seconds);
    } else {
        Hud::draw_loading(overlay_, size, view->level, levels_.progress());
    }
    if (paused) {
        overlay_.rectangle(0, 0, static_cast<float>(size.width), static_cast<float>(size.height), {0.008f, 0.010f, 0.010f, 0.72f});
        menu();
    }
}

// Behind the menus: someone who has no idea.
void Game::backdrop(float seconds) {
    const render::Size size = window_.framebuffer_size();
    settled_ += seconds;
    // Whatever is chosen on the map can already be built meanwhile.
    const bool ahead = levels_.show(0) && page_ == Page::arena && settled_ > 0.6f;
    levels_.prepare(ahead ? level_ : 0);
    levels_.work(ahead ? playing_slice * 2.5 : loading_slice);
    const bool there = levels_.show(0);
    window_.set_waits_for_screen(there);
    if (!there) {
        const float u = static_cast<float>(size.height) / 1080.0f;
        overlay_.rectangle(0, 0, static_cast<float>(size.width), static_cast<float>(size.height), {0.012f, 0.014f, 0.014f, 1.0f});
        const float middle = static_cast<float>(size.width) / 2;
        overlay_.text(middle, static_cast<float>(size.height) * 0.48f, 28 * u, "Best with headphones", ink::faded(ink::dim, 0.7f), Align::center);
        overlay_.rectangle(middle - 150 * u, static_cast<float>(size.height) * 0.54f, 300 * u, 2 * u, ink::faded(ink::dim, 0.2f));
        overlay_.rectangle(middle - 150 * u, static_cast<float>(size.height) * 0.54f, 300 * u * levels_.progress(), 2 * u, ink::faded(ink::dim, 0.8f));
        return;
    }
    heard_level_ = 0;
    if (opening_ && intro_ == 0.0f) {
        backdrop_time_ = 0.0;
        cue_ = Cue::intro;
    }
    backdrop_time_ += seconds;
    constexpr double length = 22.0;
    const auto t = static_cast<float>(std::fmod(backdrop_time_, length));
    sim::Snapshot view;
    view.phase = sim::Phase::waiting;
    const math::Vec3 friend_at{-18.0f, sim::player_half.y, 0.35f};
    const float friend_yaw = math::pi / 2 + 0.55f + 0.45f * std::sin(t * 0.4f);
    view.characters.push_back({.id = 1, .look = 2, .position = friend_at, .yaw = friend_yaw, .pitch = 0.05f * std::sin(t * 0.7f)});
    if (t > 2.0f && t < 19.5f) {
        const float near = 1.0f - std::pow(1.0f - std::clamp((t - 2.0f) / 15.0f, 0.0f, 1.0f), 1.5f);
        const math::Vec3 hunter = math::lerp({-6.5f, 0.90f, 1.9f}, {-16.3f, 0.90f, 0.75f}, near);
        const math::Vec3 to = friend_at - hunter;
        view.monsters.push_back({.id = 2, .kind = sim::MonsterKind::stalker, .action = near > 0.985f ? sim::MonsterAction::winding_up : sim::MonsterAction::hunting,
                                 .target = 2, .position = hunter, .yaw = std::atan2(-to.x, -to.z)});
    }
    Self eye;
    eye.has_position = true;
    eye.position = {-21.15f, 0.62f + 0.03f * std::sin(t * 0.5f), 1.45f};
    eye.yaw = -math::pi / 2 + 0.43f + 0.015f * std::sin(t * 0.37f);
    eye.pitch = 0.045f + 0.008f * std::sin(t * 0.53f);
    if (opening_) {
        // One slow move that ends exactly where the menu looks from.
        const float left = 1.0f - ease(-3.0f, menu_at + 0.6f, intro_);
        eye.position += math::Vec3{-5.4f, 1.5f, 3.4f} * left;
        eye.yaw += -0.34f * left;
        eye.pitch += -0.05f * left;
    }
    stage_->update(view, {}, eye, seconds);
    render::Scene& scene = stage_->scene();
    scene.night = 0.85f;
    scene.mist = 12.0f;
    scene.fade = opening_ ? ease(0.2f, 3.2f, intro_) : 1.0f;
    renderer_->draw(scene, size);
    if (opening_) {
        draw_intro(seconds);
        return;
    }
    const float u = static_cast<float>(size.height) / 1080.0f;
    overlay_.fade(0, 0, 1350 * u, static_cast<float>(size.height), {0.02f, 0.028f, 0.03f, 0.80f}, {0.02f, 0.028f, 0.03f, 0.0f});
}

void Game::draw_intro(float seconds) {
    const render::Size size = window_.framebuffer_size();
    const float w = static_cast<float>(size.width);
    const float h = static_cast<float>(size.height);
    const float u = h / 1080.0f;
    window_.capture_cursor(window_.focused());
    const float before = intro_;
    intro_ += std::min(seconds, 0.05f);  // a slow frame must not cut a line short
    if (window_.anything_pressed() && intro_ < menu_at) {
        cue_ = intro_ < title_at ? Cue::title : cue_;
        intro_ = menu_at;
    } else if (before < title_at && intro_ >= title_at) {
        cue_ = Cue::title;
    }
    const float leaving = 1.0f - ease(menu_at, opening_length - 0.3f, intro_);

    const float bar = 118 * u * leaving;  // as in the cinema
    overlay_.rectangle(0, 0, w, bar, {0, 0, 0, 1});
    overlay_.rectangle(0, h - bar, w, bar, {0, 0, 0, 1});

    const auto line = [&](const char* words, float from, float to) {
        const float strength = ease(from, from + 0.9f, intro_) * (1.0f - ease(to - 0.7f, to, intro_));
        if (strength > 0.0f) ink::write(overlay_, w / 2, h - 178 * u, 44 * u, words, ink::faded(ink::white, strength), Align::center);
    };
    line("You cannot see what hunts you.", 2.2f, 5.2f);
    line("Your friends can.", 5.5f, 8.1f);

    if (intro_ >= title_at) {
        // The letters come one after another, and never quite stop moving apart.
        const std::string_view name = "BEHIND YOU";
        const float t = intro_ - title_at;
        const float height = 230 * u;
        const float gap = (6 + 5.0f * t) * u;
        overlay_.rectangle(0, 0, w, h, {0, 0, 0, 0.45f * std::min(t / 0.25f, 1.0f) * leaving});
        const float whole = overlay_.text_width(height, name) + gap * static_cast<float>(name.size() - 1);
        float x = w / 2 - whole / 2;
        for (std::size_t i = 0; i < name.size(); ++i) {
            const std::string_view letter = name.substr(i, 1);
            const float shown = ease(0.05f * static_cast<float>(i), 0.05f * static_cast<float>(i) + 0.5f, t);
            ink::write(overlay_, x, h * 0.5f - height * 0.56f, height, letter, ink::faded(ink::white, shown * leaving));
            x += overlay_.text_width(height, letter) + gap;
        }
        const float across = whole * 0.5f * ease(0.5f, 2.0f, t);
        overlay_.rectangle(w / 2 - across, h * 0.5f + height * 0.42f, across * 2, 3 * u, ink::faded(ink::red, 0.9f * leaving));
    }
    if (intro_ >= opening_length) {
        opening_ = false;
        window_.capture_cursor(false);
        ui_.reset();
    } else if (intro_ > menu_at) {
        overlay_.set_opacity(1.0f - leaving);
        overlay_.fade(0, 0, 1350 * u, h, {0.02f, 0.028f, 0.03f, 0.80f}, {0.02f, 0.028f, 0.03f, 0.0f});
        menu();
        overlay_.set_opacity(1.0f);
    }
}

// ---- Menus ----

void Game::open(Page page) {
    if (page == Page::options) {
        back_ = page_;
    }
    page_ = page;
    ui_.reset();
}

void Game::menu() {
    window_.capture_cursor(false);
    switch (page_) {
        case Page::start: page_start(); break;
        case Page::arena: page_arena(); break;
        case Page::join: page_join(); break;
        case Page::options: page_options(); break;
        case Page::paused: page_paused(); break;
        case Page::problem: page_problem(); break;
    }
}

namespace {

void title(render::Overlay& draw, render::Size size, const std::string& words, const std::string& line, float height = 150.0f) {
    const float u = static_cast<float>(size.height) / 1080.0f;
    ink::write(draw, 116 * u, 130 * u, height * u, words, ink::white);
    ink::write(draw, 120 * u, (140 + height) * u, 34 * u, line, ink::amber);
}

}  // namespace

void Game::page_start() {
    title(overlay_, window_.framebuffer_size(), "BEHIND YOU", "You cannot see the monster that hunts you. Your friends can.");
    ui_.begin(120, 420, 760);
    if (ui_.main_button("PLAY", "Choose an arena on the map. Computer players are on your side")) {
        hosting_ = false;
        open(Page::arena);
    }
    if (ui_.button("Host for friends", "Your game, and up to three friends join from their computers")) {
        hosting_ = true;
        open(Page::arena);
    }
    if (ui_.button("Join a friend", "Your friend hosts, and tells you their address")) open(Page::join);
    if (ui_.button("Options")) open(Page::options);
    if (ui_.button("Quit")) quit_ = true;
    ui_.end();
}

// The map: where to play, and with whom.
void Game::page_arena() {
    const render::Size size = window_.framebuffer_size();
    const float w = static_cast<float>(size.width);
    const float h = static_cast<float>(size.height);
    const float u = h / 1080.0f;
    overlay_.rectangle(0, 0, w, h, {0.02f, 0.028f, 0.03f, 0.86f});
    ink::write(overlay_, 60 * u, 34 * u, 76 * u, hosting_ ? "HOST: CHOOSE AN ARENA" : "CHOOSE AN ARENA", ink::white);
    std::string line = "Click one on the map. Finish it and the next one follows.";
    if (hosting_) {
        const std::string address = host::own_address();
        line = address.empty() ? "This computer is on no network" : "Friends on your network join at  " + address;
    }
    ink::write(overlay_, 62 * u, 112 * u, 32 * u, line, ink::amber);

    const float panel = 600 * u;
    const float left = w - panel - 60 * u;
    const int before = level_;
    draw_region(overlay_, ui_, 60 * u, 172 * u, left - 120 * u, h - 232 * u, static_cast<float>(window_.time_seconds()), level_);
    draw_arena_card(overlay_, left, 40 * u, panel, u, level_);

    ui_.begin(left / u + 24, 690, 576);
    const bool go = ui_.main_button("START", hosting_ ? "Windows may ask about the network: allow it" : "Computer players warn you, and need your warnings");
    const auto count = static_cast<int>(sim::levels().size());
    if (const int change = ui_.choice("Arena", sim::levels()[static_cast<std::size_t>(level_)].name)) {
        level_ = (level_ + change + count) % count;
    }
    const int fewest = hosting_ ? 0 : 1;
    settings_.bots = std::max(settings_.bots, fewest);
    if (const int change = ui_.choice("Computer players", std::to_string(settings_.bots), hosting_ ? "They leave when friends need the place" : "Two or three make it easier")) {
        settings_.bots = std::clamp(settings_.bots + change, fewest, 3);
    }
    const bool back = ui_.button("Back") || window_.key_pressed(Key::escape);
    ui_.end();
    if (level_ != before) {
        settled_ = 0.0f;
    }
    if (go) {
        start_hosted(hosting_);
    } else if (back) {
        settings_.save();
        open(Page::start);
    }
}

void Game::page_join() {
    title(overlay_, window_.framebuffer_size(), "JOIN A FRIEND", "Type the address your friend sees when hosting", 110);
    ui_.begin(120, 420, 760);
    const bool entered = ui_.field("Address", settings_.address, 60, "For example 192.168.1.20");
    const bool go = ui_.button("Join") || entered;
    const bool back = ui_.button("Back") || window_.key_pressed(Key::escape);
    ui_.end();
    if (go) {
        settings_.save();
        join(settings_.address);
    } else if (back) {
        open(Page::start);
    }
}

void Game::settings_changed() { settings_.save(); }

void Game::page_options() {
    if (session_) {
        title(overlay_, window_.framebuffer_size(), "OPTIONS", "The game goes on meanwhile", 110);
    } else {
        title(overlay_, window_.framebuffer_size(), "OPTIONS", "F11 switches the full screen at any time", 110);
    }
    ui_.begin(120, 420, 820);
    if (!session_) {
        ui_.field("Your name", settings_.name, net::max_name_length);
        if (const int change = ui_.choice("Graphics", quality_names[static_cast<std::size_t>(settings_.quality)], "High is made for this kind of computer, Ultra for a gaming PC")) {
            settings_.quality = static_cast<render::Quality>((static_cast<int>(settings_.quality) + change + 4) % 4);
            settings_changed();
            make_renderer();
            return;
        }
    }
    if (ui_.choice("Full screen", window_.fullscreen() ? "On" : "Off")) {
        window_.set_fullscreen(!window_.fullscreen());
        settings_.fullscreen = window_.fullscreen();
    }
    ui_.slider("Mouse speed", settings_.sensitivity);
    ui_.slider("Sound", settings_.volume);
    ui_.slider("Music", settings_.music, "It gets quieter by itself when something is behind you");
    const bool back = ui_.button("Back") || window_.key_pressed(Key::escape);
    ui_.end();
    if (back) {
        if (settings_.name.find_first_not_of(' ') == std::string::npos) {
            settings_.name = "Player";
        }
        settings_changed();
        open(back_ == Page::options ? Page::start : back_);
    }
}

void Game::page_paused() {
    title(overlay_, window_.framebuffer_size(), "STILL OUT THERE", "The game goes on while you are here", 110);
    ui_.begin(120, 420, 760);
    const bool resume = ui_.button("Back to the game") || window_.key_pressed(Key::escape);
    if (ui_.button("Options")) open(Page::options);
    const bool go = ui_.button("Leave the game");
    ui_.end();
    if (!invitation_.empty()) {
        const float u = static_cast<float>(window_.framebuffer_size().height) / 1080.0f;
        ink::write(overlay_, 120 * u, 720 * u, 30 * u, invitation_, ink::amber);
    }
    if (go) {
        leave();
    } else if (resume) {
        page_ = Page::start;
        window_.capture_cursor(!launch_.demo);
    }
}

void Game::page_problem() {
    title(overlay_, window_.framebuffer_size(), "THAT DID NOT WORK", problem_, 110);
    ui_.begin(120, 420, 760);
    if (ui_.button("Back to the start") || window_.key_pressed(Key::escape)) open(Page::start);
    ui_.end();
}

// ---- Games ----

void Game::start_hosted(bool open_to_network) {
    settings_.save();
    try {
        host::Options options;
        options.open_to_network = open_to_network;
        options.keep_place_free = open_to_network;
        options.bots = settings_.bots;
        options.first_level = level_;
        options.port = open_to_network ? net::default_port : 0;
        options.seed = std::random_device{}();
        host_ = std::make_unique<host::Host>(options);
        join("127.0.0.1:" + std::to_string(host_->port()));
        const std::string address = open_to_network ? host::own_address() : "";
        invitation_ = address.empty() ? "" : "Friends join at  " + address;
    } catch (const std::exception& error) {
        fail(error.what());
    }
}

void Game::join(const std::string& address) {
    try {
        const Address to = parse_address(address);
        session_ = std::make_unique<Session>(to.host, to.port, settings_.name);
        if (launch_.demo) {
            session_->hand_over(std::random_device{}());
        }
        stage_->clear();
        hud_ = {};
        invitation_.clear();
        page_ = Page::start;
        window_.capture_cursor(window_.focused() && !launch_.demo);
    } catch (const net::NetError& error) {
        fail(error.what());
    }
}

void Game::leave() {
    session_.reset();
    host_.reset();
    invitation_.clear();
    stage_->clear();
    window_.capture_cursor(false);
    open(Page::start);
}

void Game::fail(const std::string& what) {
    leave();
    problem_ = what;
    open(Page::problem);
}

}  // namespace client
