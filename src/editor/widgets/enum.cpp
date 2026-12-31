#include <string>

#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "meta/widget_registry.hpp"

// A button showing the enum value's name; a click selects the next value, wrapping round after the last one.
// The label is the button's first child.

namespace
{
    std::string enumText(const atmo::meta::FieldInfo &field, long long v)
    {
        if (field.enum_names && v >= 0 && static_cast<std::size_t>(v) < field.enum_count)
            return field.enum_names[v];
        return std::to_string(v);
    }

    void showValue(atmo::core::ecs::entities::Entity button, const std::string &text)
    {
        auto children = button.getChildren();
        if (children.empty() || !children[0].hasComponent<atmo::core::components::UILabel>())
            return;
        atmo::core::ecs::entities::UILabel label(children[0].getHandle());
        if (label.getComponent<atmo::core::components::UILabel>().text != text)
            label.setText(text);
    }
} // namespace

std::optional<atmo::core::ecs::entities::Entity> createEnumWidget(atmo::core::ecs::entities::Entity parent, void *value, const atmo::meta::FieldInfo &field)
{
    if (!field.get_integer)
        return std::nullopt;

    auto button = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
    auto label = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UILabel>("Entity::UI::UILabel");

    auto &layout = button->getComponentMutable<atmo::core::components::Layout>();
    layout.width.type = atmo::core::components::Layout::SizingAxis::SizingAxisType::GROW;
    layout.padding = { 6, 6, 4, 4 };

    label->setText(value ? enumText(field, field.get_integer(value)) : "");
    label->setFontSize(14);
    label->getComponentMutable<atmo::core::components::UI>().modulate = atmo::core::types::Color::BLACK;
    label->setParent(*button);

    button->getSignal<>("Pressed").connect([value, field, button_handle = button->getHandle()]() {
        if (!value || !field.set_integer)
            return;

        long long next = field.get_integer(value) + 1;
        if (field.enum_count > 0 && (next < 0 || static_cast<std::size_t>(next) >= field.enum_count))
            next = 0;
        field.set_integer(value, next);
        if (button_handle.is_alive())
            showValue(atmo::core::ecs::entities::Entity(button_handle), enumText(field, field.get_integer(value)));
    });

    return *button;
}

void updateEnumWidget(atmo::core::ecs::entities::Entity widget, void *value, const atmo::meta::FieldInfo &field)
{
    if (field.get_integer)
        showValue(widget, enumText(field, field.get_integer(value)));
}

ATMO_REGISTER_WIDGET("enum", createEnumWidget, {}, updateEnumWidget);
