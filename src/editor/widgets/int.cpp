#include <algorithm>
#include <limits>

#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui_input/ui_input.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entity_registry.hpp"
#include "meta/widget_registry.hpp"

namespace
{
    // The input holds an int: a field of another integer type is read and written through get_integer/set_integer
    // (which clamp to the field's own range), a plain int field through get/set.
    int readInt(const void *value, const atmo::meta::FieldInfo &field)
    {
        if (field.get_integer) {
            const long long v = field.get_integer(value);
            return static_cast<int>(std::clamp<long long>(v, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
        }
        int current = 0;
        field.get(value, &current);
        return current;
    }

    void writeInt(void *value, const atmo::meta::FieldInfo &field, int val)
    {
        if (field.set_integer)
            field.set_integer(value, val);
        else if (field.set && !field.get_integer)
            field.set(value, &val);
    }
} // namespace

std::optional<atmo::core::ecs::entities::Entity> createIntWidget(atmo::core::ecs::entities::Entity parent, void *value, const atmo::meta::FieldInfo &field)
{
    auto int_input_entity = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
    auto &input_entity_comp = int_input_entity->getComponentMutable<atmo::core::components::UIInput>();
    auto &int_input_entity_comp = int_input_entity->getComponentMutable<atmo::core::components::UINumberInput>();

    input_entity_comp.input_type = atmo::core::components::UIInput::InputType::Int;
    if (value)
        int_input_entity_comp.value = readInt(value, field);

    int_input_entity->getSignal<int>("IntValueChanged").connect([value, field](int val) { writeInt(value, field, val); });

    return *int_input_entity;
}

void updateIntWidget(atmo::core::ecs::entities::Entity widget, void *value, const atmo::meta::FieldInfo &field)
{
    widget.getComponentMutable<atmo::core::components::UINumberInput>().value = readInt(value, field);
}

ATMO_REGISTER_WIDGET("int", createIntWidget, {}, updateIntWidget)
