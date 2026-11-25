#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>
#include "SDL3/SDL_rect.h"
#include "core/ecs/entities/2d/entity_2d.hpp"
#include "core/ecs/entities/2d/sprite_2d/sprite_playback.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/resource/material.hpp"
#include "core/resource/sprite_frames.hpp"
#include "meta/meta.hpp"
#include "server/rendering/rid.hpp"
#include "server/rendering/types.hpp"

namespace atmo::core::components
{
    struct Sprite2d {
        std::string texture_path;
        std::string prev_texture_path;
        types::Color modulate{ types::Color::WHITE };
        std::string material_path;
        std::string prev_material_path;
        types::Vector4 custom;
        bool flip_h = false;
        bool flip_v = false;
        std::string animation;
        std::string prev_animation;
        bool autoplay = true;
        float speed_scale = 1.0f;
        float fps = 0.0f;
        int loop = -1;
        std::shared_ptr<resource::SpriteFrames> m_frames;
        std::size_t m_animation = 0;
        SpritePlayback m_playback;
        bool m_playing = false;
        bool m_autoplay_done = false;
        std::shared_ptr<resource::Material> m_material;
        server::rendering::CanvasItemRid m_item;
        server::rendering::Affine2d m_transform;
        server::rendering::MaterialRid m_material_rid;
        types::Color m_modulate{ types::Color::WHITE };
        types::Vector4 m_custom;
        bool m_flip_h = false;
        bool m_flip_v = false;
        bool m_dirty = true;
        types::Vector2 texture_size{ 0.0f, 0.0f };
    };
} // namespace atmo::core::components

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Sprite2d> {
    static constexpr const char *name = "Sprite2d";
    static constexpr const char *category = "2D";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Sprite2d::texture_path>("texture_path").withWidget("file_path"),
        atmo::meta::field<&atmo::core::components::Sprite2d::modulate>("modulate"),
        atmo::meta::field<&atmo::core::components::Sprite2d::material_path>("material_path").withWidget("file_path"),
        atmo::meta::field<&atmo::core::components::Sprite2d::custom>("custom"), atmo::meta::field<&atmo::core::components::Sprite2d::flip_h>("flip_h"),
        atmo::meta::field<&atmo::core::components::Sprite2d::flip_v>("flip_v"),
        atmo::meta::field<&atmo::core::components::Sprite2d::animation>("animation").withTooltip("Name of the animation, empty for the first one"),
        atmo::meta::field<&atmo::core::components::Sprite2d::autoplay>("autoplay"),
        atmo::meta::field<&atmo::core::components::Sprite2d::speed_scale>("speed_scale"),
        atmo::meta::field<&atmo::core::components::Sprite2d::fps>("fps").withTooltip("Frames per second, 0 for the speed of the file"),
        atmo::meta::field<&atmo::core::components::Sprite2d::loop>("loop").withTooltip(
            "-1 for the mode of the file, 0 to play once, 1 to loop, 2 to go back and forth"));
};

namespace atmo::core::ecs::entities
{
    class Sprite2d : public EntityRegistry::Registrable<Sprite2d, Entity2d>
    {
    public:
        using EntityRegistry::Registrable<Sprite2d, Entity2d>::Registrable;

        static void RegisterSystems(flecs::world *world);

        void initialize();

        static constexpr std::string_view LocalName()
        {
            return "Sprite2d";
        }

        void setTexturePath(const std::string &path);
        std::string_view getTexturePath() const noexcept;

        void setMaterialPath(const std::string &path);
        std::string_view getMaterialPath() const noexcept;
        std::shared_ptr<resource::Material> getMaterial() const;

        void setModulate(const types::Color &modulate);
        types::Color getModulate() const noexcept;

        void setCustom(const types::Vector4 &custom);
        types::Vector4 getCustom() const noexcept;

        void setFlipH(bool flip);
        bool isFlippedH() const noexcept;

        void setFlipV(bool flip);
        bool isFlippedV() const noexcept;

        /**
         * @brief Plays an animation from its start, or resumes it if it's the current one
         *
         * Nothing changes if it's already playing, so this can be called every frame. The "animation_finished" signal is
         * emitted when an animation that plays once ends.
         *
         * @param name Animation to play, the current one if empty
         * @return false if there is no such animation
         */
        bool play(const std::string &name = "");

        /**
         * @brief Stays on the current frame until play is called
         */
        void pause();

        /**
         * @brief Goes back to the first frame and stays there until play is called
         */
        void stop();

        bool isPlaying() const noexcept;

        /**
         * @return true if the animation plays once and has reached its end
         */
        bool isFinished() const noexcept;

        /**
         * @param frame Index from 0, kept within the frames of the animation
         */
        void setFrame(int frame);
        int getFrame() const noexcept;

        /**
         * @return Name of the animation being shown, empty if no texture is loaded
         */
        std::string getAnimation() const;
        std::vector<std::string> getAnimations() const;

        /**
         * @return Size of a frame, which is the size of the whole texture for a plain image
         */
        types::Vector2 getTextureSize() const noexcept;

        SDL_FRect computeAABB() const override;
    };
} // namespace atmo::core::ecs::entities
