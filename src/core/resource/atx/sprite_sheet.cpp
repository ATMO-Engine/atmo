#include "sprite_sheet.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include "SDL3/SDL_pixels.h"

namespace atmo::image::extension
{
    AtmoFormat SliceSpriteSheet(const SDL_Surface &sheet, int frame_width, int frame_height, int frame_count)
    {
        if (sheet.format != SDL_PIXELFORMAT_RGBA32)
            throw std::invalid_argument("the sheet is not in the RGBA32 format");
        if (frame_width < 1 || frame_width > MAX_FRAME_SIZE || frame_height < 1 || frame_height > MAX_FRAME_SIZE)
            throw std::invalid_argument(std::format("frame size {}x{} not within 1-{} px range", frame_width, frame_height, MAX_FRAME_SIZE));
        if (frame_count < 1 || static_cast<std::uint32_t>(frame_count) > MAX_FRAME_COUNT)
            throw std::invalid_argument(std::format("frame count {} not within 1-{} range", frame_count, MAX_FRAME_COUNT));

        const int columns = sheet.w / frame_width;
        const int rows = sheet.h / frame_height;
        if (frame_count > columns * rows)
            throw std::invalid_argument(
                std::format(
                    "a {}x{} sheet only holds {} frames of {}x{}, {} requested", sheet.w, sheet.h, columns * rows, frame_width, frame_height, frame_count));

        AtmoFormat image;
        image.reset(static_cast<std::uint16_t>(frame_width), static_cast<std::uint16_t>(frame_height));
        image.setFrameNumber(static_cast<std::uint8_t>(frame_count));

        const auto *pixels = static_cast<const std::uint8_t *>(sheet.pixels);
        for (int f = 0; f < frame_count; ++f) {
            image.selectFrame(static_cast<std::uint8_t>(f));
            auto &frame = image.currentFrame()->frame;
            const int origin_x = (f % columns) * frame_width;
            const int origin_y = (f / columns) * frame_height;

            for (int y = 0; y < frame_height; ++y)
                for (int x = 0; x < frame_width; ++x) {
                    const std::uint8_t *px = pixels + (static_cast<std::size_t>(origin_y + y) * sheet.pitch) + (static_cast<std::size_t>(origin_x + x) * 4);
                    frame[y][x] = { px[0] / 255.0f, px[1] / 255.0f, px[2] / 255.0f, px[3] / 255.0f };
                }
        }

        image.selectFrame(0);
        return image;
    }
} // namespace atmo::image::extension
