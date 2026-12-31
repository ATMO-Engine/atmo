#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entity_registry.hpp"
#include "editor/inspector_utils.hpp"
#include "meta/widget_registry.hpp"

// A field whose type has a ComponentMeta of its own (Layout::Padding, UIRect::Border, ...): an indented list with one
// row per field of that type, as the inspector shows a component. buildFieldWidgetRows makes one row per field, in
// order, each row holding the field's label and then its widget when it has one: row i is field i.

namespace
{
    void *nestedData(void *value, const atmo::meta::FieldInfo &field)
    {
        return value ? static_cast<char *>(value) + field.offset : nullptr;
    }
} // namespace

std::optional<atmo::core::ecs::entities::Entity> createStructWidget(atmo::core::ecs::entities::Entity parent, void *value, const atmo::meta::FieldInfo &field)
{
    if (!field.nested_type || !value)
        return std::nullopt;

    auto container = atmo::core::ecs::EntityRegistry::Create<atmo::core::ecs::entities::UI>("Entity::UI");
    auto &layout = container->getComponentMutable<atmo::core::components::Layout>();
    layout.direction = atmo::core::components::Layout::Direction::Vertical;
    layout.width.type = atmo::core::components::Layout::SizingAxis::SizingAxisType::GROW;
    layout.padding.left = 12;
    layout.child_gap = 4;

    (void) atmo::editor::buildFieldWidgetRows(field.nested_type(), nestedData(value, field), *container);
    return *container;
}

void updateStructWidget(atmo::core::ecs::entities::Entity widget, void *value, const atmo::meta::FieldInfo &field)
{
    if (!field.nested_type)
        return;

    const auto *ti = field.nested_type();
    void *data = nestedData(value, field);
    auto rows = widget.getChildren();
    for (std::size_t i = 0; i < rows.size() && i < ti->fields.size(); ++i) {
        auto row = rows[i].getChildren();
        if (row.size() >= 2)
            atmo::meta::WidgetRegistry::Instance().update(row[1], data, ti->fields[i]);
    }
}

ATMO_REGISTER_WIDGET("struct", createStructWidget, {}, updateStructWidget);
