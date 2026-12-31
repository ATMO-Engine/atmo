#pragma once

#include <array>
#include <cstdint>
#include <variant>
#include "core/types.hpp"
#include "meta/meta.hpp"

namespace atmo::core::components
{
    struct Layout {
        enum class Direction {
            Horizontal,
            Vertical
        };

        struct SizingAxis {
            enum class SizingAxisType {
                FIT,
                GROW,
                FIXED,
                PERCENT
            };

            struct MinMax {
                float min = 0.0f;
                float max = 0.0f;
            };

            SizingAxisType type = SizingAxisType::FIT;
            std::variant<MinMax, float> size = MinMax{};
        };

        struct Padding {
            std::uint16_t left = 0;
            std::uint16_t right = 0;
            std::uint16_t top = 0;
            std::uint16_t bottom = 0;
        };

        enum class ChildAlignment {
            Start,
            Center,
            End
        };

        struct ChildAlignmentAxis {
            ChildAlignment horizontal = ChildAlignment::Start;
            ChildAlignment vertical = ChildAlignment::Start;
        };

        struct AspectRatio {
            float width = 0.0f;
            float height = 0.0f;
        };

        struct Clip {
            bool horizontal = false;
            bool vertical = false;
        };

        Direction direction = Direction::Horizontal;

        SizingAxis width;
        SizingAxis height;
        AspectRatio aspect_ratio;
        Padding padding;
        Clip clip;

        ChildAlignmentAxis child_alignment;
        std::uint16_t child_gap = 0;

        struct Floating {
            bool enabled = false;
            types::Vector2 offest = { 0, 0 };
            bool passthrough_inputs = false;
        };

        Floating floating;
        std::uint16_t z_index = 0;
    };
} // namespace atmo::core::components

template <> struct atmo::meta::EnumNames<atmo::core::components::Layout::Direction> {
    static constexpr std::array names{ "Horizontal", "Vertical" };
};

template <> struct atmo::meta::EnumNames<atmo::core::components::Layout::SizingAxis::SizingAxisType> {
    static constexpr std::array names{ "Fit", "Grow", "Fixed", "Percent" };
};

template <> struct atmo::meta::EnumNames<atmo::core::components::Layout::ChildAlignment> {
    static constexpr std::array names{ "Start", "Center", "End" };
};

/// Type and size edited together: the size's variant holds a fraction for PERCENT and min/max otherwise.
template <> struct atmo::meta::DefaultWidget<atmo::core::components::Layout::SizingAxis> {
    static constexpr const char *value = "sizing_axis";
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::SizingAxis::MinMax> {
    static constexpr const char *name = "MinMax";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::SizingAxis::MinMax::min>("min"),
        atmo::meta::field<&atmo::core::components::Layout::SizingAxis::MinMax::max>("max"));
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::SizingAxis> {
    static constexpr const char *name = "Size";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::SizingAxis::type>("type"),
        atmo::meta::field<&atmo::core::components::Layout::SizingAxis::size>("size").skipFlecs());
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::Padding> {
    static constexpr const char *name = "Padding";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::Padding::left>("left"), atmo::meta::field<&atmo::core::components::Layout::Padding::right>("right"),
        atmo::meta::field<&atmo::core::components::Layout::Padding::top>("top"), atmo::meta::field<&atmo::core::components::Layout::Padding::bottom>("bottom"));
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::Floating> {
    static constexpr const char *name = "Floating";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::Floating::enabled>("enabled"),
        atmo::meta::field<&atmo::core::components::Layout::Floating::offest>("offset"),
        atmo::meta::field<&atmo::core::components::Layout::Floating::passthrough_inputs>("passthrough_inputs"));
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::ChildAlignmentAxis> {
    static constexpr const char *name = "ChildAlignment";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::ChildAlignmentAxis::horizontal>("horizontal"),
        atmo::meta::field<&atmo::core::components::Layout::ChildAlignmentAxis::vertical>("vertical"));
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::AspectRatio> {
    static constexpr const char *name = "AspectRatio";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::AspectRatio::width>("width"),
        atmo::meta::field<&atmo::core::components::Layout::AspectRatio::height>("height"));
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout::Clip> {
    static constexpr const char *name = "Clip";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::Clip::horizontal>("horizontal"),
        atmo::meta::field<&atmo::core::components::Layout::Clip::vertical>("vertical"));
};

template <> struct atmo::meta::ComponentMeta<atmo::core::components::Layout> {
    static constexpr const char *name = "Layout";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::Layout::direction>("direction"),
        atmo::meta::field<&atmo::core::components::Layout::width>("width"), atmo::meta::field<&atmo::core::components::Layout::height>("height"),
        atmo::meta::field<&atmo::core::components::Layout::aspect_ratio>("aspect_ratio"),
        atmo::meta::field<&atmo::core::components::Layout::padding>("padding"), atmo::meta::field<&atmo::core::components::Layout::child_gap>("gap"),
        atmo::meta::field<&atmo::core::components::Layout::child_alignment>("child_alignment"),
        atmo::meta::field<&atmo::core::components::Layout::clip>("clip"),
        atmo::meta::field<&atmo::core::components::Layout::floating>("floating"),
        atmo::meta::field<&atmo::core::components::Layout::z_index>("z_index"));
};
