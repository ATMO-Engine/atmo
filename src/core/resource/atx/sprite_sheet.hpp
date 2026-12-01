#pragma once

#include <vector>

#include "SDL3/SDL_surface.h"
#include "core/resource/atx/atmo_format.hpp"
#include "core/types.hpp"

namespace atmo::image::extension
{
    /**
     * @brief How the sprites of a sheet are laid out, in pixels
     */
    struct SheetGrid {
        core::types::Vector2i frame_size;
        core::types::Vector2i margin;
        core::types::Vector2i spacing;
    };

    /**
     * @return Top left corner of every sprite that is entirely in the sheet, left to right then top to bottom. Empty if a
     * size is not positive or a margin or spacing is negative.
     */
    std::vector<core::types::Vector2i> SheetCells(core::types::Vector2i sheet_size, const SheetGrid &grid);

    /**
     * @brief Guesses the size of a sprite from the size of the sheet
     *
     * A sheet that is a row or a column of squares holds square sprites. Any other sheet is a single sprite.
     */
    core::types::Vector2i GuessFrameSize(core::types::Vector2i sheet_size);

    /**
     * @brief Slices a sprite sheet into a single animation of a single layer, with one frame per sprite
     *
     * Sprites are taken in the order of SheetCells.
     *
     * @param sheet Surface in the SDL_PIXELFORMAT_RGBA32 format
     * @param grid Layout of the sprites
     * @param frame_count Number of sprites to take
     * @exception std::invalid_argument If the surface has another format or the slicing doesn't fit in the sheet
     */
    AtmoFormat SliceSpriteSheet(const SDL_Surface &sheet, const SheetGrid &grid, int frame_count);
} // namespace atmo::image::extension
