#include "client/plan.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace client {

using render::Color;
using sim::Prop;

const ArenaInfo& arena_info(int level) {
    static constexpr std::array all{
        ArenaInfo{"By the harbour", "Sunset", "Stalkers, crawlers",
                  "Point at a monster and press the right mouse button to warn whoever it hunts.", "FUEL", {0.30f, 0.29f, 0.29f, 1}},
        ArenaInfo{"Under the city", "Lamps, knee-deep water", "Stalkers, crawlers, mimics",
                  "Two of the same friend? One of them is not your friend.", "PUMP", {0.24f, 0.36f, 0.33f, 1}},
        ArenaInfo{"On the river", "Daytime storm", "Everything, and the Warden",
                  "Two breakers at the same moment: split up, but not too far.", "BREAKER", {0.26f, 0.29f, 0.34f, 1}},
        ArenaInfo{"In the desert", "Bright morning", "Everything, and the Warden",
                  "It is a long way across. Go in pairs, and cut through the plane.", "RADIO", {0.66f, 0.50f, 0.31f, 1}},
    };
    return all[std::min(static_cast<std::size_t>(std::max(level, 0)), all.size() - 1)];
}

Plan Plan::whole(const sim::Level& level, float x, float y, float width, float height) {
    const float across = level.high.x - level.low.x;
    const float deep = level.high.z - level.low.z;
    return {x, y, width, height, std::min(width / across, height / deep), (level.low.x + level.high.x) / 2, (level.low.z + level.high.z) / 2};
}

Plan Plan::around(const sim::Level& level, float x, float y, float width, float height, float least, math::Vec3 center) {
    Plan plan = whole(level, x, y, width, height);
    if (plan.scale >= least) {
        return plan;
    }
    plan.scale = least;
    const auto keep = [](float at, float low, float high, float half) {
        return high - low <= half * 2 ? (low + high) / 2 : std::clamp(at, low + half, high - half);
    };
    plan.middle_x = keep(center.x, level.low.x, level.high.x, width / 2 / least);
    plan.middle_z = keep(center.z, level.low.z, level.high.z, height / 2 / least);
    return plan;
}

float Plan::across_inside(math::Vec3 p, float margin) const { return std::clamp(across(p), x + margin, x + width - margin); }
float Plan::down_inside(math::Vec3 p, float margin) const { return std::clamp(down(p), y + margin, y + height - margin); }

namespace {

// How a thing looks from above. Alpha 0 leaves it out.
Color color_of(Prop prop) {
    switch (prop) {
        case Prop::ground:
        case Prop::ceiling: return {0, 0, 0, 0};
        case Prop::wall:
        case Prop::inner_wall:
        case Prop::hangar_wall: return {0.80f, 0.82f, 0.80f, 1};
        case Prop::fence: return {0.70f, 0.72f, 0.70f, 0.7f};
        case Prop::container: return {0.66f, 0.33f, 0.22f, 1};
        case Prop::crate: return {0.60f, 0.45f, 0.28f, 1};
        case Prop::barrier:
        case Prop::sandbags: return {0.86f, 0.80f, 0.62f, 1};
        case Prop::generator:
        case Prop::truck: return {0.90f, 0.66f, 0.16f, 1};
        case Prop::train:
        case Prop::train_side: return {0.74f, 0.82f, 0.90f, 1};
        case Prop::train_floor: return {0.34f, 0.42f, 0.50f, 1};
        case Prop::train_roof: return {0.74f, 0.82f, 0.90f, 0.12f};
        case Prop::hangar_roof: return {0.60f, 0.76f, 0.80f, 0.22f};
        case Prop::aircraft_floor: return {0.42f, 0.44f, 0.46f, 1};
        case Prop::aircraft_roof: return {0.95f, 0.95f, 0.92f, 0.25f};
        case Prop::aircraft_wing: return {0.95f, 0.95f, 0.92f, 0.55f};
        case Prop::aircraft_side:
        case Prop::aircraft_nose: return {0.95f, 0.95f, 0.92f, 1};
        case Prop::aircraft_engine: return {0.85f, 0.40f, 0.16f, 0.9f};
        case Prop::transformer:
        case Prop::turbine: return {0.30f, 0.56f, 0.58f, 1};
        case Prop::pump:
        case Prop::breaker:
        case Prop::radio: return {0.95f, 0.60f, 0.20f, 1};
        case Prop::tower:
        case Prop::building:
        case Prop::tank: return {0.90f, 0.86f, 0.78f, 1};
        case Prop::plinth:
        case Prop::stairs: return {0.52f, 0.56f, 0.54f, 1};
        case Prop::rubble: return {0.45f, 0.42f, 0.38f, 1};
        default: return {0.62f, 0.64f, 0.62f, 1};
    }
}

}  // namespace

void draw_plan(render::Overlay& draw, const sim::Level& level, const Plan& plan, Color ground, float strength) {
    const auto block = [&](float x0, float z0, float x1, float z1, Color color) {
        const float left = std::max(plan.x, plan.across({x0, 0, 0}));
        const float right = std::min(plan.x + plan.width, plan.across({x1, 0, 0}));
        const float top = std::max(plan.y, plan.down({0, 0, z0}));
        const float bottom = std::min(plan.y + plan.height, plan.down({0, 0, z1}));
        if (right > left && bottom > top) {
            draw.rectangle(left, top, std::max(right - left, 1.0f), std::max(bottom - top, 1.0f), {color.r, color.g, color.b, color.a * strength});
        }
    };
    block(level.low.x, level.low.z, level.high.x, level.high.z, ground);
    const bool airfield = std::any_of(level.boxes.begin(), level.boxes.end(), [](const sim::LevelBox& b) { return b.prop == Prop::aircraft_floor; });
    if (airfield) {
        // The runway is only paint on the ground, but everybody looks for it first.
        block(-40, -18, 32, -6.5f, {0.62f, 0.60f, 0.56f, 1});
        block(level.low.x, -6.5f, level.high.x, 10.5f, {0.30f, 0.30f, 0.31f, 1});
        for (float x = -49; x < 50; x += 8) {
            block(x, 1.5f, x + 4.5f, 2.5f, {0.92f, 0.92f, 0.88f, 0.9f});
        }
    }
    // Low things first, so that whatever is above covers them.
    std::vector<const sim::LevelBox*> order;
    for (const sim::LevelBox& box : level.boxes) {
        order.push_back(&box);
    }
    const auto top_of = [](const sim::LevelBox* b) { return b->box.center.y + b->box.half.y; };
    std::sort(order.begin(), order.end(), [&](const sim::LevelBox* a, const sim::LevelBox* b) { return top_of(a) < top_of(b); });
    for (const sim::LevelBox* box : order) {
        Color color = color_of(box->prop);
        const float base = box->box.center.y - box->box.half.y;
        if (color.a > 0.0f && base > 2.0f && color.a > 0.95f) {
            color.a = 0.30f;  // over a doorway
        }
        if (color.a > 0.0f) {
            block(box->box.center.x - box->box.half.x, box->box.center.z - box->box.half.z, box->box.center.x + box->box.half.x,
                  box->box.center.z + box->box.half.z, color);
        }
    }
}

}  // namespace client
