#include "client/level_look.hpp"

#include "looks.hpp"

namespace client {

render::LevelLook make_look(int level) {
    switch (level) {
        case 0: return yard_look();
        case 1: return station_look();
        case 2: return plant_look();
        default: return airfield_look();
    }
}

}  // namespace client
