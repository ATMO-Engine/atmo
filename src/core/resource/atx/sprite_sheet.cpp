#include "sprite_sheet.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include "SDL3/SDL_pixels.h"

namespace atmo::image::extension
{
    namespace
    {
        /**
         * @return Number of sprites that fit in a row or a column
         */
        int CellCount(int sheet, int frame, int margin, int spacing)
        {
            const int available = sheet - margin;
            if (frame < 1 || margin < 0 || spacing < 0 || available < frame)
                return 0;
            return 1 + (available - frame) / (frame + spacing);
        }
    } // namespace

    std::vector<core::types::Vector2i> SheetCells(core::types::Vector2i sheet_size, const SheetGrid &grid)
    {
        const int columns = CellCount(sheet_size.x, grid.frame_size.x, grid.margin.x, grid.spacing.x);
        const int rows = CellCount(sheet_size.y, grid.frame_size.y, grid.margin.y, grid.spacing.y);

        std::vector<core::types::Vector2i> cells;
        cells.reserve(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column)
                cells.push_back({ grid.margin.x + column * (grid.frame_size.x + grid.spacing.x), grid.margin.y + row * (grid.frame_size.y + grid.spacing.y) });
        return cells;
    }

    core::types::Vector2i GuessFrameSize(core::types::Vector2i sheet_size)
    {
        if (sheet_size.y > 0 && sheet_size.x > sheet_size.y && sheet_size.x % sheet_size.y == 0)
            return { sheet_size.y, sheet_size.y };
        if (sheet_size.x > 0 && sheet_size.y > sheet_size.x && sheet_size.y % sheet_size.x == 0)
            return { sheet_size.x, sheet_size.x };
        return sheet_size;
    }

    AtmoFormat SliceSpriteSheet(const SDL_Surface &sheet, const SheetGrid &grid, int frame_count)
    {
        const int frame_width = grid.frame_size.x;
        const int frame_height = grid.frame_size.y;
        if (sheet.format != SDL_PIXELFORMAT_RGBA32)
            throw std::invalid_argument("the sheet is not in the RGBA32 format");
        if (frame_width < 1 || frame_width > MAX_FRAME_SIZE || frame_height < 1 || frame_height > MAX_FRAME_SIZE)
            throw std::invalid_argument(std::format("frame size {}x{} not within 1-{} px range", frame_width, frame_height, MAX_FRAME_SIZE));
        if (grid.margin.x < 0 || grid.margin.y < 0 || grid.spacing.x < 0 || grid.spacing.y < 0)
            throw std::invalid_argument("margins and spacings can't be negative");
        if (frame_count < 1 || static_cast<std::uint32_t>(frame_count) > MAX_FRAME_COUNT)
            throw std::invalid_argument(std::format("frame count {} not within 1-{} range", frame_count, MAX_FRAME_COUNT));

        const auto cells = SheetCells({ sheet.w, sheet.h }, grid);
        if (static_cast<std::size_t>(frame_count) > cells.size())
            throw std::invalid_argument(
                std::format(
                    "a {}x{} sheet only holds {} frames of {}x{}, {} requested", sheet.w, sheet.h, cells.size(), frame_width, frame_height, frame_count));

        AtmoFormat image;
        image.reset(static_cast<std::uint16_t>(frame_width), static_cast<std::uint16_t>(frame_height));
        image.setFrameNumber(static_cast<std::uint8_t>(frame_count));

        const auto *pixels = static_cast<const std::uint8_t *>(sheet.pixels);
        for (int f = 0; f < frame_count; ++f) {
            image.selectFrame(static_cast<std::uint8_t>(f));
            auto &frame = image.currentFrame()->frame;
            const auto origin = cells[static_cast<std::size_t>(f)];

            for (int y = 0; y < frame_height; ++y)
                for (int x = 0; x < frame_width; ++x) {
                    const std::uint8_t *px = pixels + (static_cast<std::size_t>(origin.y + y) * sheet.pitch) + (static_cast<std::size_t>(origin.x + x) * 4);
                    frame[y][x] = { px[0] / 255.0f, px[1] / 255.0f, px[2] / 255.0f, px[3] / 255.0f };
                }
        }

        image.selectFrame(0);
        return image;
    }
} // namespace atmo::image::extension
