#include "ui_foldable_tree_item.hpp"

#include <algorithm>
#include <cmath>

#include "clay.h"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_image/ui_image.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "meta/auto_register.hpp"

namespace atmo::core::ecs::entities
{
    namespace
    {
        constexpr std::string_view RowName = "Foldable tree row";
        constexpr std::string_view ChevronName = "Foldable tree chevron";
        constexpr std::string_view ChevronIconName = "Foldable tree chevron icon";
        constexpr std::string_view TitleButtonName = "Foldable tree title button";
        constexpr std::string_view TrailingName = "Foldable tree trailing";
        constexpr std::string_view ChildContainerName = "Foldable tree child container";

        constexpr float ChevronIconSize = 12.0f;
        constexpr float StubGap = 2.0f;

        using SizingType = components::Layout::SizingAxis::SizingAxisType;
        using MinMax = components::Layout::SizingAxis::MinMax;

        void SetFixed(components::Layout::SizingAxis &axis, float size)
        {
            axis.type = SizingType::FIXED;
            axis.size = MinMax{ size, size };
        }

        void SetSizing(components::Layout::SizingAxis &axis, SizingType type)
        {
            axis.type = type;
            axis.size = MinMax{};
        }

        Clay_ElementId ElementIdOf(const Entity &entity)
        {
            return entity.getComponent<components::UI>().element_id;
        }

        /// The child of `parent` at `index`, or an entity that is not alive when the user deleted that part.
        /// The parts are found by position, not by name: the user can rename them.
        Entity PartAt(const Entity &parent, std::size_t index)
        {
            if (!parent.isAlive())
                return Entity();
            const auto children = parent.getChildren();
            return index < children.size() ? children[index] : Entity();
        }

        /// The part has the component: it exists, and was not replaced by something else.
        template <typename Component> bool IsPart(const Entity &part)
        {
            return part.isAlive() && part.hasComponent<Component>();
        }
    } // namespace

    void UIFoldableTreeGuides::render(server::rendering::CanvasCommandWriter &writer, const server::rendering::Rect2 &rect, float raster_scale)
    {
        if (!enabled || anchors.empty() || color.a <= 0.0f)
            return;

        const float scale = std::max(raster_scale, 0.01f);
        const float thickness = std::max(1.0f, std::round(scale)) / scale;
        const auto snap = [scale](float value) { return std::round(value * scale) / scale; };
        const float trunk_x = snap(rect.position.x + (indent * 0.5f) - (thickness * 0.5f));
        const float stub_x = trunk_x + thickness;

        bool found = false;
        float last_y = 0.0f;
        for (const Anchor &anchor : anchors) {
            const Clay_ElementData row = Clay_GetElementData(anchor.row);
            const Clay_ElementData target = Clay_GetElementData(anchor.stub_target);
            if (!row.found || !target.found)
                continue;

            const float y = snap(row.boundingBox.y + (std::min(row.boundingBox.height, row_height) * 0.5f) - (thickness * 0.5f));
            const float stub_end = snap(target.boundingBox.x + anchor.stub_offset);
            if (stub_end > stub_x)
                writer.addRect({ { stub_x, y }, { stub_end - stub_x, thickness } }, color);

            last_y = y;
            found = true;
        }

        if (found && last_y + thickness > rect.position.y)
            writer.addRect({ { trunk_x, rect.position.y }, { thickness, last_y + thickness - rect.position.y } }, color);
    }

    void UIFoldableTreeItem::RegisterSystems(flecs::world *world) {}

    void UIFoldableTreeItem::initialize()
    {
        UIRect::initialize();

        getComponentMutable<components::UIRect>().color = types::Color::TRANSPARENT_COL;
        auto &layout = getComponentMutable<components::Layout>();
        layout.direction = components::Layout::Direction::Vertical;
        SetSizing(layout.width, SizingType::GROW);
        SetSizing(layout.height, SizingType::FIT);

        auto guides = std::make_shared<UIFoldableTreeGuides>();
        setComponent<components::UIFoldableTreeItem>({ .guides = guides });

        auto row = EntityRegistry::Create<UI>("Entity::UI");
        auto &row_layout = row->getComponentMutable<components::Layout>();
        row_layout.direction = components::Layout::Direction::Horizontal;
        SetSizing(row_layout.width, SizingType::GROW);
        SetFixed(row_layout.height, row_height);
        row_layout.child_gap = row_gap;
        row_layout.child_alignment.vertical = components::Layout::ChildAlignment::Center;
        row->rename(std::string(RowName));
        row->setParent(*this);

        auto chevron = EntityRegistry::Create<UIButton>("Entity::UI::UIRect::UIButton");
        auto &chevron_layout = chevron->getComponentMutable<components::Layout>();
        SetFixed(chevron_layout.width, chevron_size);
        SetFixed(chevron_layout.height, chevron_size);
        chevron_layout.padding = {};
        chevron->getComponentMutable<components::UIRect>().color = types::Color::TRANSPARENT_COL;
        chevron->rename(std::string(ChevronName));
        chevron->setParent(*row);

        auto chevron_icon = EntityRegistry::Create<UIImage>("Entity::UI::UIImage");
        chevron_icon->setTexturePath("project://assets/icons/chevron-right.svg");
        chevron_icon->getComponentMutable<components::UI>().modulate = types::Color::BLACK;
        SetFixed(chevron_icon->getComponentMutable<components::Layout>().width, ChevronIconSize);
        SetFixed(chevron_icon->getComponentMutable<components::Layout>().height, ChevronIconSize);
        chevron_icon->rename(std::string(ChevronIconName));
        chevron_icon->setParent(*chevron);

        chevron->getSignal<>("Released").connect([handle = p_handle]() {
            if (!handle.is_alive())
                return;

            UIFoldableTreeItem item(handle);
            if (item.hasChildItems())
                item.setOpen(!item.isOpen());
        });

        auto title_button = EntityRegistry::Create<UIButton>("Entity::UI::UIRect::UIButton");
        auto &title_layout = title_button->getComponentMutable<components::Layout>();
        SetSizing(title_layout.width, SizingType::GROW);
        SetSizing(title_layout.height, SizingType::GROW);
        title_layout.padding = { 4, 4, 0, 0 };
        title_layout.child_alignment.horizontal = components::Layout::ChildAlignment::Start;
        title_button->getComponentMutable<components::UIRect>().color = types::Color::TRANSPARENT_COL;
        title_button->rename(std::string(TitleButtonName));
        title_button->setParent(*row);

        auto trailing = EntityRegistry::Create<UI>("Entity::UI");
        auto &trailing_layout = trailing->getComponentMutable<components::Layout>();
        trailing_layout.direction = components::Layout::Direction::Horizontal;
        SetSizing(trailing_layout.height, SizingType::GROW);
        trailing_layout.child_gap = 2;
        trailing_layout.child_alignment.vertical = components::Layout::ChildAlignment::Center;
        trailing->rename(std::string(TrailingName));
        trailing->setParent(*row);

        auto child_container = EntityRegistry::Create<UI>("Entity::UI");
        auto &child_layout = child_container->getComponentMutable<components::Layout>();
        child_layout.direction = components::Layout::Direction::Vertical;
        SetSizing(child_layout.width, SizingType::GROW);
        SetSizing(child_layout.height, SizingType::FIT);
        child_container->setComponent<components::UICustomRenderable>({ .renderable = guides });
        child_container->rename(std::string(ChildContainerName));
        child_container->setParent(*this);
    }

    // Children: [0] the row, [1] the child container. Row children: [0] the chevron (its icon is its first child),
    // [1] the title button, [2] the trailing area. A part the user deleted gives an entity that is not alive.

    UI UIFoldableTreeItem::getRow() const
    {
        return UI(PartAt(*this, 0).getHandle());
    }

    UIButton UIFoldableTreeItem::getOpenButton() const
    {
        return UIButton(PartAt(getRow(), 0).getHandle());
    }

    UIButton UIFoldableTreeItem::getTitleButton() const
    {
        return UIButton(PartAt(getRow(), 1).getHandle());
    }

    UI UIFoldableTreeItem::getTrailing() const
    {
        return UI(PartAt(getRow(), 2).getHandle());
    }

    UI UIFoldableTreeItem::getChildContainer() const
    {
        return UI(PartAt(*this, 1).getHandle());
    }

    bool UIFoldableTreeItem::isOpen() const
    {
        return getComponent<components::UIFoldableTreeItem>().open;
    }

    void UIFoldableTreeItem::setOpen(bool open)
    {
        getComponentMutable<components::UIFoldableTreeItem>().open = open;
    }

    bool UIFoldableTreeItem::hasChildItems() const
    {
        const UI container = getChildContainer();
        if (!container.isAlive())
            return false;
        const auto children = container.getChildren();
        return std::ranges::any_of(children, [](const Entity &child) { return child.hasComponent<components::UI>(); });
    }

    Clay_ElementDeclaration UIFoldableTreeItem::buildDecl()
    {
        return UIRect::buildDecl();
    }

    void UIFoldableTreeItem::draw(float delta_time)
    {
        auto &tree = getComponentMutable<components::UIFoldableTreeItem>();
        UI container = getChildContainer();
        const bool has_children = hasChildItems();
        const bool show_children = tree.open && has_children;

        if (IsPart<components::Layout>(container)) {
            container.getComponentMutable<components::UI>().visible = show_children;
            container.getComponentMutable<components::Layout>().padding.left = static_cast<std::uint16_t>(std::max(tree.indent, 0.0f));
        }

        const Entity chevron_icon = PartAt(getOpenButton(), 0);
        if (IsPart<components::UIImage>(chevron_icon)) {
            UIImage icon(chevron_icon.getHandle());
            icon.getComponentMutable<components::UI>().visible = has_children;
            icon.getComponentMutable<components::UIImage>().rotation = tree.open ? 90.0f : 0.0f;
        }

        if (!tree.guides || !container.isAlive())
            return;

        UIFoldableTreeGuides &guides = *tree.guides;
        guides.enabled = tree.show_guides;
        guides.indent = tree.indent;
        guides.row_height = row_height;
        guides.color = tree.guide_color;
        guides.anchors.clear();
        if (!tree.show_guides || !show_children)
            return;

        for (const Entity &child : container.getChildren()) {
            if (!child.hasComponent<components::UI>() || !child.getComponent<components::UI>().visible)
                continue;

            UIFoldableTreeGuides::Anchor anchor;
            if (child.hasComponent<components::UIFoldableTreeItem>()) {
                UIFoldableTreeItem item(child);
                const UI item_row = item.getRow();
                if (!IsPart<components::UI>(item_row))
                    continue;
                const UIButton item_title = item.getTitleButton();
                anchor.row = ElementIdOf(item_row);
                anchor.stub_target = item.hasChildItems() || !IsPart<components::UI>(item_title) ? anchor.row : ElementIdOf(item_title);
                anchor.stub_offset = -StubGap;
            } else {
                anchor.row = ElementIdOf(child);
                anchor.stub_target = anchor.row;
                const float padding = child.hasComponent<components::Layout>() ? child.getComponent<components::Layout>().padding.left : 0.0f;
                anchor.stub_offset = std::max(padding, 0.0f) - StubGap;
            }
            guides.anchors.push_back(anchor);
        }
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UIFoldableTreeItem)
ATMO_REGISTER_COMPONENT(atmo::core::components::UIFoldableTreeItem)
