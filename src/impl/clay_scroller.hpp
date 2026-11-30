#pragma once

#include <cstdint>
#include <vector>

#include "clay.h"

namespace atmo::impl
{
    class ClayScroller
    {
    public:
        static constexpr float wheel_step = 40.0f;
        static constexpr float precise_step = 10.0f;
        static constexpr float smoothing_time = 0.07f;
        static constexpr float precise_hold_time = 0.3f;

        bool update(Clay_Vector2 wheel, bool shift, float delta_time);

        [[nodiscard]] bool isAnimating() const noexcept;

    private:
        struct Entry {
            std::uint32_t id = 0;
            Clay_Vector2 target{};
            Clay_Vector2 current{};
        };

        Entry *findOrAdd(std::uint32_t id, Clay_Vector2 position);
        bool scroll(Clay_Vector2 pixels, bool immediate);
        void step(float delta_time);

        std::vector<Entry> m_entries;
        float m_time = 0.0f;
        float m_precise_until = -1.0f;
    };
} // namespace atmo::impl
