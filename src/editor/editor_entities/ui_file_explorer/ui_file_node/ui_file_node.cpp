#include "ui_file_node.hpp"
#include "clay.h"
#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_foldable_tree_item/ui_foldable_tree_item.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/event/event_registry.hpp"
#include "core/event/events/file_system_event/file_selected_event.hpp"
#include "core/types.hpp"
#include "editor/editor_entities/ui_file_explorer/ui_file_explorer.hpp"

#include <filesystem>

namespace fs = std::filesystem;

namespace atmo::core::ecs::entities
{
    namespace
    {
        constexpr std::string_view BodyName = "File node body";
    } // namespace

    void UIFileExplorerFileNode::RegisterSystems(flecs::world *) {}

    void UIFileExplorerFileNode::initialize()
    {
        UIButton::initialize();
        setComponent<components::UIFileExplorerNode>({});

        getComponentMutable<components::UIRect>().color = types::Color::TRANSPARENT_COL;
        auto &layout = getComponentMutable<components::Layout>();
        layout.width.type = components::Layout::SizingAxis::SizingAxisType::GROW;
        layout.height.type = components::Layout::SizingAxis::SizingAxisType::FIXED;
        layout.height.size = components::Layout::SizingAxis::MinMax{ UIFoldableTreeItem::row_height, UIFoldableTreeItem::row_height };
        layout.padding = { static_cast<std::uint16_t>(UIFoldableTreeItem::chevron_size + UIFoldableTreeItem::row_gap), 0, 0, 0 };
        layout.child_alignment.horizontal = components::Layout::ChildAlignment::Start;

        auto body = core::ecs::EntityRegistry::Create<UIRect>("Entity::UI::UIRect");
        body->getComponentMutable<components::UIRect>().corner_radius = { 4, 4, 4, 4 };
        auto &body_layout = body->getComponentMutable<components::Layout>();
        body_layout.width.type = components::Layout::SizingAxis::SizingAxisType::GROW;
        body_layout.height.type = components::Layout::SizingAxis::SizingAxisType::GROW;
        body_layout.padding = { 4, 4, 0, 0 };
        body_layout.child_alignment.vertical = components::Layout::ChildAlignment::Center;
        body->rename(std::string(BodyName));
        body->setParent(*this);

        auto file_label = core::ecs::EntityRegistry::Create<UILabel>("Entity::UI::UILabel");
        file_label->setFontSize(11);
        file_label->getComponentMutable<components::UI>().modulate = types::Color::BLACK;
        file_label->setParent(*body);

        auto &node = getComponentMutable<components::UIFileExplorerNode>();
        node.label = file_label->getHandle();
        node.body = body->getHandle();

        auto handle = p_handle;
        getSignal<>("Released").connect([handle]() {
            if (!handle.is_alive()) {
                return;
            }
            UIFileExplorerFileNode fileNode(core::ecs::EntityRegistry::GetEntityFromId(handle));
            auto &comp = fileNode.getComponentMutable<components::UIFileExplorerNode>();
            auto selectEvt = atmo::core::event::EventRegistry::Create<atmo::core::event::events::FileSelectedEvent>("Event::FileSelectedEvent");
            selectEvt->path = comp.full_path;
            atmo::core::event::EventRegistry::Dispatch(selectEvt);
        });

        setHighlight(false);
    }

    void UIFileExplorerFileNode::setPath(const std::filesystem::path &path)
    {
        auto &node = getComponentMutable<components::UIFileExplorerNode>();
        node.full_path = path.string();
        node.is_directory = false;

        UILabel(node.label).setText(path.filename().string());
    }

    const std::string &UIFileExplorerFileNode::path() const
    {
        return getComponent<components::UIFileExplorerNode>().full_path;
    }

    void UIFileExplorerFileNode::setHighlight(bool highlighted)
    {
        auto &rect = UIRect(getComponent<components::UIFileExplorerNode>().body).getComponentMutable<core::components::UIRect>();
        if (highlighted) {
            rect.color = types::Color::BLACK;
            rect.color.a = 0.2f;
        } else {
            rect.color = core::types::Color::TRANSPARENT_COL;
        }
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UIFileExplorerFileNode)
