#include "client/stage.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <thread>
#include <unordered_map>

#include "bodies.hpp"
#include "client_core/kill_cam.hpp"
#include "ecs/registry.hpp"
#include "pose.hpp"
#include "sim/level.hpp"

namespace client {

using math::pi;
using render::Instance;
using render::Mark;
using render::MeshId;
using render::ParticleKind;
using render::Rgb;
using sim::MonsterAction;
using sim::MonsterKind;

struct Models {
    // Fine ones to look at, and rough ones for shadows and distance.
    struct Pair {
        BodyMesh fine;
        BodyMesh rough;
    };
    std::array<Pair, 5> bodies;  // people, then the monsters in the order of MonsterKind
    RifleMesh rifle;
    FirstPersonArms arms;
    render::MeshData can;
    render::MeshData beacon;
    render::MeshData bulb;
};
void ModelsDeleter::operator()(Models* models) const { delete models; }

ModelsPtr make_models() {
    ModelsPtr out(new Models);
    using Make = BodyMesh (*)(float);
    constexpr std::array<Make, 5> make{&make_human, &make_stalker, &make_crawler, &make_mimic, &make_warden};
    std::vector<std::jthread> threads;
    for (std::size_t i = 0; i < make.size(); ++i) {
        threads.emplace_back([&out, i, make] { out->bodies[i].fine = make[i](1.0f); });
        threads.emplace_back([&out, i, make] { out->bodies[i].rough = make[i](2.3f); });
    }
    threads.emplace_back([&out] {
        out->rifle = make_rifle();
        out->arms = make_first_person_arms();
        out->can = make_fuel_can();
        render::MeshBuilder b;
        b.material = render::Material::polymer;
        b.tint = {0.02f, 0.02f, 0.02f};
        b.cylinder({0, 0, 0}, {0, 0.035f, 0}, 0.085f, 20);
        b.material = render::Material::steel;
        b.tint = {0.4f, 0.4f, 0.4f};
        for (int i = 0; i < 4; ++i) {
            const float a = pi / 2 * static_cast<float>(i) + 0.4f;
            const Vec3 side{0.078f * std::cos(a), 0, 0.078f * std::sin(a)};
            const std::array<Vec3, 3> bar{side + Vec3{0, 0.03f, 0}, side + Vec3{0, 0.12f, 0}, Vec3{0, 0.165f, 0}};
            b.pipe(bar, 0.0045f, 6);
        }
        out->beacon = b.take();
        b.material = render::Material::polymer;
        b.tint = {1, 1, 1};
        b.cylinder({0, 0.03f, 0}, {0, 0.10f, 0}, 0.055f, 18, false);
        b.ball({0, 0.10f, 0}, {0.055f, 0.045f, 0.055f}, 18);
        out->bulb = b.take();
    });
    threads.clear();  // waits for all of them
    return out;
}

Rgb player_color(sim::PlayerId id) {
    constexpr std::array<std::uint32_t, 4> colors{0xff7a1f, 0x2fa8ff, 0x9be23a, 0xf4c21d};
    return render::rgb(id >= 1 && id <= colors.size() ? colors[id - 1u] : 0xffffff);
}

namespace {

// Components.
struct Named {
    sim::NetId id = 0;
    std::uint32_t seen = 0;  // the last frame it was in a snapshot
};
struct Motion {
    Travel travel;
    Vec3 velocity;
    bool fresh = true;
    float steps = 0.0f;  // of the last footfall
};
struct Person {
    HumanMotion motion;
    sim::PlayerId look = sim::no_player;
    bool was_down = false;
    bool was_carrying = false;
    float flash = 0.0f;
    float warning = 0.0f;
    Mat4 rifle;
};
struct Beast {
    MonsterKind kind = MonsterKind::stalker;
    MonsterMotion motion;
    float glow = 0.0f;
    float flinch = 0.0f;
    float smoke = 0.0f;
    float breath = 0.6f;  // seconds until it is heard again
    float tone = 1.0f;
    Vec3 up{0, 1, 0};
    Vec3 ahead{0, 0, -1};
    Vec3 center;
};
struct Bullet {
    std::uint32_t id = 0;
    std::uint32_t seen = 0;
    sim::PlayerId owner = sim::no_player;
    Vec3 position;
    Vec3 start;
};
struct Speck {
    render::Particle look;
    Vec3 velocity;
    float age = 0.0f;
    float life = 1.0f;
    float weight = 0.0f;  // how much gravity pulls
    float drag = 0.0f;
    float growth = 0.0f;  // metres per second
    float streak = 0.0f;  // drawn this many seconds long
    bool splashes = false;
};

float mix(float a, float b, float t) { return a + (b - a) * t; }
float towards(float value, float goal, float rate, float seconds) { return mix(value, goal, 1.0f - std::exp(-rate * seconds)); }
float flat_length(Vec3 v) { return std::hypot(v.x, v.z); }

// Metres walked while each foot takes one step, for whatever has legs.
float cycle_length(float speed, float slow, float fast, float slow_speed, float fast_speed) {
    const float t = std::clamp((speed - slow_speed) / (fast_speed - slow_speed), 0.0f, 1.0f);
    return mix(slow, fast, t * t * (3 - 2 * t));
}
float human_cycle(float speed) { return cycle_length(speed, 1.35f, 2.55f, 1.5f, 4.6f); }
float monster_cycle(MonsterKind kind, float speed) {
    switch (kind) {
        case MonsterKind::warden: return cycle_length(speed, 2.60f, 4.60f, 2.0f, 11.0f);
        case MonsterKind::mimic: return cycle_length(speed, 1.30f, 2.60f, 1.5f, 5.0f);
        case MonsterKind::crawler: return 0.80f;
        default: return cycle_length(speed, 1.75f, 3.30f, 1.5f, 5.5f);
    }
}
float half_height(MonsterKind kind) {
    constexpr std::array half{0.90f, 0.35f, 0.90f, 1.45f};
    return half[static_cast<std::size_t>(kind)];
}

}  // namespace

struct Stage::Impl {
    struct BodyIds {
        MeshId plain, colored, burning, rough_plain, rough_colored;
        bool has_colored, has_burning;
    };
    std::array<BodyIds, 5> bodies;
    MeshId rifle, magazine, lamp, left_arm, right_arm, can, beacon, bulb;

    ecs::Registry things;
    std::unordered_map<sim::NetId, ecs::Entity> people;
    std::unordered_map<sim::NetId, ecs::Entity> beasts;
    std::unordered_map<std::uint32_t, ecs::Entity> bullets;
    std::minstd_rand random{12345};
    render::Scene scene;
    std::vector<Cue> cues;
    std::vector<Label> labels;
    std::vector<Mark> marks;
    std::vector<render::Ripple> ripples;
    std::uint32_t frame = 0;
    int level = -1;
    float time = 0.0f;

    // The player's own body.
    FirstPersonMotion hands;
    float eye_height = 0.0f;
    bool eye_known = false;
    float next_shot = 0.0f;
    float reload = -1.0f;
    bool was_reloading = false;
    float kick = 0.0f;
    float own_flash = 0.0f;
    float own_step = 0.0f;
    bool was_down = false;
    float down = 0.0f;
    float was_up = 0.0f;  // vertical speed, to feel landings
    float shake = 0.0f;
    float hurt = 0.0f;
    float struck_from = 0.0f;
    float struck_strength = 0.0f;
    float dread = 0.0f;
    float heat = 0.0f;
    float beat = 0.0f;
    std::uint8_t warnings = 255;
    std::uint8_t kills = 255;  // shouted so far
    bool trigger_was_down = false;
    bool watching = false;  // through the second camera of a kill-cam
    Vec3 watched;

    // The place.
    float power = 1.0f;
    float power_goal = 1.0f;
    float flash = 0.0f;
    float flash_age = 10.0f;
    Vec3 flash_from{0, 1, 0};
    float steam = 0.0f;
    std::vector<std::uint8_t> job_progress;
    sim::Phase phase = sim::Phase::waiting;
    std::vector<Vec3> beacons;

    float between(float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); }
    Vec3 any_way() {
        const float y = between(-1, 1);
        const float a = between(-pi, pi);
        const float r = std::sqrt(std::max(0.0f, 1 - y * y));
        return {r * std::cos(a), y, r * std::sin(a)};
    }
    // Under the open sun nobody needs a flashlight.
    bool sunny() const { return place().tell == sim::Tell::shadow && scene.night < 0.5f; }
    const sim::Level& place() const { return sim::levels()[static_cast<std::size_t>(std::max(level, 0))]; }
    void play(Sound sound, Vec3 at, float volume = 1.0f, float spread = 0.06f, float delay = 0.0f) {
        const float tempo = watching ? 0.62f : 1.0f;  // slow motion sounds deeper
        cues.push_back({sound, at, false, volume, between(1 - spread, 1 + spread) * tempo, delay});
    }
    void play_here(Sound sound, float volume = 1.0f, float pitch = 1.0f, float delay = 0.0f) {
        cues.push_back({sound, {}, true, volume, pitch, delay});
    }

    BodyIds add(render::WorldRenderer& renderer, const Models::Pair& pair) {
        BodyIds out{};
        out.plain = renderer.add_mesh(pair.fine.plain);
        out.rough_plain = renderer.add_mesh(pair.rough.plain);
        out.has_colored = !pair.fine.colored.indices.empty();
        if (out.has_colored) {
            out.colored = renderer.add_mesh(pair.fine.colored);
            out.rough_colored = renderer.add_mesh(pair.rough.colored);
        }
        out.has_burning = !pair.fine.burning.indices.empty();
        if (out.has_burning) {
            out.burning = renderer.add_mesh(pair.fine.burning);
        }
        return out;
    }

    // ---- Particles ----

    void speck(ParticleKind kind, Vec3 position, Vec3 velocity, float size, float life, float opacity, Rgb color,
               float weight = 0.0f, float drag = 0.0f, float growth = 0.0f, float streak = 0.0f) {
        const ecs::Entity entity = things.create();
        Speck s;
        s.look.kind = kind;
        s.look.position = position;
        s.look.size = size;
        s.look.opacity = opacity;
        s.look.color = color;
        s.velocity = velocity;
        s.life = life;
        s.weight = weight;
        s.drag = drag;
        s.growth = growth;
        s.streak = streak;
        things.add(entity, s);
    }
    void sparks(Vec3 at, Vec3 normal, int count, float speed, Rgb color) {
        for (int i = 0; i < count; ++i) {
            const Vec3 way = math::normalize(normal * 0.9f + any_way());
            speck(ParticleKind::spark, at, way * (speed * between(0.3f, 1.0f)), between(0.004f, 0.009f), between(0.12f, 0.45f), 1.0f, color * between(0.6f, 1.4f), 1.0f, 1.5f, 0, 0.025f);
        }
    }
    void puff(Vec3 at, Vec3 velocity, float size, float life, float opacity, Rgb color, float growth) {
        speck(ParticleKind::puff, at, velocity, size, life, opacity, color, 0, 2.2f, growth);
    }
    void splash(Vec3 at, float strength) {
        const int drops = static_cast<int>(4 + 9 * strength);
        for (int i = 0; i < drops; ++i) {
            const Vec3 way{between(-1, 1), between(1.2f, 2.8f), between(-1, 1)};
            speck(ParticleKind::drop, at + Vec3{0, 0.02f, 0}, way * (0.9f * std::sqrt(strength)), between(0.006f, 0.014f), between(0.25f, 0.55f), 0.75f, {0.8f, 0.9f, 0.9f}, 1.0f, 0.4f, 0, 0.02f);
        }
        ring(at, strength);
    }
    void ring(Vec3 at, float strength) {
        ripples.push_back({at.x, at.z, 0.0f, strength});
        if (ripples.size() > 16) {
            ripples.erase(ripples.begin());
        }
    }
    bool wet() const { return place().water > 0.0f; }

    // The solid surface nearest to a point on it.
    struct Surface {
        Vec3 position;
        Vec3 normal{0, 1, 0};
    };
    Surface surface_at(Vec3 p) const {
        Surface best{p, {0, 1, 0}};
        float nearest = 0.25f;
        for (const sim::LevelBox& solid : place().boxes) {
            const Vec3 q = p - solid.box.center;
            float out = -1e9f;
            int side = 0;
            for (int axis = 0; axis < 3; ++axis) {
                const float d = std::abs(q[axis]) - solid.box.half[axis];
                if (d > out) {
                    out = d;
                    side = axis;
                }
            }
            if (std::abs(out) < nearest) {
                nearest = std::abs(out);
                Vec3 n;
                n[side] = q[side] > 0 ? 1.0f : -1.0f;
                best = {p - n * out, n};
            }
        }
        return best;
    }

    // ---- Moving about ----

    void follow(Motion& m, Vec3 feet, float yaw, float pitch, float seconds, float cycle) {
        Travel& t = m.travel;
        if (m.fresh || math::length(feet - t.feet) > 3.0f) {
            m.velocity = {};
            m.fresh = false;
        } else {
            const Vec3 now = (feet - t.feet) * (1.0f / std::max(seconds, 0.001f));
            m.velocity = math::lerp(m.velocity, now, 1.0f - std::exp(-14.0f * seconds));
        }
        t.feet = feet;
        t.yaw = yaw;
        t.pitch = pitch;
        t.time += seconds;
        t.speed = flat_length(m.velocity);
        if (t.speed > 0.2f) {
            const Vec3 way{math::dot(m.velocity, math::right_direction(yaw)) / t.speed, 0,
                           -math::dot(m.velocity, math::look_direction(yaw, 0)) / t.speed};
            const Vec3 blended = math::lerp(t.way, way, 1.0f - std::exp(-12.0f * seconds));
            t.way = math::length(blended) > 0.05f ? math::normalize(blended) : way;
        }
        t.stride += t.speed * seconds / cycle;
        t.air = towards(t.air, std::abs(m.velocity.y) > 1.6f ? 1.0f : 0.0f, 14.0f, seconds);
    }
    // True each time a foot comes down.
    static bool footfall(Motion& m) {
        const float now = std::floor(m.travel.stride * 2.0f);
        const bool fell = now > m.steps && m.travel.speed > 0.6f && m.travel.air < 0.3f;
        m.steps = now;
        return fell;
    }
    void step_sound(Vec3 feet, float volume, bool heavy) {
        const float water = place().water;
        if (water > 0.0f && feet.y < water) {
            play(heavy ? Sound::warden_step : Sound::step_water, feet, volume, 0.12f);
            splash({feet.x + between(-0.12f, 0.12f), water, feet.z + between(-0.12f, 0.12f)}, heavy ? 1.2f : 0.45f);
        } else {
            play(heavy ? Sound::warden_step : Sound::step, feet, volume, 0.12f);
        }
    }

    // The renderer also needs to know where each bone was one frame ago. `whose` and
    // `part` tell which one it is.
    enum class Part : std::uint32_t { body, rifle, can, monster, hands };
    std::unordered_map<std::uint32_t, std::vector<Mat4>> bones_now;
    std::unordered_map<std::uint32_t, std::vector<Mat4>> bones_last;
    std::uint32_t push(Part part, std::uint32_t whose, std::span<const Mat4> bones) {
        const auto first = static_cast<std::uint32_t>(scene.bones.size());
        const std::uint32_t key = static_cast<std::uint32_t>(part) << 24 | whose;
        const auto last = bones_last.find(key);
        const std::span<const Mat4> before = last != bones_last.end() && last->second.size() == bones.size() ? last->second : bones;
        scene.bones.insert(scene.bones.end(), bones.begin(), bones.end());
        scene.bones_before.insert(scene.bones_before.end(), before.begin(), before.end());
        bones_now[key].assign(bones.begin(), bones.end());
        return first;
    }
    std::uint32_t push(Part part, std::uint32_t whose, const Mat4& bone) { return push(part, whose, std::span(&bone, 1)); }
    // For things that stay where they are.
    std::uint32_t push(const Mat4& bone) {
        scene.bones.push_back(bone);
        scene.bones_before.push_back(bone);
        return static_cast<std::uint32_t>(scene.bones.size() - 1);
    }

    void body(const BodyIds& ids, std::uint32_t bones, Rgb color, Rgb tint, float glow, Rgb outline, bool visible, bool mirrored) {
        Instance plain{.mesh = ids.plain, .first_bone = bones, .tint = tint, .outline = watching ? Rgb{} : outline, .visible = visible, .mirrored = mirrored, .rough = ids.rough_plain};
        scene.instances.push_back(plain);
        if (ids.has_colored) {
            Instance colored = plain;
            colored.mesh = ids.colored;
            colored.rough = ids.rough_colored;
            colored.tint = color;
            scene.instances.push_back(colored);
        }
        if (ids.has_burning && visible) {
            Instance burning = plain;
            burning.mesh = ids.burning;
            burning.rough = render::no_mesh;
            burning.casts_shadow = false;
            burning.tint = Rgb{1, 1, 1} * glow;
            scene.instances.push_back(burning);
        }
    }

    ecs::Entity find_or_create(std::unordered_map<sim::NetId, ecs::Entity>& all, sim::NetId id) {
        const auto [found, fresh] = all.try_emplace(id, ecs::Entity{});
        if (fresh) {
            found->second = things.create();
            things.add(found->second, Named{id, frame});
            things.add(found->second, Motion{});
        }
        things.get<Named>(found->second).seen = frame;
        return found->second;
    }

    // ---- People, and what looks like them ----

    void show_person(const sim::CharacterState& state, bool own, Vec3 position, float yaw, float pitch, float seconds) {
        const ecs::Entity entity = find_or_create(people, state.id);
        if (!things.find<Person>(entity)) {
            things.add(entity, Person{});
        }
        Person& person = things.get<Person>(entity);
        Motion& motion = things.get<Motion>(entity);
        person.look = state.look;
        const Vec3 feet = position - Vec3{0, sim::player_half.y, 0};
        follow(motion, feet, yaw, pitch, seconds, human_cycle(motion.travel.speed));
        if (!own && footfall(motion)) {
            step_sound(feet, 0.55f, false);
        }
        HumanMotion& m = person.motion;
        m.travel = motion.travel;
        m.down = towards(m.down, state.down ? 1.0f : 0.0f, 7.0f, seconds);
        m.carry = state.carrying ? 1.0f : 0.0f;
        m.recoil = towards(m.recoil, 0.0f, 16.0f, seconds);
        person.warning = std::max(0.0f, person.warning - seconds);
        m.warn = towards(m.warn, person.warning > 0.0f ? 1.0f : 0.0f, 10.0f, seconds);
        person.flash = towards(person.flash, 0.0f, 45.0f, seconds);
        if (state.down && !person.was_down && !own) {
            play(Sound::down, position);
        }
        person.was_down = state.down;
        person.was_carrying = state.carrying;

        const HumanPose pose = pose_human(m);
        person.rifle = pose.rifle;
        // Squeezed together, nobody should see the inside of a helmet.
        const Vec3 off = position + Vec3{0, sim::eye_height, 0} - scene.camera.position;
        const bool visible = !own && (flat_length(off) > 0.46f || std::abs(off.y) > 0.9f);
        body(bodies[0], push(Part::body, state.id, pose.bones), player_color(state.look) * 0.66f, {1, 1, 1}, 1.0f, player_color(state.look) * 1.1f + Rgb{0.12f, 0.12f, 0.12f}, visible, true);
        const std::uint32_t held = push(Part::rifle, state.id, pose.rifle);
        const float shine = state.carrying || state.down ? 0.0f : 1.0f;
        scene.instances.push_back({.mesh = rifle, .first_bone = held, .visible = visible});
        scene.instances.push_back({.mesh = magazine, .first_bone = held, .visible = visible});
        if (visible) {
            const float lit = sunny() ? 0.0f : 30.0f * shine;
            scene.instances.push_back({.mesh = lamp, .first_bone = held, .glow = Rgb{1.0f, 0.94f, 0.82f} * lit, .casts_shadow = false});
        }
        if (state.carrying) {
            scene.instances.push_back({.mesh = can, .first_bone = push(Part::can, state.id, pose.can), .visible = visible});
        }
        scene.feet.push_back(feet + Vec3{0, 0.05f, 0});
        if (!own) {
            labels.push_back({position + Vec3{0, state.down ? -0.35f : 1.12f, 0}, state.look, state.down});
            if (!sunny() && shine > 0.0f) {
                scene.flashlights.push_back({math::transform_point(pose.rifle, rifle_lamp + Vec3{0, 0, -0.02f}),
                                             math::normalize(math::transform_direction(pose.rifle, {0, 0, -1})), 20.0f * (1.0f + 5.0f * person.flash)});
            }
        }
    }

    // ---- Monsters ----

    void strike_sound(const Beast& beast, Vec3 at) {
        switch (beast.kind) {
            case MonsterKind::crawler: play(Sound::crawler_attack, at); break;
            case MonsterKind::mimic: play(Sound::mimic_attack, at); break;
            case MonsterKind::warden: play(Sound::warden_attack, at, 1.3f); break;
            default: play(Sound::stalker_attack, at); break;
        }
    }

    void show_monster(const sim::MonsterState& state, float seconds) {
        const ecs::Entity entity = find_or_create(beasts, state.id);
        if (!things.find<Beast>(entity)) {
            Beast fresh;
            fresh.kind = state.kind;
            fresh.tone = 0.85f + 0.3f * static_cast<float>(state.id % 97) / 96.0f;
            fresh.motion.action = state.action;
            fresh.motion.travel.time = static_cast<float>(state.id % 50);
            fresh.ahead = math::look_direction(state.yaw, 0);
            things.add(entity, fresh);
        }
        Beast& beast = things.get<Beast>(entity);
        Motion& motion = things.get<Motion>(entity);
        const float half = half_height(state.kind);
        const Vec3 feet = state.position - Vec3{0, half, 0};
        const bool dying = state.action == MonsterAction::dying;
        follow(motion, feet, state.yaw, 0, seconds, monster_cycle(state.kind, motion.travel.speed));
        beast.center = state.position;

        MonsterMotion& m = beast.motion;
        const float clock = m.travel.time + seconds;
        m.travel = motion.travel;
        m.travel.time = clock;
        if (state.action != m.action) {
            m.action = state.action;
            m.since = 0.0f;
            if (!state.shadow_only) {
                if (state.action == MonsterAction::winding_up) {
                    strike_sound(beast, state.position);
                } else if (dying) {
                    play(Sound::monster_dies, state.position, state.kind == MonsterKind::warden ? 1.5f : 1.0f, 0.15f);
                } else if (state.action == MonsterAction::recovering && state.kind == MonsterKind::warden) {
                    play(Sound::warden_smash, state.position, 1.2f);
                    shake = std::max(shake, 0.8f * nearness(state.position, 16.0f));
                    for (int i = 0; i < 10; ++i) {
                        const Vec3 at = feet + math::look_direction(state.yaw, 0) * 1.3f + Vec3{between(-0.8f, 0.8f), 0.1f, between(-0.8f, 0.8f)};
                        puff(at, {between(-1.5f, 1.5f), between(0.3f, 1.2f), between(-1.5f, 1.5f)}, 0.25f, 1.1f, 0.35f, {0.5f, 0.47f, 0.42f}, 0.7f);
                    }
                }
            }
        }
        m.since += seconds;
        beast.flinch = towards(beast.flinch, 0.0f, 9.0f, seconds);

        const bool threat = state.action == MonsterAction::winding_up || state.action == MonsterAction::charging || state.action == MonsterAction::leaping || state.action == MonsterAction::rushing;
        float glow = threat ? 2.6f : 1.0f;
        if (state.kind == MonsterKind::warden) {
            // It burns brighter the weaker it gets.
            glow *= 0.8f + 0.5f * std::sin(clock * 5.0f) * (threat ? 0.5f : 0.15f) + (1.0f - static_cast<float>(state.health) / 255.0f);
        }
        if (dying) {
            glow = std::max(0.0f, 1.0f - m.since * 1.1f) * between(0.2f, 1.5f);
        }
        beast.glow = towards(beast.glow, glow, 12.0f, seconds);

        std::uint32_t bones = 0;
        if (state.kind == MonsterKind::crawler) {
            bones = push(Part::monster, state.id, place_crawler(state, beast, motion, seconds));
        } else {
            bones = push(Part::monster, state.id, pose_monster(state.kind, m, seconds));
        }
        const bool visible = !state.shadow_only;
        const Rgb tint = Rgb{1, 1, 1} * (beast.tone * (1.0f + 0.8f * beast.flinch));
        body(bodies[1 + static_cast<std::size_t>(state.kind)], bones, player_color(state.target) * 0.6f, tint, beast.glow, Rgb{3.4f, 0.30f, 0.16f} * (dying ? 0.0f : 1.0f), visible, visible);
        beast.breath -= seconds;
        if (beast.breath <= 0.0f && !dying && state.kind != MonsterKind::warden) {
            beast.breath = between(2.1f, 3.4f);
            play(Sound::breath, state.position + Vec3{0, half * 0.7f, 0}, 1.0f, 0.12f);
        }
        if (!visible) {
            return;
        }
        if (!state.on_ceiling && !state.climbing) {
            scene.feet.push_back(feet + Vec3{0, 0.05f, 0});
        }
        if (footfall(motion) && !dying) {
            if (state.kind == MonsterKind::warden) {
                step_sound(feet, 1.0f, true);
                shake = std::max(shake, 0.22f * nearness(state.position, 14.0f));
            } else if (!state.on_ceiling && !state.climbing) {
                step_sound(feet, 0.35f, false);
            }
        }
        if (dying) {
            beast.smoke -= seconds;
            if (beast.smoke <= 0.0f) {
                beast.smoke = 0.03f;
                const float size = state.kind == MonsterKind::warden ? 1.6f : 1.0f;
                const Vec3 at = feet + Vec3{between(-0.4f, 0.4f), between(0.05f, 0.7f), between(-0.4f, 0.4f)} * size;
                puff(at, {between(-0.3f, 0.3f), between(0.4f, 1.1f), between(-0.3f, 0.3f)}, 0.16f * size, 1.0f, 0.55f, {0.02f, 0.018f, 0.020f}, 0.45f * size);
                if (state.kind == MonsterKind::warden) {
                    sparks(at + Vec3{0, 0.6f, 0}, {0, 1, 0}, 5, 6.0f, {30, 11, 3});
                }
            }
        } else if (state.kind == MonsterKind::warden && between(0, 1) < seconds * (threat ? 26.0f : 7.0f)) {
            // Arcs jump between the insulators on its back.
            const Vec3 back = feet + Vec3{0, 2.75f, 0} - math::look_direction(state.yaw, 0) * 0.45f + math::right_direction(state.yaw) * between(-0.3f, 0.3f);
            const Vec3 way = math::right_direction(state.yaw) * between(-1, 1) + Vec3{0, between(-0.6f, 0.6f), 0};
            for (int i = 0; i < 3; ++i) {
                speck(ParticleKind::spark, back + way * (0.10f * static_cast<float>(i)) + any_way() * 0.05f, {}, 0.010f, 0.06f, 1.0f, {18, 26, 60}, 0, 0, 0, 0);
                things_last().look.stretch = way * 0.22f + any_way() * 0.08f;
            }
        }
    }
    Speck& things_last() {
        Speck* last = nullptr;
        things.each<Speck>([&](ecs::Entity, Speck& s) { last = &s; });
        return *last;
    }
    float nearness(Vec3 at, float reach) const { return std::clamp(1.0f - math::length(at - scene.camera.position) / reach, 0.0f, 1.0f); }

    CrawlerSkeleton place_crawler(const sim::MonsterState& state, Beast& beast, const Motion& motion, float seconds) {
        // It clings to floors, walls and ceilings alike.
        const Vec3 facing = math::look_direction(state.yaw, 0);
        Vec3 up{0, 1, 0};
        Vec3 ahead = facing;
        Vec3 origin = state.position - Vec3{0, 0.35f, 0};
        float speed = motion.travel.speed;
        if (state.climbing) {
            up = facing * -1.0f;
            ahead = {0, 1, 0};
            origin = state.position + facing * 0.48f;
            speed = std::abs(motion.velocity.y);
        } else if (state.on_ceiling) {
            up = {0, -1, 0};
            origin = state.position + Vec3{0, 0.35f, 0};
        } else if (state.action == MonsterAction::leaping) {
            ahead = math::normalize(facing + Vec3{0, std::clamp(motion.velocity.y * 0.10f, -0.8f, 0.8f), 0});
        }
        const float k = 1.0f - std::exp(-11.0f * seconds);
        Vec3 wanted = math::lerp(beast.up, up, k);
        if (math::length(wanted) < 0.15f) {
            wanted = math::right_direction(state.yaw);  // rolls over sideways
        }
        beast.up = math::normalize(wanted);
        Vec3 forward = math::lerp(beast.ahead, ahead, k);
        forward = forward - beast.up * math::dot(forward, beast.up);
        if (math::length(forward) < 0.05f) {
            forward = math::cross(beast.up, math::right_direction(state.yaw));
        }
        beast.ahead = math::normalize(forward);
        const Vec3 right = math::cross(beast.ahead, beast.up);

        CrawlerMotion m;
        m.place = math::from_axes(right, beast.up, beast.ahead * -1.0f, origin);
        m.time = beast.motion.travel.time;
        m.stride = motion.travel.stride + (state.climbing ? beast.motion.travel.time * 2.5f : 0.0f);
        m.speed = speed;
        m.action = state.action;
        m.since = beast.motion.since;
        return pose_crawler(m);
    }

    void forget_missing() {
        std::vector<ecs::Entity> gone;
        for (auto it = people.begin(); it != people.end();) {
            if (things.get<Named>(it->second).seen != frame) {
                gone.push_back(it->second);
                it = people.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = beasts.begin(); it != beasts.end();) {
            if (things.get<Named>(it->second).seen != frame) {
                const Beast* beast = things.find<Beast>(it->second);
                if (beast && beast->motion.action != MonsterAction::dying) {
                    // It has turned to you: from now on only the others see it.
                    play(Sound::vanish, beast->center, 0.9f);
                    for (int i = 0; i < 9; ++i) {
                        puff(beast->center + any_way() * 0.4f, any_way() * 0.5f, 0.18f, 0.7f, 0.35f, {0.03f, 0.03f, 0.035f}, 0.6f);
                    }
                }
                gone.push_back(it->second);
                it = beasts.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = bullets.begin(); it != bullets.end();) {
            if (things.get<Bullet>(it->second).seen != frame) {
                gone.push_back(it->second);
                it = bullets.erase(it);
            } else {
                ++it;
            }
        }
        for (const ecs::Entity entity : gone) {
            things.destroy(entity);
        }
    }

    // ---- Shots ----

    void muzzle_flash(const Mat4& rifle_place) {
        const Vec3 at = math::transform_point(rifle_place, rifle_muzzle);
        const Vec3 way = math::normalize(math::transform_direction(rifle_place, {0, 0, -1}));
        speck(ParticleKind::flash, at + way * 0.05f, {}, between(0.15f, 0.24f), 0.045f, 1.0f, {60, 34, 13});
        speck(ParticleKind::flash, at + way * 0.16f, {}, between(0.08f, 0.14f), 0.035f, 1.0f, {60, 38, 18});
        puff(at + way * 0.10f, way * 1.2f + Vec3{0, 0.3f, 0}, 0.05f, 0.5f, 0.10f, {0.6f, 0.6f, 0.6f}, 0.35f);
    }

    void show_bullets(const sim::Snapshot& view, sim::PlayerId me) {
        for (const sim::ProjectileState& state : view.projectiles) {
            const auto [found, fresh] = bullets.try_emplace(state.id, ecs::Entity{});
            if (fresh) {
                found->second = things.create();
                Vec3 start = state.position;
                if (state.owner == me) {
                    start = own_muzzle();
                } else {
                    things.each<Person>([&](ecs::Entity, const Person& p) {
                        if (p.look == state.owner) {
                            start = math::transform_point(p.rifle, rifle_muzzle);
                        }
                    });
                }
                things.add(found->second, Bullet{state.id, frame, state.owner, start, start});
            }
            Bullet& bullet = things.get<Bullet>(found->second);
            bullet.seen = frame;
            const Vec3 before = bullet.position;
            // It leaves the barrel, but flies along the line of sight.
            const float flown = math::length(state.position - bullet.start);
            const Vec3 at = math::lerp(bullet.start, state.position, std::clamp(flown / 9.0f, 0.25f, 1.0f));
            const Vec3 trail = at - before;
            bullet.position = at;
            const float length = math::length(trail);
            if (length > 0.2f && flown > 1.0f) {
                render::Particle tracer;
                tracer.kind = ParticleKind::spark;
                const Vec3 way = trail * (1.0f / length);
                const float drawn = std::min(length, 2.6f);
                tracer.position = at - way * (drawn * 0.5f);
                tracer.stretch = way * drawn;
                tracer.size = 0.0075f;
                tracer.color = {26, 14, 5};
                scene.particles.push_back(tracer);
            }
        }
    }
    Vec3 own_muzzle() const {
        const Mat4 camera = camera_place();
        return math::transform_point(camera, {0.10f, -0.09f, -0.95f});
    }
    Mat4 camera_place() const {
        const render::Camera& c = scene.camera;
        return math::translation(c.position) * math::rotation_y(c.yaw) * math::rotation_x(c.pitch) * math::rotation_z(c.roll);
    }

    // ---- Events ----

    void react(const sim::Event& event, sim::PlayerId me, const Self& self) {
        switch (event.kind) {
            case sim::EventKind::shot:
                if (event.who != me) {
                    things.each<Person>([&](ecs::Entity, Person& p) {
                        // Only the real one can shoot: whoever stands where the shot was fired.
                        if (p.look == event.who && math::length(p.motion.travel.feet + Vec3{0, 1.6f, 0} - event.position) < 1.6f) {
                            p.flash = 1.0f;
                            p.motion.recoil = 1.0f;
                        }
                    });
                    flashes.push_back(event.who);
                    play(Sound::shot, event.position, 1.0f, 0.04f);
                }
                break;
            case sim::EventKind::impact: {
                const float water = place().water;
                if (water > 0.0f && event.position.y < water + 0.12f) {
                    splash({event.position.x, water, event.position.z}, 1.0f);
                    play(Sound::step_water, event.position, 0.6f, 0.2f);
                    break;
                }
                const Surface hit = surface_at(event.position);
                sparks(hit.position, hit.normal, 7, 5.5f, {26, 15, 6});
                for (int i = 0; i < 3; ++i) {
                    puff(hit.position + hit.normal * 0.05f, hit.normal * between(0.4f, 1.2f) + any_way() * 0.3f, 0.05f, between(0.5f, 0.9f), 0.30f, {0.55f, 0.52f, 0.47f}, 0.30f);
                }
                marks.push_back({hit.position, hit.normal, between(0.055f, 0.085f), between(0, 1)});
                if (marks.size() > 96) {
                    marks.erase(marks.begin());
                }
                play(Sound::impact, event.position, 0.8f, 0.15f);
                break;
            }
            case sim::EventKind::wound: {
                for (int i = 0; i < 4; ++i) {
                    puff(event.position, any_way() * 0.8f, 0.05f, between(0.3f, 0.6f), 0.45f, {0.085f, 0.007f, 0.006f}, 0.35f);
                }
                for (int i = 0; i < 8; ++i) {
                    speck(ParticleKind::drop, event.position, any_way() * 2.2f + Vec3{0, 1.0f, 0}, between(0.006f, 0.013f), between(0.3f, 0.6f), 0.9f, {0.12f, 0.008f, 0.006f}, 1.0f, 0.5f, 0, 0.02f);
                }
                things.each<Beast>([&](ecs::Entity, Beast& b) {
                    if (math::length(b.center - event.position) < 1.9f) {
                        b.flinch = 1.0f;
                    }
                });
                play(Sound::wound, event.position, 0.9f, 0.12f);
                if (event.who == me) {
                    play_here(Sound::hit);
                }
                break;
            }
            case sim::EventKind::ripple:
                ring(event.position, 1.0f);
                play(Sound::step_water, event.position, 0.30f, 0.2f);
                break;
            case sim::EventKind::drip: {
                const float floor = wet() ? place().water : 0.0f;
                speck(ParticleKind::drop, event.position + Vec3{between(-0.2f, 0.2f), 0, between(-0.2f, 0.2f)}, {0, -0.5f, 0}, 0.012f, 3.0f, 0.9f, {0.7f, 0.8f, 0.8f}, 1.0f, 0, 0, 0.035f);
                things_last().splashes = true;
                play(Sound::drip, {event.position.x, floor, event.position.z}, 0.9f, 0.2f, 0.65f);
                break;
            }
            case sim::EventKind::warning:
                things.each<Person>([&](ecs::Entity, Person& p) {
                    if (p.look == event.who) {
                        p.warning = 0.9f;
                    }
                });
                if (event.who != me) {
                    play_here(Sound::warning);
                }
                break;
            case sim::EventKind::struck: {
                hurt = 1.0f;
                shake = 1.0f;
                struck_strength = 1.0f;
                const Vec3 to = event.position - scene.camera.position;
                struck_from = math::wrap_angle(std::atan2(-to.x, -to.z) - self.yaw);
                play_here(Sound::struck);
                break;
            }
            case sim::EventKind::roar:
                play(Sound::roar, event.position, 1.4f);
                shake = std::max(shake, 0.6f);
                break;
            case sim::EventKind::lightning: {
                flash_from = math::normalize(event.position);
                flash_age = 0.0f;
                const float far_off = between(0.25f, 1.1f);
                play_here(Sound::thunder, between(0.7f, 1.0f), between(0.85f, 1.15f), far_off);
                bolt(event.position);
                break;
            }
            case sim::EventKind::ping: {
                // From its direction, but close enough to be heard wherever it is.
                const Vec3 to = event.position - scene.camera.position;
                play(Sound::ping, scene.camera.position + math::normalize(to) * std::min(math::length(to), 2.5f));
                break;
            }
            case sim::EventKind::job_step:
                play(Sound::job_step, event.position, 1.2f, 0.02f);
                break;
            case sim::EventKind::kill_cam: break;  // see cut()
        }
    }
    std::vector<sim::PlayerId> flashes;

    // The bolt itself, far behind the buildings.
    void bolt(Vec3 from) {
        Vec3 p = math::normalize(Vec3{from.x, 0, from.z}) * 118.0f + Vec3{0, 95.0f, 0};
        const Vec3 aside = math::cross(math::normalize(Vec3{from.x, 0, from.z}), {0, 1, 0});
        float drift = 0.0f;
        for (int i = 0; i < 13 && p.y > 2.0f; ++i) {
            drift = drift * 0.5f + between(-6, 6);
            const Vec3 q = p + aside * drift + Vec3{0, -between(5, 9), 0};
            speck(ParticleKind::spark, (p + q) * 0.5f, {}, 0.42f, 0.30f, 1.0f, {150, 170, 230});
            things_last().look.stretch = q - p;
            if (between(0, 1) < 0.35f) {
                const Vec3 r = q + aside * between(-9, 9) + Vec3{0, -between(2, 7), 0};
                speck(ParticleKind::spark, (q + r) * 0.5f, {}, 0.20f, 0.18f, 1.0f, {90, 105, 150});
                things_last().look.stretch = r - q;
            }
            p = q;
        }
    }

    // ---- The place ----

    void enter(int next) {
        level = next;
        things.each<Speck>([&](ecs::Entity, Speck& s) { s.age = s.life; });
        marks.clear();
        ripples.clear();
        job_progress.clear();
        beacons.clear();
        power = power_goal = 1.0f;
        flash_age = 10.0f;
        for (const Vec3 spot : place().job_spots) {
            // On top of the machine that belongs to the job.
            const sim::Prop wanted = level == 1 ? sim::Prop::pump : level == 3 ? sim::Prop::radio : sim::Prop::breaker;
            const sim::LevelBox* best = nullptr;
            float nearest = 4.0f;
            for (const sim::LevelBox& solid : place().boxes) {
                const float d = flat_length(solid.box.center - spot);
                if (solid.prop == wanted && d < nearest) {
                    nearest = d;
                    best = &solid;
                }
            }
            if (best) {
                beacons.push_back(best->box.center + Vec3{0, best->box.half.y, 0});
            }
        }
    }

    void show_jobs(const sim::Snapshot& view) {
        job_progress.resize(view.jobs.size(), 0);
        for (std::size_t i = 0; i < view.jobs.size(); ++i) {
            const sim::JobState& job = view.jobs[i];
            if (place().job == sim::JobKind::carry) {
                if (job.carrier == sim::no_player && job.progress < 255) {
                    scene.instances.push_back({.mesh = can, .first_bone = push(math::translation(job.position) * math::rotation_y(0.7f * static_cast<float>(i) + 0.4f))});
                    scene.feet.push_back(job.position + Vec3{0, 0.08f, 0});
                }
            } else if (i < beacons.size()) {
                const std::uint32_t at = push(math::translation(beacons[i]));
                scene.instances.push_back({.mesh = beacon, .first_bone = at});
                Rgb color{26, 1.2f, 0.4f};
                float bright = 0.12f;
                if (job.progress == 255) {
                    color = {1.0f, 22, 5.0f};
                    bright = 1.0f;
                } else if (job.active) {
                    // Blinks, and faster while somebody is at it.
                    const float rate = job.progress > 0 ? 3.2f : 1.1f;
                    bright = 0.15f + 0.85f * std::pow(std::max(0.0f, std::sin(time * rate * 2 * pi)), 0.5f);
                    color = {26, 11, 1.0f};
                }
                scene.instances.push_back({.mesh = bulb, .first_bone = at, .tint = Rgb{0.4f, 0.4f, 0.4f}, .glow = color * bright, .casts_shadow = false});
                if (job.active && job.progress > job_progress[i] && level == 2 && between(0, 1) < 0.25f) {
                    sparks(beacons[i] + Vec3{between(-0.5f, 0.5f), -0.5f, 0.0f}, math::normalize(place().player_spawns[0] * 0.0f + Vec3{0, 0.3f, beacons[i].z > 0 ? -1.0f : 1.0f}), 3, 4.0f, {20, 24, 40});
                }
            }
            job_progress[i] = job.progress;
        }
    }

    void weather(const sim::Snapshot& view, float seconds) {
        flash_age += seconds;
        // Several strokes follow each other within the flash.
        const auto stroke = [&](float at, float strength) { return flash_age > at ? strength * std::exp(-(flash_age - at) * 16.0f) : 0.0f; };
        flash = std::max({stroke(0.0f, 1.0f), stroke(0.13f, 0.75f), stroke(0.30f, 0.95f)});
        scene.flash = level == 2 ? flash : 0.0f;
        scene.lightning = flash_from;
        scene.rain = level == 2 ? 1.0f : 0.0f;

        const int done = static_cast<int>(std::count_if(view.jobs.begin(), view.jobs.end(), [](const sim::JobState& j) { return j.progress == 255; }));
        float goal = 1.0f;
        if (level == 2 && done >= 2 && (view.phase == sim::Phase::playing || view.phase == sim::Phase::failed)) {
            goal = 0.0f;  // the first pair trips the lights
        }
        if (goal != power_goal) {
            play_here(goal < 0.5f ? Sound::power_down : Sound::power_up);
            power_goal = goal;
        }
        power = towards(power, power_goal, power_goal < 0.5f ? 2.6f : 1.6f, seconds);
        float shown = power;
        if (power > 0.03f && power < 0.97f) {
            shown *= between(0, 1) < 0.35f ? 0.25f : 1.0f;
        }
        if (level == 1) {
            // Old tubes stutter for a moment every few seconds.
            const float slow = std::sin(time * 0.9f) + std::sin(time * 0.37f + 1.0f);
            const bool bad = slow > 1.15f;
            shown = bad ? (std::sin(time * 43.0f) + std::sin(time * 71.0f) > 0.2f ? 1.0f : 0.15f) : 0.95f + 0.05f * std::sin(time * 50.0f);
        }
        scene.failing_power = shown;

        steam -= seconds;
        if (steam <= 0.0f && level == 2) {
            steam = 0.16f;
            for (const float side : {-1.0f, 1.0f}) {
                puff({side * 14.0f + between(-0.3f, 0.3f), 3.5f, side * 4.0f}, {between(-0.2f, 0.4f), between(1.2f, 2.0f), 0.3f}, 0.30f, 3.2f, 0.10f, {0.8f, 0.8f, 0.8f}, 0.55f);
            }
        } else if (steam <= 0.0f && level == 0 && done == static_cast<int>(view.jobs.size()) && done > 0) {
            steam = 0.09f;  // the generator runs
            puff({10.9f, 2.35f, -0.5f}, {between(-0.1f, 0.3f), between(1.0f, 1.6f), -0.4f}, 0.09f, 1.8f, 0.22f, {0.10f, 0.10f, 0.10f}, 0.45f);
        }
        for (render::Ripple& r : ripples) {
            r.age += seconds;
        }
        std::erase_if(ripples, [](const render::Ripple& r) { return r.age > 2.6f; });
    }

    void move_specks(float seconds) {
        std::vector<ecs::Entity> over;
        std::vector<Vec3> landed;
        const float floor = std::max(place().water, 0.0f);
        things.each<Speck>([&](ecs::Entity entity, Speck& s) {
            s.age += seconds;
            if (s.age >= s.life) {
                over.push_back(entity);
                return;
            }
            s.velocity.y -= 9.8f * s.weight * seconds;
            s.velocity = s.velocity * std::exp(-s.drag * seconds);
            s.look.position += s.velocity * seconds;
            s.look.size += s.growth * seconds;
            if (s.weight > 0.0f && s.look.position.y < floor) {
                if (s.splashes) {
                    landed.push_back({s.look.position.x, floor, s.look.position.z});
                }
                over.push_back(entity);
                return;
            }
            render::Particle p = s.look;
            const float left = 1.0f - s.age / s.life;
            p.opacity *= s.look.kind == ParticleKind::puff ? std::min(left * 1.4f, 1.0f) * std::min(s.age / (0.08f * s.life), 1.0f) : left;
            if (s.streak > 0.0f) {
                p.stretch = s.velocity * s.streak;
            }
            scene.particles.push_back(p);
        });
        for (const ecs::Entity entity : over) {
            things.destroy(entity);
        }
        for (const Vec3 at : landed) {
            if (wet()) {
                splash(at, 0.7f);
            } else {
                splash_dry(at);
            }
        }
    }
    void splash_dry(Vec3 at) {
        for (int i = 0; i < 4; ++i) {
            speck(ParticleKind::drop, at + Vec3{0, 0.02f, 0}, {between(-0.7f, 0.7f), between(0.6f, 1.4f), between(-0.7f, 0.7f)}, 0.006f, 0.3f, 0.8f, {0.7f, 0.8f, 0.8f}, 1.0f, 0, 0, 0.02f);
        }
    }

    // ---- The player's own body and eyes ----

    void see(const sim::Snapshot& view, const sim::CharacterState* own, const Self& self, float seconds) {
        render::Camera& camera = scene.camera;
        camera.vertical_fov = render::Camera{}.vertical_fov;
        const bool is_down = own && own->down;
        const bool carrying = own && own->carrying;
        const Vec3 position = self.has_position ? self.position : own ? own->position : Vec3{0, 1, 0};
        const Vec3 feet = position - Vec3{0, sim::player_half.y, 0};

        // Steps are climbed smoothly, falls are felt.
        const float wanted = feet.y;
        if (!eye_known || std::abs(wanted - eye_height) > 1.2f) {
            eye_height = wanted;
            eye_known = true;
        }
        eye_height = wanted > eye_height ? towards(eye_height, wanted, 15.0f, seconds) : wanted;
        down = towards(down, is_down ? 1.0f : 0.0f, 6.0f, seconds);

        // The own body has been moved already, so its walk is known.
        const Motion* motion = nullptr;
        if (own) {
            const auto found = people.find(own->id);
            if (found != people.end()) {
                motion = things.find<Motion>(found->second);
            }
        }
        const float speed = motion && !is_down ? motion->travel.speed : 0.0f;
        const float stride = motion ? motion->travel.stride : 0.0f;
        const float go = std::clamp((speed - 0.5f) / 3.0f, 0.0f, 1.0f);
        if (motion) {
            const float fall = motion->velocity.y;
            if (was_up < -3.0f && fall > -0.8f) {
                hands.fall = std::min(1.5f, -was_up / 5.0f);
                step_sound(feet, 0.7f, false);
            }
            was_up = fall;
            if (std::floor(stride * 2.0f) > own_step && speed > 1.0f && std::abs(fall) < 1.6f) {
                step_sound(feet, 0.40f, false);
            }
            own_step = std::floor(stride * 2.0f);
        }

        kick = towards(kick, 0.0f, 13.0f, seconds);
        shake = towards(shake, 0.0f, 6.5f, seconds);
        own_flash = towards(own_flash, 0.0f, 45.0f, seconds);
        const float tremble = shake * shake;
        const auto quake = [&](float rate, float phase) { return std::sin(time * rate + phase) * tremble; };
        camera.yaw = self.yaw + 0.022f * quake(47.0f, 0.0f);
        camera.pitch = self.pitch + 0.011f * kick + 0.022f * quake(53.0f, 1.0f) - 0.030f * hands.fall;
        camera.roll = 0.028f * quake(41.0f, 2.0f) + 0.0035f * std::sin(stride * 2 * pi) * go + 0.42f * down;
        const float bob = -std::abs(std::sin(stride * 2 * pi)) * 0.022f * go;
        const Vec3 aside = math::right_direction(self.yaw) * (std::sin(stride * 2 * pi) * 0.010f * go);
        const float height = mix(sim::player_half.y + sim::eye_height, 0.42f, down);
        camera.position = Vec3{feet.x, eye_height + height + bob - 0.05f * hands.fall, feet.z} + aside;

        // Weapon.
        next_shot -= seconds;
        const bool can_shoot = own && !is_down && !carrying && !view.reloading && view.phase != sim::Phase::waiting;
        const bool pulled = self.trigger;
        if (can_shoot && pulled && view.ammo > 0 && next_shot <= 0.0f) {
            next_shot = static_cast<float>(sim::fire_interval) / sim::ticks_per_second;
            kick = std::min(kick + 0.55f, 1.6f);
            hands.recoil = 1.0f;
            own_flash = 1.0f;
            own_shot = true;
            play_here(Sound::own_shot, 1.0f, between(0.97f, 1.03f));
        } else if (own && pulled && !trigger_was_down && (carrying || view.reloading)) {
            play_here(Sound::dry_fire, 0.6f);
        }
        trigger_was_down = pulled;
        next_shot = std::max(next_shot, -0.1f);

        if (view.reloading && !is_down) {
            if (!was_reloading) {
                reload = 0.0f;
                play_here(Sound::magazine_out, 0.8f, 1.0f, 0.28f);
                play_here(Sound::magazine_in, 0.9f, 1.0f, 1.08f);
            }
            reload = std::min(reload + seconds * sim::ticks_per_second / static_cast<float>(sim::reload_time), 0.86f);
        } else if (reload >= 0.0f) {
            reload = reload < 0.6f || reload >= 1.0f ? -1.0f : reload + seconds * 1.6f;
        }
        was_reloading = view.reloading;

        hands.time = time;
        hands.stride = stride;
        hands.speed = speed;
        const float swing = std::max(seconds, 0.004f);
        hands.turn_x = towards(hands.turn_x, std::clamp(self.turned_x / swing * 0.16f, -1.0f, 1.0f), 9.0f, seconds);
        hands.turn_y = towards(hands.turn_y, std::clamp(self.turned_y / swing * 0.16f, -1.0f, 1.0f), 9.0f, seconds);
        hands.recoil = towards(hands.recoil, 0.0f, 20.0f, seconds);
        hands.fall = towards(hands.fall, 0.0f, 8.0f, seconds);
        hands.reload = reload;
        hands.carry = towards(hands.carry, carrying ? 1.0f : 0.0f, 9.0f, seconds);
        const bool over = view.phase == sim::Phase::cleared || view.phase == sim::Phase::failed || view.phase == sim::Phase::won;
        hands.lowered = towards(hands.lowered, is_down || !own || over ? 1.0f : 0.0f, over ? 4.0f : 8.0f, seconds);
    }
    bool own_shot = false;

    // From the player's own eyes to the second camera, or back.
    void cut(bool to_second, sim::NetId self) {
        watching = to_second;
        eye_known = false;
        kick = shake = hurt = struck_strength = own_flash = was_up = 0.0f;
        own_shot = false;
        if (const auto body = people.find(self); body != people.end()) {
            things.get<Motion>(body->second).fresh = true;  // seen elsewhere from now on
        }
        if (to_second) {
            kills = 255;  // this one has a sound of its own
            play_here(Sound::kill_cam);
        }
    }
    void watch(const KillCam& cam, const sim::Snapshot& view) {
        for (const sim::MonsterState& m : view.monsters) {
            if (m.id == cam.monster()) {
                watched = m.position;
            }
        }
        const KillCam::View shot = cam.view(watched);
        scene.camera = {shot.position, shot.yaw, shot.pitch, 0.035f, shot.vertical_fov};
        // A lamp beside the camera, so that nothing about it stays in the dark.
        const Vec3 lamp_at = shot.position + math::right_direction(shot.yaw) * 0.8f + Vec3{0, 0.9f, 0};
        const Vec3 beam = watched + Vec3{0, 0.1f, 0} - lamp_at;
        const float strength = 26.0f * std::clamp(math::dot(beam, beam) / 10.0f, 0.6f, 3.2f);  // as bright from further away
        scene.flashlights.insert(scene.flashlights.begin(), {lamp_at, math::normalize(beam), strength});
    }

    void show_hands() {
        if (hands.lowered > 0.97f || watching) {
            return;
        }
        const Mat4 camera = camera_place();
        const FirstPersonPose pose = pose_first_person(hands);
        const auto hold = [&](MeshId mesh, const Mat4& at, Rgb glow = {0, 0, 0}) {
            scene.in_hand.push_back({.mesh = mesh, .first_bone = push(Part::hands, static_cast<std::uint32_t>(scene.in_hand.size()), camera * at), .glow = glow});
        };
        if (hands.carry < 0.90f) {
            hold(rifle, pose.rifle);
            hold(magazine, pose.magazine);
            hold(lamp, pose.rifle);
            hold(left_arm, pose.left_arm);
        }
        hold(right_arm, pose.right_arm);
        if (hands.carry > 0.05f) {
            hold(can, pose.can);
        }
        if (own_shot) {
            own_shot = false;
            const Vec3 at = own_muzzle();
            speck(ParticleKind::flash, at, {}, between(0.10f, 0.17f), 0.05f, 0.8f, {50, 28, 11});
            puff(at, math::look_direction(scene.camera.yaw, scene.camera.pitch) * 1.0f + Vec3{0, 0.4f, 0}, 0.03f, 0.45f, 0.07f, {0.6f, 0.6f, 0.6f}, 0.22f);
        }
    }

    void feel(const sim::Snapshot& view, const sim::PlayerStatus* status, float seconds) {
        hurt = towards(hurt, 0.0f, 1.6f, seconds);
        struck_strength = towards(struck_strength, 0.0f, 1.4f, seconds);
        const bool is_down = status && status->down;
        if (status) {
            if (status->warnings > warnings) {
                play_here(Sound::warned);
            }
            warnings = status->warnings;
            if (status->kills > kills) {
                play_here(Sound::kill);
            }
            kills = status->kills;
        }
        const float weak = status && !is_down ? std::clamp(1.0f - static_cast<float>(status->health) / 45.0f, 0.0f, 1.0f) : 0.0f;
        const float fear = view.phase == sim::Phase::playing || view.phase == sim::Phase::boss || view.phase == sim::Phase::leaving
                               ? static_cast<float>(view.pulse) / 255.0f : 0.0f;
        dread = towards(dread, is_down ? 0.0f : fear, 3.0f, seconds);
        // The heart: the closer it is, the faster and louder.
        beat += seconds * mix(0.95f, 2.6f, dread);
        if (beat >= 1.0f) {
            beat = 0.0f;
            if (dread > 0.06f) {
                play_here(Sound::heartbeat, 0.25f + 0.85f * dread, 0.95f + 0.1f * dread);
            }
            // The server does not say where your own hunter is. But you can hear that it is.
            if (dread > 0.5f && between(0, 1) < 0.30f) {
                play_here(Sound::breath, 0.8f * dread, between(0.9f, 1.05f), 0.3f);
            }
        }
        // Everything alive that is near counts, the boss for all of it.
        float near = 0.0f;
        for (const sim::MonsterState& m : view.monsters) {
            if (m.action != MonsterAction::dying && !m.shadow_only) {
                near += std::clamp(1.4f - math::length(m.position - scene.camera.position) / 24.0f, 0.0f, 1.0f);
            }
        }
        const bool peace = view.phase == sim::Phase::waiting || view.phase == sim::Phase::briefing || view.phase == sim::Phase::cleared ||
                           view.phase == sim::Phase::failed || view.phase == sim::Phase::won;
        heat = peace ? 0.0f : view.phase == sim::Phase::boss ? 1.0f : std::max(std::clamp(near / 2.5f, 0.0f, 1.0f), view.phase == sim::Phase::leaving ? 0.7f : 0.0f);
        scene.dread = dread * (0.75f + 0.25f * std::exp(-beat * 5.0f));
        scene.hurt = std::max(hurt, 0.45f * weak);
        scene.gray = towards(scene.gray, is_down || view.phase == sim::Phase::failed ? 0.75f : 0.0f, 2.5f, seconds);
        if (watching) {
            scene.dread = scene.hurt = scene.gray = 0.0f;
        }
    }
};

Stage::Stage(render::WorldRenderer& renderer, const Models& models) : impl_(std::make_unique<Impl>()) {
    Impl& s = *impl_;
    for (std::size_t i = 0; i < s.bodies.size(); ++i) {
        s.bodies[i] = s.add(renderer, models.bodies[i]);
    }
    s.rifle = renderer.add_mesh(models.rifle.body);
    s.magazine = renderer.add_mesh(models.rifle.magazine);
    s.lamp = renderer.add_mesh(models.rifle.lamp);
    s.left_arm = renderer.add_mesh(models.arms.left);
    s.right_arm = renderer.add_mesh(models.arms.right);
    s.can = renderer.add_mesh(models.can);
    s.beacon = renderer.add_mesh(models.beacon);
    s.bulb = renderer.add_mesh(models.bulb);
}
Stage::~Stage() = default;

void Stage::clear() {
    Impl fresh;
    Impl& s = *impl_;
    fresh.bodies = s.bodies;
    fresh.rifle = s.rifle;
    fresh.magazine = s.magazine;
    fresh.lamp = s.lamp;
    fresh.left_arm = s.left_arm;
    fresh.right_arm = s.right_arm;
    fresh.can = s.can;
    fresh.beacon = s.beacon;
    fresh.bulb = s.bulb;
    fresh.time = s.time;
    *impl_ = std::move(fresh);
}

const render::Scene& Stage::scene() const { return impl_->scene; }
render::Scene& Stage::scene() { return impl_->scene; }
std::vector<Cue> Stage::take_cues() { return std::exchange(impl_->cues, {}); }
const std::vector<Label>& Stage::labels() const { return impl_->labels; }
float Stage::heat() const { return impl_->heat; }
float Stage::struck_from() const { return impl_->struck_from; }
float Stage::struck_strength() const { return impl_->struck_strength; }

void Stage::update(const sim::Snapshot& view, std::span<const sim::Event> events, const Self& self, float seconds) {
    Impl& s = *impl_;
    seconds = std::clamp(seconds, 0.0001f, 0.1f);
    ++s.frame;
    s.time += seconds;
    const bool fresh_start = view.phase == sim::Phase::briefing && s.phase != sim::Phase::briefing;
    if (view.level != s.level || fresh_start) {
        s.enter(view.level);
        s.eye_known = false;
    }
    if ((self.kill_cam != nullptr) != s.watching) {
        s.cut(self.kill_cam != nullptr, view.self);
    }
    if (view.phase != s.phase && !s.watching) {
        if (view.phase == sim::Phase::playing && s.phase == sim::Phase::briefing) s.play_here(Sound::begin);
        if (view.phase == sim::Phase::cleared) s.play_here(Sound::cleared);
        if (view.phase == sim::Phase::failed) s.play_here(Sound::failed);
        if (view.phase == sim::Phase::won) s.play_here(Sound::won);
        s.phase = view.phase;
    }

    render::Scene& scene = s.scene;
    scene.time = s.time;
    scene.bones.clear();
    scene.bones_before.clear();
    std::swap(s.bones_last, s.bones_now);
    s.bones_now.clear();
    scene.instances.clear();
    scene.in_hand.clear();
    scene.flashlights.clear();
    scene.feet.clear();
    scene.particles.clear();
    s.labels.clear();

    const auto own = std::find_if(view.characters.begin(), view.characters.end(), [&](const sim::CharacterState& c) { return c.id == view.self; });
    const sim::CharacterState* me = own == view.characters.end() ? nullptr : &*own;
    const sim::PlayerId my_id = me ? me->look : sim::no_player;
    const auto status = std::find_if(view.team.begin(), view.team.end(), [&](const sim::PlayerStatus& p) { return p.id == my_id; });

    if (me) {
        const bool was_carrying = s.hands.carry > 0.5f;
        if (s.watching) {
            s.show_person(*me, false, me->position, me->yaw, me->pitch, seconds);  // as the others see it
        } else {
            s.show_person(*me, true, self.has_position ? self.position : me->position, self.yaw, self.pitch, seconds);
        }
        if (me->carrying && !was_carrying && s.hands.carry < 0.1f) {
            s.play_here(Sound::pick_up);
        }
        if (me->down != s.was_down) {
            s.play_here(me->down ? Sound::down : Sound::revived);
            s.was_down = me->down;
        }
    }
    if (s.watching) {
        s.watch(*self.kill_cam, view);
    } else {
        s.see(view, me, self, seconds);
    }

    // The player's own lamp comes first.
    if (!s.sunny() && me && !s.watching) {
        const Mat4 camera = s.camera_place();
        const float lit = me->down ? 8.0f : 24.0f;
        scene.flashlights.push_back({math::transform_point(camera, {0.14f, -0.12f, -0.15f}),
                                     math::normalize(math::transform_direction(camera, {0.012f * s.hands.turn_x, 0, -1})), lit * (1.0f + 2.0f * s.own_flash)});
    }
    for (const sim::CharacterState& state : view.characters) {
        if (&state != me) {
            s.show_person(state, false, state.position, state.yaw, state.pitch, seconds);
        }
    }
    for (const sim::MonsterState& state : view.monsters) {
        s.show_monster(state, seconds);
    }
    for (const sim::Event& event : events) {
        s.react(event, s.watching ? sim::no_player : my_id, self);
    }
    for (const sim::PlayerId shooter : std::exchange(s.flashes, {})) {
        std::vector<Mat4> rifles;
        s.things.each<Person>([&](ecs::Entity, const Person& p) {
            if (p.look == shooter && p.flash > 0.9f) {
                rifles.push_back(p.rifle);
            }
        });
        for (const Mat4& place : rifles) {
            s.muzzle_flash(place);
        }
    }
    s.show_bullets(view, s.watching ? sim::no_player : my_id);
    s.show_jobs(view);
    s.forget_missing();
    s.show_hands();
    s.weather(view, seconds);
    s.move_specks(seconds);
    s.feel(view, status == view.team.end() ? nullptr : &*status, seconds);

    // Only a few lamps can cast shadows: the nearest matter most.
    if (scene.flashlights.size() > 4) {
        const Vec3 eye = scene.camera.position;
        std::sort(scene.flashlights.begin() + 1, scene.flashlights.end(), [&](const render::Flashlight& a, const render::Flashlight& b) {
            return math::length(a.position - eye) < math::length(b.position - eye);
        });
        scene.flashlights.resize(4);
    }
    scene.marks = s.marks;
    scene.ripples = s.ripples;
}

}  // namespace client
