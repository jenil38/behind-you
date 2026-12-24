#pragma once

#include <array>
#include <cstdint>

namespace render {

// What a surface is made of. The shaders draw each one's texture at start-up.
enum class Material : std::uint8_t {
    asphalt,
    concrete,
    brick,
    painted_metal,
    steel,
    wood,
    tiles,
    fabric,
    polymer,
    skin,
    hide,
    glass,
    wire,   // chain-link mesh, open between the wires
    print,  // takes its colours from LevelLook::picture
};

struct MaterialInfo {
    const char* name;  // as the shaders spell it
    float tile;        // metres covered by one repeat of the texture
};

// In the order of the enum.
inline constexpr std::array material_info{
    MaterialInfo{"ASPHALT", 2.0f},       MaterialInfo{"CONCRETE", 2.0f},
    MaterialInfo{"BRICK", 1.8f},         MaterialInfo{"PAINTED_METAL", 2.0f},
    MaterialInfo{"STEEL", 1.0f},         MaterialInfo{"WOOD", 1.0f},
    MaterialInfo{"TILES", 1.2f},         MaterialInfo{"FABRIC", 0.4f},
    MaterialInfo{"POLYMER", 0.2f},       MaterialInfo{"SKIN", 0.6f},
    MaterialInfo{"HIDE", 0.6f},          MaterialInfo{"GLASS", 2.0f},
    MaterialInfo{"WIRE", 0.4f},          MaterialInfo{"PRINT", 1.0f},
};

}  // namespace render
