#pragma once

#include <cstdint>
#include <vector>

namespace render::title_face {

// The lettering of the titles, made for this game: narrow capitals as if cut with a
// knife, broad on the way down and thin across, with worn edges. There are capitals,
// digits and a few signs; small letters look like capitals.

// How far it is to the next letter, in line heights.
float advance(char c);

// One letter for lines of this many pixels, in a picture of `width` by `height` pixels,
// first row at the top. (left, top) is where the letter begins and the line has its top.
std::vector<std::uint8_t> draw(char c, int pixels, int left, int top, int width, int height);

}  // namespace render::title_face
