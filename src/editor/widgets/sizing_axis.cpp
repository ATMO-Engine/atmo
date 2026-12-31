#include <string>
#include <variant>

#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_input/ui_input.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "meta/widget_registry.hpp"

// Layout width or height: a button with the sizing type (a click selects the next one), followed by the size inputs
// that type uses: min and max for Fit and Grow, one size for Fixed (written to min and max), one fraction from 0 to 1
// for Percent. The size variant is switched to the alternative the new type uses when the type changes.
//
// Children: [0] the type button (its label is its first child), then [1...] the inputs. The inputs are made again
// when the type the button shows is no longer the field's (changed by the button, a script or MCP).

namespace
{
    using Axis = atmo::core::components::Layout::SizingAxis;
    using AxisType = Axis::SizingAxisType;
    using Entity = atmo::core::ecs::entities::Entity;

    constexpr auto &type_names = atmo::meta::EnumNames<AxisType>::names;

    Axis *axisOf(void *value, const atmo::meta::FieldInfo &field)
    {
        return value ? reinterpret_cast<Axis *>(static_cast<char *>(value) + field.offset) : nullptr;
    }

    const char *typeName(AxisType type)
    {
        const auto i = static_cast<std::size_t>(type);
        return i < type_names.size() ? type_names[i] : "?";
    }

    /// Makes the variant hold what `axis.type` reads: a fraction for PERCENT, min/max for the others.
    void matchSizeToType(Axis &axis)
    {
        if (axis.type == AxisType::PERCENT) {
            if (!std::holds_alternative<float>(axis.size))
                axis.size = 1.0f;
        } else if (!std::holds_alternative<Axis::MinMax>(axis.size)) {
            axis.size = Axis::MinMax{};
        }
    }

    Entity makeLabel(const std::string &text)
    {
        auto label = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UILabel>("Entity::UI::UILabel");
        label->setText(text);
        label->setFontSize(12);
        label->getComponentMutable<atmo::core::components::UI>().modulate = atmo::core::types::Color::BLACK;
        return *label;
    }

    /// A float input writing through `write(axis, value)`.
    template <typename Write> Entity makeInput(const std::string &caption, float current, void *value, const atmo::meta::FieldInfo &field, Write write)
    {
        auto column = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UI>("Entity::UI");
        auto &layout = column->getComponentMutable<atmo::core::components::Layout>();
        layout.direction = atmo::core::components::Layout::Direction::Vertical;
        layout.width.type = AxisType::GROW;
        makeLabel(caption).setParent(*column);

        auto input = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
        input->getComponentMutable<atmo::core::components::UIInput>().input_type = atmo::core::components::UIInput::InputType::Float;
        input->getComponentMutable<atmo::core::components::UINumberInput>().value = current;
        input->getSignal<float>("FloatValueChanged").connect([value, field, write](float v) {
            if (auto *axis = axisOf(value, field)) {
                matchSizeToType(*axis);
                write(*axis, v);
            }
        });
        input->setParent(*column);
        return *column;
    }

    void buildInputs(Entity widget, void *value, const atmo::meta::FieldInfo &field)
    {
        auto *axis = axisOf(value, field);
        if (!axis)
            return;
        matchSizeToType(*axis);

        if (axis->type == AxisType::PERCENT) {
            makeInput("fraction", std::get<float>(axis->size), value, field, [](Axis &a, float v) { a.size = v; }).setParent(widget);
            return;
        }

        const auto &mm = std::get<Axis::MinMax>(axis->size);
        if (axis->type == AxisType::FIXED) {
            makeInput("size", mm.max, value, field, [](Axis &a, float v) { a.size = Axis::MinMax{ v, v }; }).setParent(widget);
            return;
        }
        makeInput("min", mm.min, value, field, [](Axis &a, float v) { std::get<Axis::MinMax>(a.size).min = v; }).setParent(widget);
        makeInput("max", mm.max, value, field, [](Axis &a, float v) { std::get<Axis::MinMax>(a.size).max = v; }).setParent(widget);
    }

    std::string shownType(Entity widget)
    {
        auto children = widget.getChildren();
        if (children.empty())
            return {};
        auto button_children = children[0].getChildren();
        if (button_children.empty() || !button_children[0].hasComponent<atmo::core::components::UILabel>())
            return {};
        return button_children[0].getComponent<atmo::core::components::UILabel>().text;
    }

    void rebuild(Entity widget, void *value, const atmo::meta::FieldInfo &field)
    {
        auto *axis = axisOf(value, field);
        auto children = widget.getChildren();
        if (!axis || children.empty())
            return;

        for (std::size_t i = 1; i < children.size(); ++i) children[i].destroy();
        auto button_children = children[0].getChildren();
        if (!button_children.empty() && button_children[0].hasComponent<atmo::core::components::UILabel>())
            atmo::core::ecs::entities::UILabel(button_children[0].getHandle()).setText(typeName(axis->type));
        buildInputs(widget, value, field);
    }

    /// The value an input shows, by its position among the inputs.
    float inputValue(const Axis &axis, std::size_t input)
    {
        if (const auto *f = std::get_if<float>(&axis.size))
            return *f;
        const auto &mm = std::get<Axis::MinMax>(axis.size);
        if (axis.type == AxisType::FIXED)
            return mm.max;
        return input == 0 ? mm.min : mm.max;
    }
} // namespace

std::optional<Entity> createSizingAxisWidget(Entity parent, void *value, const atmo::meta::FieldInfo &field)
{
    auto *axis = axisOf(value, field);
    if (!axis)
        return std::nullopt;

    auto row = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UI>("Entity::UI");
    auto &row_layout = row->getComponentMutable<atmo::core::components::Layout>();
    row_layout.width.type = AxisType::GROW;
    row_layout.child_gap = 4;
    row_layout.child_alignment.vertical = atmo::core::components::Layout::ChildAlignment::End;

    auto button = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
    button->getComponentMutable<atmo::core::components::Layout>().padding = { 6, 6, 4, 4 };
    makeLabel(typeName(axis->type)).setParent(*button);
    button->setParent(*row);

    button->getSignal<>("Pressed").connect([value, field, row_handle = row->getHandle()]() {
        auto *a = axisOf(value, field);
        if (!a || !row_handle.is_alive())
            return;
        a->type = static_cast<AxisType>((static_cast<std::size_t>(a->type) + 1) % type_names.size());
        matchSizeToType(*a);
        // The inputs are destroyed and made again, which must not happen while this button's signal is dispatched.
        atmo::core::SignalQueue::Enqueue([value, field, row_handle]() {
            if (row_handle.is_alive())
                rebuild(Entity(row_handle), value, field);
        });
    });

    buildInputs(*row, value, field);
    return *row;
}

void updateSizingAxisWidget(Entity widget, void *value, const atmo::meta::FieldInfo &field)
{
    auto *axis = axisOf(value, field);
    if (!axis)
        return;

    if (shownType(widget) != typeName(axis->type)) {
        rebuild(widget, value, field);
        return;
    }

    auto children = widget.getChildren();
    for (std::size_t i = 1; i < children.size(); ++i) {
        auto column = children[i].getChildren();
        if (column.size() >= 2 && column[1].hasComponent<atmo::core::components::UINumberInput>())
            column[1].getComponentMutable<atmo::core::components::UINumberInput>().value = inputValue(*axis, i - 1);
    }
}

ATMO_REGISTER_WIDGET("sizing_axis", createSizingAxisWidget, {}, updateSizingAxisWidget);
