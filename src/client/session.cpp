#include "session.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace client {
namespace {

constexpr float max_pitch = 1.5f;
constexpr double input_interval = 1.0 / sim::ticks_per_second;

// Still worth knowing a little later: what the others said, and what they achieved.
bool lasts(sim::EventKind kind) {
    return kind == sim::EventKind::warning || kind == sim::EventKind::ping || kind == sim::EventKind::roar || kind == sim::EventKind::job_step;
}

}  // namespace

void Session::receive() {
    net_.poll();
    for (sim::Snapshot& snapshot : net_.take_snapshots()) {
        // The server turns everybody to face the level when it begins.
        const bool begins = snapshot.level != seen_level_ || (snapshot.phase == sim::Phase::briefing && seen_phase_ != sim::Phase::briefing);
        seen_level_ = snapshot.level;
        seen_phase_ = snapshot.phase;
        for (const sim::CharacterState& c : snapshot.characters) {
            if (begins && c.id == snapshot.self) {
                yaw_ = c.yaw;
                pitch_ = 0.0f;
            }
        }
        if (brain_) {
            brain_->observe(snapshot);
        }
        predictor_.correct(snapshot);
        buffer_.push(std::move(snapshot));
    }
}

void Session::read_keys(const render::Window& window) {
    // Keys are read every frame but sent at the tick rate, so remember any press in
    // between.
    if (!window.cursor_captured()) {
        trigger_ready_ = false;  // the click that captures the cursor is not a shot
        trigger_ = false;
        return;
    }
    const auto hold = [&](bool down, sim::Button button) {
        if (down) buttons_ |= button;
    };
    using render::Key;
    hold(window.key_down(Key::w) || window.key_down(Key::up), sim::button_forward);
    hold(window.key_down(Key::s) || window.key_down(Key::down), sim::button_back);
    hold(window.key_down(Key::a) || window.key_down(Key::left), sim::button_left);
    hold(window.key_down(Key::d) || window.key_down(Key::right), sim::button_right);
    jump_ready_ |= !window.key_down(Key::space);
    hold(jump_ready_ && window.key_down(Key::space), sim::button_jump);
    hold(window.right_mouse_down() || window.key_down(Key::f), sim::button_warn);
    hold(window.key_down(Key::r), sim::button_reload);
    trigger_ready_ |= !window.left_mouse_down();
    trigger_ = trigger_ready_ && window.left_mouse_down();
    hold(trigger_, sim::button_fire);
}

// During a kill-cam the player cannot see where they would go.
void Session::stand_still(render::Window& window) {
    window.take_mouse_delta();
    turned_x_ = turned_y_ = 0.0f;
    buttons_ = 0;
    trigger_ = false;
    if (window.key_pressed(render::Key::space)) {
        kill_cam_.skip();
        jump_ready_ = false;  // that was not meant as a jump
    }
}

void Session::begin_kill_cam(math::Vec3 where) {
    const sim::MonsterState* killed = nullptr;
    for (const sim::MonsterState& m : view_->monsters) {
        if (m.action == sim::MonsterAction::dying && math::length(m.position - where) < 1.5f) {
            killed = &m;
        }
    }
    math::Vec3 killer = where;
    std::vector<math::Vec3> others;
    for (const sim::CharacterState& c : view_->characters) {
        others.push_back(c.position);
        if (c.id == view_->self) killer = c.position;
    }
    for (const sim::MonsterState& m : view_->monsters) {
        if (&m != killed && !m.shadow_only) others.push_back(m.position);
    }
    if (killed) {
        kill_cam_.begin(sim::levels()[view_->level], *killed, killer, others);
    }
}

void Session::look_around(render::Window& window, float turn) {
    const render::MouseDelta mouse = window.take_mouse_delta();
    turned_x_ = -mouse.x * turn;
    turned_y_ = -mouse.y * turn;
}

void Session::tick() {
    sim::PlayerInput input{buttons_, yaw_, pitch_};
    if (brain_ && !kill_cam_.running()) {
        input = thought_ = brain_->think();
    }
    input.sequence = ++sequence_;
    net_.send_input(input);
    predictor_.apply(input);
    if (since_input_ < input_interval) {
        buttons_ = 0;
    }
}

void Session::update(render::Window& window, float turn, float seconds) {
    receive();
    const bool watching = kill_cam_.running();
    if (watching) {
        stand_still(window);
    } else if (brain_) {
        // Its turns come once a tick; spread them over the frames in between.
        const float share = 1.0f - std::exp(-30.0f * seconds);
        turned_x_ = math::wrap_angle(thought_.yaw - yaw_) * share;
        turned_y_ = (thought_.pitch - pitch_) * share;
        trigger_ = (thought_.buttons & sim::button_fire) != 0;
    } else {
        look_around(window, turn);
        read_keys(window);
    }
    yaw_ = math::wrap_angle(yaw_ + turned_x_);
    pitch_ = std::clamp(pitch_ + turned_y_, -max_pitch, max_pitch);

    since_input_ = std::min(since_input_ + seconds, 0.25);
    while (since_input_ >= input_interval) {
        since_input_ -= input_interval;
        tick();
    }
    predictor_.advance(seconds);
    kill_cam_.advance(seconds);
    buffer_.advance(seconds, kill_cam_.pace());
    view_ = buffer_.sample();
    events_ = buffer_.take_events();
    if (watching && !kill_cam_.running()) {
        std::erase_if(events_, [](const sim::Event& event) { return !lasts(event.kind); });
    } else if (!watching) {
        const auto kill = std::find_if(events_.begin(), events_.end(), [](const sim::Event& event) { return event.kind == sim::EventKind::kill_cam; });
        if (kill != events_.end()) {
            begin_kill_cam(kill->position);
        }
    }
}

void Session::show(Stage& stage, float seconds) {
    if (!view_) {
        return;
    }
    Self self{.yaw = yaw_, .pitch = pitch_, .turned_x = turned_x_, .turned_y = turned_y_, .trigger = trigger_};
    if (const auto position = predictor_.position(static_cast<float>(since_input_ / input_interval))) {
        self.position = *position;
        self.has_position = true;
    }
    if (kill_cam_.running()) {
        self.kill_cam = &kill_cam_;
    }
    stage.update(*view_, events_, self, seconds * kill_cam_.pace());
}

void Session::show(Hud& hud, render::Overlay& overlay, const Stage& stage, render::Size size, bool playing, const std::string& invitation, float seconds) {
    if (view_) {
        hud.draw(overlay, {*view_, events_, net_.player_id(), [this](sim::PlayerId id) { return net_.name_of(id); }, stage, size, seconds, playing, invitation, &kill_cam_});
    }
}

}  // namespace client
