#include "clay_scroller.hpp"

#include <algorithm>
#include <cmath>

namespace atmo::impl
{
    namespace
    {
        constexpr float SnapDistance = 0.5f;
        constexpr float ExternalChange = 0.01f;

        bool IsFractional(float value)
        {
            return value != std::trunc(value);
        }

        bool Approach(float &current, float target, float blend)
        {
            current += (target - current) * blend;
            if (std::abs(target - current) < SnapDistance) {
                current = target;
                return true;
            }
            return false;
        }

        Clay_Vector2 MinOffset(const Clay_ScrollContainerData &data)
        {
            return { -std::max(data.contentDimensions.width - data.scrollContainerDimensions.width, 0.0f),
                     -std::max(data.contentDimensions.height - data.scrollContainerDimensions.height, 0.0f) };
        }
    } // namespace

    bool ClayScroller::update(Clay_Vector2 wheel, bool shift, float delta_time)
    {
        Clay_UpdateScrollContainers(false, { 0.0f, 0.0f }, delta_time);
        m_time += delta_time;

        if (shift && wheel.x == 0.0f)
            wheel = { -wheel.y, 0.0f };

        bool taken = false;
        if (wheel.x != 0.0f || wheel.y != 0.0f) {
            if (IsFractional(wheel.x) || IsFractional(wheel.y))
                m_precise_until = m_time + precise_hold_time;

            const bool precise = m_time <= m_precise_until;
            const float step_size = precise ? precise_step : wheel_step;
            taken = scroll({ -wheel.x * step_size, wheel.y * step_size }, precise);
        }

        step(delta_time);
        return taken;
    }

    bool ClayScroller::isAnimating() const noexcept
    {
        return !m_entries.empty();
    }

    ClayScroller::Entry *ClayScroller::findOrAdd(std::uint32_t id, Clay_Vector2 position)
    {
        auto it = std::ranges::find(m_entries, id, &Entry::id);
        if (it != m_entries.end())
            return &*it;

        return &m_entries.emplace_back(Entry{ .id = id, .target = position, .current = position });
    }

    bool ClayScroller::scroll(Clay_Vector2 pixels, bool immediate)
    {
        const Clay_ElementIdArray over = Clay_GetPointerOverIds();
        bool taken = false;

        for (const bool vertical : { false, true }) {
            const float amount = vertical ? pixels.y : pixels.x;
            if (amount == 0.0f)
                continue;

            for (std::int32_t i = over.length - 1; i >= 0; --i) {
                const Clay_ScrollContainerData data = Clay_GetScrollContainerData(over.internalArray[i]);
                if (!data.found || !data.scrollPosition)
                    continue;

                const bool can_scroll = vertical ? data.config.vertical && data.contentDimensions.height > data.scrollContainerDimensions.height
                                                 : data.config.horizontal && data.contentDimensions.width > data.scrollContainerDimensions.width;
                if (!can_scroll)
                    continue;

                Entry *entry = findOrAdd(over.internalArray[i].id, *data.scrollPosition);
                const Clay_Vector2 min = MinOffset(data);
                float &target = vertical ? entry->target.y : entry->target.x;
                target = std::clamp(target + amount, vertical ? min.y : min.x, 0.0f);
                if (immediate) {
                    (vertical ? entry->current.y : entry->current.x) = target;
                    (vertical ? data.scrollPosition->y : data.scrollPosition->x) = target;
                }
                taken = true;
                break;
            }
        }
        return taken;
    }

    void ClayScroller::step(float delta_time)
    {
        const float blend = 1.0f - std::exp(-std::max(delta_time, 0.0f) / smoothing_time);

        for (auto it = m_entries.begin(); it != m_entries.end();) {
            const Clay_ScrollContainerData data = Clay_GetScrollContainerData(Clay_ElementId{ .id = it->id });
            if (!data.found || !data.scrollPosition) {
                it = m_entries.erase(it);
                continue;
            }

            Clay_Vector2 &position = *data.scrollPosition;
            if (std::abs(position.x - it->current.x) > ExternalChange)
                it->current.x = position.x;
            if (std::abs(position.y - it->current.y) > ExternalChange)
                it->current.y = position.y;

            const Clay_Vector2 min = MinOffset(data);
            it->target.x = std::clamp(it->target.x, min.x, 0.0f);
            it->target.y = std::clamp(it->target.y, min.y, 0.0f);

            const bool done_x = Approach(it->current.x, it->target.x, blend);
            const bool done_y = Approach(it->current.y, it->target.y, blend);
            position = it->current;

            if (done_x && done_y)
                it = m_entries.erase(it);
            else
                ++it;
        }
    }
} // namespace atmo::impl
