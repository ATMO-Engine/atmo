#include "sprite_playback.hpp"

#include <algorithm>
#include <cmath>

namespace atmo::core::components
{
    namespace
    {
        constexpr float MAX_STEP = 1'000'000.0f;
    } // namespace

    void SpritePlayback::restart() noexcept
    {
        *this = {};
    }

    bool SpritePlayback::advance(int frame_count, float frames, image::extension::LoopMode loop) noexcept
    {
        using image::extension::LoopMode;

        if (finished || frame_count < 1 || !(frames > 0.0f) || (frame_count == 1 && loop != LoopMode::Once))
            return false;

        elapsed += std::min(frames, MAX_STEP);
        const float whole = std::floor(elapsed);
        elapsed -= whole;
        const int steps = static_cast<int>(whole);

        switch (loop) {
            case LoopMode::Once:
                backward = false;
                finished = frame + steps >= frame_count;
                frame = std::min(frame + steps, frame_count - 1);
                return finished;
            case LoopMode::Loop:
                backward = false;
                frame = (frame + steps) % frame_count;
                return false;
            case LoopMode::PingPong:
                // There and back, without repeating the first and last frames
                const int period = 2 * (frame_count - 1);
                const int position = ((backward ? period - frame : frame) + steps) % period;
                backward = position >= frame_count;
                frame = backward ? period - position : position;
                return false;
        }
        return false;
    }
} // namespace atmo::core::components
