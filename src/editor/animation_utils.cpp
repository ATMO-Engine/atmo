#include "animation_utils.hpp"

namespace atmo::editor
{
    std::string LoopModeName(image::extension::LoopMode loop)
    {
        switch (loop) {
            case image::extension::LoopMode::Once:
                return "Once";
            case image::extension::LoopMode::Loop:
                return "Loop";
            case image::extension::LoopMode::PingPong:
                return "Ping-pong";
        }
        return "";
    }

    image::extension::LoopMode NextLoopMode(image::extension::LoopMode loop)
    {
        switch (loop) {
            case image::extension::LoopMode::Once:
                return image::extension::LoopMode::Loop;
            case image::extension::LoopMode::Loop:
                return image::extension::LoopMode::PingPong;
            case image::extension::LoopMode::PingPong:
                return image::extension::LoopMode::Once;
        }
        return image::extension::LoopMode::Loop;
    }
} // namespace atmo::editor
