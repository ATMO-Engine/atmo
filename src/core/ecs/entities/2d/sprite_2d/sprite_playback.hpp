#pragma once

#include "core/resource/atx/atmo_format.hpp"

namespace atmo::core::components
{
    /**
     * @brief Position in an animation
     */
    struct SpritePlayback {
        int frame = 0;
        float elapsed = 0.0f;
        bool backward = false;
        bool finished = false;

        void restart() noexcept;

        /**
         * @brief Moves forward in the animation, skipping frames if needed
         *
         * @param frame_count Number of frames of the animation, at least 1
         * @param frames Time to advance by, in frames
         * @param loop What to do after the last frame
         * @return true if the animation has just finished, which only happens with LoopMode::Once
         */
        bool advance(int frame_count, float frames, image::extension::LoopMode loop) noexcept;
    };
} // namespace atmo::core::components
