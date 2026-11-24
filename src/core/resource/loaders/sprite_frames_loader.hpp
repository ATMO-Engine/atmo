#pragma once

#include <memory>
#include <string>

#include "core/resource/resource.hpp"
#include "core/resource/sprite_frames.hpp"

namespace atmo::core::resource
{
    class SpriteFramesLoader : public Resource<SpriteFrames>
    {
    public:
        std::shared_ptr<SpriteFrames> load(const std::string &path) override;
    };
} // namespace atmo::core::resource
