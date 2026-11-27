#pragma once

#include <map>
#include <optional>
#include <string>

#include "core/resource/atx/atmo_format.hpp"
#include "core/resource/sprite_frames.hpp"
#include "meta/meta.hpp"

namespace atmo::core::components
{
    /**
     * @brief What a sprite changes in an animation, the rest is taken from the file
     */
    struct SpriteAnimationSettings {
        std::optional<float> fps;
        std::optional<image::extension::LoopMode> loop;
    };

    /**
     * @brief Settings of the animations of a sprite, by name
     */
    struct SpriteAnimations {
        std::map<std::string, SpriteAnimationSettings> entries;

        [[nodiscard]] float fps(const resource::SpriteAnimation &animation) const;
        [[nodiscard]] image::extension::LoopMode loop(const resource::SpriteAnimation &animation) const;

        [[nodiscard]] SpriteAnimationSettings get(const std::string &name) const;

        /**
         * @brief Keeps only the settings that are not those of the file
         */
        void set(const resource::SpriteAnimation &animation, SpriteAnimationSettings settings);
    };
} // namespace atmo::core::components

template <> struct glz::meta<atmo::image::extension::LoopMode> {
    using enum atmo::image::extension::LoopMode;
    static constexpr auto value = glz::enumerate("once", Once, "loop", Loop, "ping_pong", PingPong);
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::SpriteAnimationSettings> {
    static constexpr const char *name = "SpriteAnimationSettings";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::SpriteAnimationSettings::fps>("fps"),
        atmo::meta::field<&atmo::core::components::SpriteAnimationSettings::loop>("loop"));
};

// Glaze adds to the map it reads into, so an animation could not be removed
template <> struct glz::meta<atmo::core::components::SpriteAnimations> {
    using T = atmo::core::components::SpriteAnimations;
    static constexpr auto read_fn = [](T &self, const std::map<std::string, atmo::core::components::SpriteAnimationSettings> &input) { self.entries = input; };
    static constexpr auto write_fn = [](const T &self) -> const std::map<std::string, atmo::core::components::SpriteAnimationSettings> & {
        return self.entries;
    };
    static constexpr auto value = glz::custom<read_fn, write_fn>;
};
