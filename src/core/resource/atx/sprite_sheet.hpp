#pragma once

#include "SDL3/SDL_surface.h"
#include "core/resource/atx/atmo_format.hpp"

namespace atmo::image::extension
{
    /**
     * @brief Slices a sprite sheet into a single animation of a single layer, with one frame per sprite
     *
     * Sprites are read left to right then top to bottom, starting at the top left corner.
     *
     * @param sheet Surface in the SDL_PIXELFORMAT_RGBA32 format
     * @param frame_width Width of a sprite
     * @param frame_height Height of a sprite
     * @param frame_count Number of sprites to take
     * @exception std::invalid_argument If the surface has another format or the slicing doesn't fit in the sheet
     */
    AtmoFormat SliceSpriteSheet(const SDL_Surface &sheet, int frame_width, int frame_height, int frame_count);
} // namespace atmo::image::extension
