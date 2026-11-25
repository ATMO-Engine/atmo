#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/resource/atx/atmo_format.hpp"
#include "core/resource/texture_2d.hpp"
#include "core/types.hpp"
#include "server/rendering/types.hpp"

namespace atmo::core::resource
{
    struct SpriteAnimation {
        std::string name;
        float fps = image::extension::DEFAULT_FPS;
        image::extension::LoopMode loop = image::extension::LoopMode::Loop;

        std::vector<server::rendering::Rect2> frames;
    };

    struct SpriteAtlas {
        types::Vector2i size{};
        std::vector<std::byte> pixels;
        std::vector<SpriteAnimation> animations;
    };

    /**
     * @brief The animations of an .atx file or an image, ready to be drawn
     *
     * Every frame is in a single texture called an atlas. A frame is drawn by showing only its region of the atlas.
     * An image is one animation of one frame, which covers the whole texture.
     */
    class SpriteFrames
    {
    public:
        static constexpr int MAX_ATLAS_SIZE = 16384;

        SpriteFrames(std::shared_ptr<Texture2d> texture, types::Vector2i frame_size, std::vector<SpriteAnimation> animations) noexcept;

        [[nodiscard]] const std::shared_ptr<Texture2d> &texture() const noexcept;
        [[nodiscard]] types::Vector2i frameSize() const noexcept;

        /**
         * @return At least one animation, each with at least one frame given as its region of the texture in pixels
         */
        [[nodiscard]] const std::vector<SpriteAnimation> &animations() const noexcept;

        /**
         * @return nullptr if no animation has this name
         */
        [[nodiscard]] const SpriteAnimation *findAnimation(std::string_view name) const noexcept;

        /**
         * @brief Blends the visible layers of every animation and lays the frames out in a grid
         *
         * The edge pixels of a frame are repeated around it, so a smooth texture filter doesn't show the frame next
         * to it. A frame that is alone has no border. Animations without frames are left out.
         *
         * @param image Image to pack
         * @param max_size Largest width and height of the atlas
         * @exception std::runtime_error If there is no frame, or they don't fit
         */
        static SpriteAtlas PackAtlas(const image::extension::AtmoFormat &image, int max_size = MAX_ATLAS_SIZE);

    private:
        std::shared_ptr<Texture2d> m_texture;
        types::Vector2i m_frame_size;
        std::vector<SpriteAnimation> m_animations;
    };
} // namespace atmo::core::resource
