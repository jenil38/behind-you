#pragma once

#include <cstdint>
#include <map>
#include <random>
#include <span>
#include <string>
#include <string_view>

#include "render/lettering.hpp"
#include "render/mesh_builder.hpp"
#include "render/world_renderer.hpp"
#include "sim/level.hpp"

namespace client {

using math::Vec3;
using render::Material;
using render::Rgb;
using render::rgb;

// Something printed, ready to be stuck onto surfaces.
struct Patch {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    float shape = 1.0f;  // width / height
    // The left part of it, for lines cut to length.
    Patch part(float share) const { return {u0, v0, u0 + (u1 - u0) * share, v1, shape * share}; }
};

// The tools for building a level: a mesh builder, a sheet for signs and dice.
class Kit {
public:
    explicit Kit(const sim::Level& level, unsigned seed);

    const sim::Level& level;
    render::LevelLook look;
    render::MeshBuilder build;
    std::mt19937 random;

    float between(float low, float high);
    int pick(int count) { return std::uniform_int_distribution<int>(0, count - 1)(random); }

    // Chooses what the following shapes are made of.
    void use(Material material, Rgb tint = {}, float occlusion = 1.0f);
    // A box that only exists for looks, but still blocks and bounces light.
    int solid(Vec3 center, Vec3 half, Rgb albedo);

    // Prints words, or whatever `draw` paints into an area of the given size. Equal
    // words are printed only once; so are drawings with the same name.
    Patch words(std::string_view text, std::uint32_t color, int height,
                render::Painter::Face face = render::Painter::Face::condensed);
    template <typename Draw>
    Patch drawing(const std::string& name, int width, int height, Draw draw) {
        const auto known = printed_.find(name);
        if (known != printed_.end()) {
            return known->second;
        }
        const auto [x, y] = reserve(width, height);
        sheet_.clip(x, y, width, height);
        draw(sheet_, x, y);
        return printed_[name] = patch_at(x, y, width, height);
    }

    // Sticks a patch on a surface that faces cross(right, up), centred on a point.
    // `wear` from 0 (new) to 1 (mostly gone).
    void stick(const Patch& patch, Vec3 center, Vec3 right, Vec3 up, float height, float wear = 0.5f,
               Rgb tint = {}, int box = -1);
    // The same on corrugated steel: `line` starts at `corner` and runs along `right`.
    void stick_on_waves(const Patch& patch, Vec3 corner, Vec3 right, Vec3 up, const std::vector<Vec3>& line,
                        float from, float base, float height, float wear, Rgb tint, int box);

    // Shapes that turn up everywhere.
    void bolt(Vec3 at, Vec3 facing, float size = 0.012f);
    void cable(Vec3 from, Vec3 to, float sag, float radius = 0.012f);
    void louvres(Vec3 center, Vec3 right, Vec3 up, float width, float height, int count);
    // A strip lamp shining along `facing`, with its housing.
    void strip_lamp(Vec3 center, Vec3 along, Vec3 facing, float length, Rgb color, float brightness, bool failing);
    // A hollow tube bent through the points, with flanges bolted together at both ends.
    void flanged_pipe(std::span<const Vec3> points, float radius, Rgb paint);
    void hand_wheel(Vec3 center, Vec3 facing, float radius, Rgb paint);
    // A round dial; `value` from 0 to 1 is where its needle stands.
    void gauge(Vec3 center, Vec3 facing, float radius, float value);
    // A closed steel cabinet for wiring. Stands on `base`, its door towards `facing`.
    void cabinet(Vec3 base, Vec3 facing, Vec3 size, Rgb paint);
    // A sheet of metal with something printed on it, facing cross(right, up).
    void plate(const Patch& patch, Vec3 center, Vec3 right, Vec3 up, float height, float wear, int box = -1);
    // One side of a box between two heights: 0 to 3 for +x, -x, +z, -z. `from` and `to`
    // limit it along the other horizontal axis.
    void side_of(int box, int side, float low, float high, float from = -1000.0f, float to = 1000.0f);
    // A wide lamp on a bracket, tilted towards `target`.
    void flood_lamp(Vec3 center, Vec3 target, float size, Rgb color, float brightness, bool failing);

    render::LevelLook finish();

private:
    std::pair<int, int> reserve(int width, int height);
    Patch patch_at(int x, int y, int width, int height) const;

    render::MeshBuilder prints_;
    std::map<std::string, Patch> printed_;
    render::Painter sheet_{2048, 2048};
    int shelf_x_ = 4;
    int shelf_y_ = 4;
    int shelf_height_ = 0;
};

// Shapes used by more than one level. All stand on `base`.
void oil_drum(Kit& kit, Vec3 base, Rgb paint, float turn = 0.0f);
void pallet(Kit& kit, Vec3 base, float turn);
void wooden_crate(Kit& kit, int box);
void concrete_barrier(Kit& kit, int box);
void rubbish(Kit& kit, Vec3 low, Vec3 high, int count);  // small litter on the ground
void shipping_container(Kit& kit, int box, int brand);
void big_shed(Kit& kit, Vec3 base, Vec3 size, float turn, Rgb paint);  // for the distance

}  // namespace client
