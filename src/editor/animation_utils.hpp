#pragma once

#include <string>

#include "core/resource/atx/atmo_format.hpp"

namespace atmo::editor
{
    constexpr float MIN_FPS = 1.0f;
    constexpr float MAX_FPS = 240.0f;

    std::string LoopModeName(image::extension::LoopMode loop);
    image::extension::LoopMode NextLoopMode(image::extension::LoopMode loop);
} // namespace atmo::editor
