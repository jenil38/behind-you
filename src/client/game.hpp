#pragma once

#include <array>
#include <functional>
#include <future>
#include <memory>
#include <string>

#include "arena_map.hpp"
#include "client/hud.hpp"
#include "client/stage.hpp"
#include "host/host.hpp"
#include "level_loader.hpp"
#include "render/overlay.hpp"
#include "render/window.hpp"
#include "render/world_renderer.hpp"
#include "session.hpp"
#include "settings.hpp"
#include "speaker.hpp"
#include "ui.hpp"

namespace client {

struct Launch {
    std::string address;  // join this at once
    std::string name;
    bool windowed = false;
    bool behind = false;  // the other windows, to leave whoever is working there alone
    bool solo = false;    // start with computer players at once
    bool demo = false;    // and let one of them play here too
    int level = 0;
};

// The program: loading, menus, and the way in and out of games.
class Game {
public:
    explicit Game(const Launch& launch);
    void run();

private:
    enum class Page { start, arena, join, options, paused, problem };

    void frame(float seconds);
    void draw_timing(render::Size size);
    void play(float seconds);
    void backdrop(float seconds);
    void draw_intro(float seconds);
    void menu();
    void page_start();
    void page_arena();
    void page_join();
    void page_options();
    void page_paused();
    void page_problem();
    void open(Page page);
    // Nothing on the screen changes at once. What comes next waits until the old page
    // has faded, or until the whole screen is black.
    void after_fade(bool black, std::function<void()> then);
    void go(Page page);
    // A place appears only after the screen that was shown while it was built has gone.
    bool revealed(bool there);
    void draw_menu();
    void draw_curtain(float seconds);
    void settings_changed();

    void start_hosted(bool open_to_network);
    void join(const std::string& address);
    void leave();
    void fail(const std::string& what);
    void make_renderer();

    Launch launch_;
    Settings settings_;
    render::Window window_;
    render::Overlay overlay_;
    Ui ui_;
    std::future<ModelsPtr> shaping_;
    ModelsPtr models_;
    std::future<SoundBank> recording_;
    std::unique_ptr<Speaker> speaker_;
    std::unique_ptr<render::WorldRenderer> renderer_;
    LevelLoader levels_;
    std::unique_ptr<Stage> stage_;
    Hud hud_;

    std::unique_ptr<host::Host> host_;
    std::unique_ptr<Session> session_;
    std::string invitation_;
    std::string problem_;
    Page page_ = Page::start;
    Page back_ = Page::start;  // from the options
    int level_ = 0;            // to start with
    bool hosting_ = false;     // on the map: for friends, or alone
    float settled_ = 0.0f;     // seconds since another arena was chosen there
    bool quit_ = false;
    bool show_timing_ = false;
    std::array<float, 120> frame_times_{};
    std::size_t frames_ = 0;
    int pictures_ = 0;
    double backdrop_time_ = 0.0;
    float intro_ = 0.0f;       // seconds into the opening, for as long as it runs
    bool opening_ = true;      // it has not ended yet
    enum class Cue { none, intro, title } cue_ = Cue::none;  // to be heard after this frame
    std::function<void()> next_;  // what waits for the old screen to fade
    bool next_is_black_ = false;
    bool covering_ = false;       // this frame wants the screen to go black
    bool building_ = false;       // the screen for loading was shown last
    float curtain_ = 0.0f;        // 1: all is black
    float page_veil_ = 0.0f;      // 1: the page of the menu cannot be seen
    float results_ = 0.0f;        // how far evening has come over the end of a level
    float clock_ = 0.0f;
    float frame_seconds_ = 0.0f;
    MapLamp lamp_;
    int heard_level_ = -1;  // the place that sounds, or -1 while nothing is shown
};

}  // namespace client
