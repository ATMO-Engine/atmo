#include "sprite_frames.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <stdexcept>
#include <utility>

namespace atmo::core::resource
{
    namespace
    {
        constexpr int FRAME_BORDER = 1;

        struct AtlasGrid {
            int columns = 0;
            int rows = 0;
        };

        /**
         * @brief Picks the grid closest to a square
         */
        AtlasGrid MakeGrid(int frame_count, types::Vector2i cell, int max_size)
        {
            const int max_columns = max_size / cell.x;
            const int max_rows = max_size / cell.y;
            if (static_cast<std::int64_t>(max_columns) * max_rows < frame_count)
                throw std::runtime_error(std::format("{} frames of {}x{} don't fit in a {}x{} texture", frame_count, cell.x, cell.y, max_size, max_size));

            const double square = std::ceil(std::sqrt(static_cast<double>(frame_count) * cell.y / cell.x));
            const int fewest_columns = (frame_count + max_rows - 1) / max_rows;
            const int columns = std::clamp(static_cast<int>(square), fewest_columns, std::min(max_columns, frame_count));
            return { columns, (frame_count + columns - 1) / columns };
        }

        void CopyFrame(SpriteAtlas &atlas, const image::extension::Frame &frame, types::Vector2i frame_size, types::Vector2i origin, int border)
        {
            const auto width = static_cast<std::size_t>(atlas.size.x);

            for (int y = -border; y < frame_size.y + border; ++y) {
                const auto &row = frame.frame[static_cast<std::size_t>(std::clamp(y, 0, frame_size.y - 1))];
                for (int x = -border; x < frame_size.x + border; ++x) {
                    const auto rgba = image::extension::ToRgba8(row[static_cast<std::size_t>(std::clamp(x, 0, frame_size.x - 1))]);
                    const std::size_t pixel = (static_cast<std::size_t>(origin.y + y) * width) + static_cast<std::size_t>(origin.x + x);
                    std::memcpy(atlas.pixels.data() + (pixel * rgba.size()), rgba.data(), rgba.size());
                }
            }
        }
    } // namespace

    SpriteFrames::SpriteFrames(std::shared_ptr<Texture2d> texture, types::Vector2i frame_size, std::vector<SpriteAnimation> animations) noexcept :
        m_texture(std::move(texture)), m_frame_size(frame_size), m_animations(std::move(animations))
    {
    }

    const std::shared_ptr<Texture2d> &SpriteFrames::texture() const noexcept
    {
        return m_texture;
    }

    types::Vector2i SpriteFrames::frameSize() const noexcept
    {
        return m_frame_size;
    }

    const std::vector<SpriteAnimation> &SpriteFrames::animations() const noexcept
    {
        return m_animations;
    }

    const SpriteAnimation *SpriteFrames::findAnimation(std::string_view name) const noexcept
    {
        auto it = std::find_if(m_animations.begin(), m_animations.end(), [&](const SpriteAnimation &animation) { return animation.name == name; });
        return it != m_animations.end() ? &*it : nullptr;
    }

    SpriteAtlas SpriteFrames::PackAtlas(const image::extension::AtmoFormat &image, int max_size)
    {
        int frame_count = 0;
        for (const auto &animation : image.animations()) frame_count += animation.frame_nb;
        if (frame_count == 0)
            throw std::runtime_error("the image has no frame");

        const types::Vector2i frame_size{ image.width(), image.height() };
        const int border = frame_count > 1 ? FRAME_BORDER : 0;
        const types::Vector2i cell{ frame_size.x + (2 * border), frame_size.y + (2 * border) };
        const AtlasGrid grid = MakeGrid(frame_count, cell, max_size);

        SpriteAtlas atlas;
        atlas.size = { grid.columns * cell.x, grid.rows * cell.y };
        atlas.pixels.resize(static_cast<std::size_t>(atlas.size.x) * static_cast<std::size_t>(atlas.size.y) * 4);

        int index = 0;
        for (const auto &source : image.animations()) {
            if (source.frame_nb == 0)
                continue;

            SpriteAnimation animation{ .name = source.name, .fps = source.fps, .loop = source.loop, .frames = {} };
            for (const auto &frame : image.renderAnimation(source)) {
                const types::Vector2i origin{ ((index % grid.columns) * cell.x) + border, ((index / grid.columns) * cell.y) + border };
                CopyFrame(atlas, frame, frame_size, origin, border);
                animation.frames.push_back(
                    { { static_cast<float>(origin.x), static_cast<float>(origin.y) }, { static_cast<float>(frame_size.x), static_cast<float>(frame_size.y) } });
                ++index;
            }
            atlas.animations.push_back(std::move(animation));
        }
        return atlas;
    }
} // namespace atmo::core::resource
