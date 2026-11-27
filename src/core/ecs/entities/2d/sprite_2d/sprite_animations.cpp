#include "sprite_animations.hpp"

namespace atmo::core::components
{
    float SpriteAnimations::fps(const resource::SpriteAnimation &animation) const
    {
        return get(animation.name).fps.value_or(animation.fps);
    }

    image::extension::LoopMode SpriteAnimations::loop(const resource::SpriteAnimation &animation) const
    {
        return get(animation.name).loop.value_or(animation.loop);
    }

    SpriteAnimationSettings SpriteAnimations::get(const std::string &name) const
    {
        const auto it = entries.find(name);
        return it != entries.end() ? it->second : SpriteAnimationSettings{};
    }

    void SpriteAnimations::set(const resource::SpriteAnimation &animation, SpriteAnimationSettings settings)
    {
        if (settings.fps == animation.fps)
            settings.fps.reset();
        if (settings.loop == animation.loop)
            settings.loop.reset();

        if (settings.fps || settings.loop)
            entries[animation.name] = settings;
        else
            entries.erase(animation.name);
    }
} // namespace atmo::core::components
