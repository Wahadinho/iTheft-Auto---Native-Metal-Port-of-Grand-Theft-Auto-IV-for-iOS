#include "svg.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define NANOSVG_IMPLEMENTATION
#include "nanosvg/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg/nanosvgrast.h"

namespace Svg
{
    Image Rasterize(std::string_view svg, int width)
    {
        // nsvgParse changes the text it parses.
        std::string text(svg);
        NSVGimage* parsed = nsvgParse(text.data(), "px", 96.0f);
        if (parsed == nullptr || parsed->width <= 0 || parsed->height <= 0)
        {
            nsvgDelete(parsed);
            return {};
        }
        Image image;
        const float scale = float(width) / parsed->width;
        image.width = width;
        image.height = int(std::lround(parsed->height * scale));
        image.rgba.resize(size_t(image.width) * image.height * 4);
        NSVGrasterizer* rasterizer = nsvgCreateRasterizer();
        nsvgRasterize(rasterizer, parsed, 0, 0, scale, image.rgba.data(), image.width, image.height, image.width * 4);
        nsvgDeleteRasterizer(rasterizer);
        nsvgDelete(parsed);
        return image;
    }
}
