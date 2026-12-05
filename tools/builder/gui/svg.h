#pragma once

// The logos in docs/logo, rasterized with nanosvg (gui/nanosvg) at the size they are shown.

#include <cstdint>
#include <string_view>
#include <vector>

namespace Svg
{
    struct Image
    {
        int width = 0, height = 0;
        std::vector<uint8_t> rgba; // straight (not premultiplied) alpha
    };

    // `svg` scaled to `width` pixels; the height follows the aspect ratio. Empty when it does not parse.
    Image Rasterize(std::string_view svg, int width);
}
