#include <cmath>
#include <variant>

#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui_input/ui_input.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entity_registry.hpp"
#include "meta/widget_registry.hpp"

// A std::variant<int, float> field (UISlider value, min and max): one number input that accepts decimals. A value
// typed in keeps the alternative the field holds, an int field rounding it.

namespace
{
    using IntOrFloat = std::variant<int, float>;

    IntOrFloat read(const void *value, const atmo::meta::FieldInfo &field)
    {
        IntOrFloat current = 0.0f;
        if (value)
            field.get(value, &current);
        return current;
    }

    float asFloat(const IntOrFloat &v)
    {
        return std::visit([](auto x) { return static_cast<float>(x); }, v);
    }
} // namespace

std::optional<atmo::core::ecs::entities::Entity>
createIntOrFloatWidget(atmo::core::ecs::entities::Entity parent, void *value, const atmo::meta::FieldInfo &field)
{
    auto input = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
    input->getComponentMutable<atmo::core::components::UIInput>().input_type = atmo::core::components::UIInput::InputType::Float;
    input->getComponentMutable<atmo::core::components::UINumberInput>().value = asFloat(read(value, field));

    input->getSignal<float>("FloatValueChanged").connect([value, field](float v) {
        if (!value || !field.set)
            return;
        IntOrFloat next = v;
        if (std::holds_alternative<int>(read(value, field)))
            next = static_cast<int>(std::lround(v));
        field.set(value, &next);
    });

    return *input;
}

void updateIntOrFloatWidget(atmo::core::ecs::entities::Entity widget, void *value, const atmo::meta::FieldInfo &field)
{
    widget.getComponentMutable<atmo::core::components::UINumberInput>().value = asFloat(read(value, field));
}

ATMO_REGISTER_WIDGET("int_or_float", createIntOrFloatWidget, {}, updateIntOrFloatWidget);
