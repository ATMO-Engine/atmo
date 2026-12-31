#include "scene_editor.hpp"
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>
#include "SDL3/SDL_keyboard.h"
#include "core/ecs/entities/2d/physics_2d/body_2d/dynamic_2d/dynamic_2d.hpp"
#include "core/ecs/entities/2d/physics_2d/body_2d/static_2d/static_2d.hpp"
#include "core/ecs/entities/2d/sprite_2d/sprite_2d.hpp"
#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_canvas/ui_canvas.hpp"
#include "core/ecs/entities/ui/ui_foldable_tree_item/ui_foldable_tree_item.hpp"
#include "core/ecs/entities/ui/ui_image/ui_image.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entities/window/window.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/event/event_registry.hpp"
#include "core/event/events/progress_tick_event/progress_tick_event.hpp"
#include "core/input/input_manager.hpp"
#include "core/resource/subresource_registry.hpp"
#include "core/resource/subresources/2d/shape/circle_shape2d.hpp"
#include "core/resource/subresources/2d/shape/rectangle_shape2d.hpp"
#include "core/scene/scene_loader.hpp"
#include "core/types.hpp"
#include "editor/editor_entities/ui_panel/ui_panel.hpp"
#include "editor/editor_entities/ui_popup/ui_popup.hpp"
#include "editor/editor_registry.hpp"
#include "editor/editors/editor.hpp"
#include "editor/file_dialog.hpp"
#include "editor/inspector_utils.hpp"
#include "flecs/addons/cpp/mixins/id/decl.hpp"
#include "meta/widget_registry.hpp"
#include "project/file.hpp"
#include "project/file_system.hpp"
#include "project/project_manager.hpp"
#include "spdlog/spdlog.h"

namespace atmo::editor
{
    SceneEditor::~SceneEditor()
    {
        if (m_tick_callback != 0)
            core::event::EventRegistry::RemoveCallBack<core::event::events::ProgressTickEvent>(m_tick_callback);
    }

    void SceneEditor::init(atmo::core::ecs::entities::UI &container)
    {
        flecs::entity root = container.getHandle().world().lookup("_Root");
        core::types::Vector2 dpi_scale{ 1.0f, 1.0f };
        if (root.is_valid() && root.has<core::components::Window>())
            dpi_scale = root.get<core::components::Window>().dpi_scale;
        m_scene_ctx = std::make_unique<EditorSceneContext>();
        m_scene_ctx->init(dpi_scale);

        if (m_scene_ctx && m_scene_ctx->isReady()) {
            auto viewport_image = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
            auto &viewport_img_comp = viewport_image->getComponentMutable<core::components::UIImage>();
            auto &viewport_image_layout = viewport_image->getComponentMutable<core::components::Layout>();

            viewport_img_comp.raw_texture = m_scene_ctx->getViewportTexture();
            viewport_image_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            viewport_image_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            viewport_image_layout.floating.enabled = true;
            viewport_image_layout.z_index = static_cast<uint16_t>(-1);
            viewport_image->setParent(container);
            m_viewport_image = viewport_image->getHandle();
        } else {
            spdlog::error("Couldn't create scene viewport");
        }

        m_tick_callback = core::event::EventRegistry::SetCallBack<core::event::events::ProgressTickEvent>(
            [this, ctx = m_scene_ctx.get(), handle = root, vp_img = m_viewport_image](core::event::events::ProgressTickEvent *evt) {
                if (handle.is_valid() && handle.has<core::components::Window>()) {
                    ctx->setDpiScale(handle.get<core::components::Window>().dpi_scale);

                    if (vp_img.is_valid() && vp_img.has<core::components::UIImage>()) {
                        const auto &img = vp_img.get<core::components::UIImage>();
                        const int w = static_cast<int>(img.rendered_size.x);
                        const int h = static_cast<int>(img.rendered_size.y);
                        if (w > 0 && h > 0)
                            ctx->resize(w, h);
                    }

                    ctx->tick(evt->delta_time);
                }

                auto [scroll, scroll_dt] = core::InputManager::GetScrollDelta("ui_scroll");
                if (scroll.x != 0.0f || scroll.y != 0.0f) {
#if defined(__APPLE__)
                    const bool ctrl_held = SDL_GetModState() & SDL_KMOD_GUI;
#else
                    const bool ctrl_held = SDL_GetModState() & SDL_KMOD_CTRL;
#endif
                    if (ctrl_held) {
                        const float factor = std::pow(1.12f, scroll.y);
                        ctx->zoom(factor, { ctx->getWidth() * 0.5f, ctx->getHeight() * 0.5f });
                    } else {
                        ctx->pan({ -scroll.x * 5.0f, scroll.y * 5.0f });
                    }
                }

                float pinch = core::InputManager::GetPinchScale("ui_pinch");
                if (pinch != 0.0f)
                    ctx->zoom(pinch, { ctx->getWidth() * 0.5f, ctx->getHeight() * 0.5f });

                for (auto &fn : m_inspector_update_fns) fn();
            });

        initEditorEntity(container);
    }

    void SceneEditor::createTools()
    {
        p_tools = { Editor::EditorTool{ .type = Editor::EditorTool::Type::TOGGLE_GROUP, .name = "select", .icon_path = "project://assets/icons/x.svg" },
                    Editor::EditorTool{ .type = Editor::EditorTool::Type::TOGGLE_GROUP, .name = "measure", .icon_path = "project://assets/icons/x.svg" } };
    }

    void SceneEditor::createDemoEntities()
    {
        spdlog::debug("Making demo entities.");

        auto rectangle_shape =
            core::resource::SubResourceRegistry::Create<core::resource::resources::RectangleShape2d>("SubResource::Shape2d::RectangleShape2d");
        rectangle_shape->setSize({ 800, 100 });

        auto static_body = core::ecs::EntityRegistry::CreateIn<core::ecs::entities::Static2d>(&m_scene_ctx->getWorld(), "Entity::Entity2d::Body2d::Static2d");
        static_body->addShape(rectangle_shape);
        static_body->setPosition({ 800, 500 });
        static_body->setParent(*m_scene_ctx->getScene());

        auto rectangle_shape2 =
            core::resource::SubResourceRegistry::Create<core::resource::resources::RectangleShape2d>("SubResource::Shape2d::RectangleShape2d");
        rectangle_shape2->setSize({ 80, 80 });

        auto dynamic_body =
            core::ecs::EntityRegistry::CreateIn<core::ecs::entities::Dynamic2d>(&m_scene_ctx->getWorld(), "Entity::Entity2d::Body2d::Dynamic2d");
        dynamic_body->addShape(rectangle_shape2);
        dynamic_body->setPosition({ 410, 100 });
        dynamic_body->setParent(*m_scene_ctx->getScene());

        auto circle_shape = core::resource::SubResourceRegistry::Create<core::resource::resources::CircleShape2d>("SubResource::Shape2d::CircleShape2d");
        circle_shape->setRadius(40.0f);
        circle_shape->getShapeDef().density = 2.0f;
        circle_shape->getShapeDef().material.rollingResistance = 0.02f;

        auto dynamic_body2 =
            core::ecs::EntityRegistry::CreateIn<core::ecs::entities::Dynamic2d>(&m_scene_ctx->getWorld(), "Entity::Entity2d::Body2d::Dynamic2d");
        dynamic_body2->addShape(circle_shape);
        dynamic_body2->setPosition({ 450, 0 });
        dynamic_body2->setParent(*m_scene_ctx->getScene());

        auto sprite = core::ecs::EntityRegistry::CreateIn<core::ecs::entities::Sprite2d>(&m_scene_ctx->getWorld(), "Entity::Entity2d::Sprite2d");
        // sprite->setPosition({ 1200, 500 });
        sprite->setParent(*dynamic_body2);
        sprite->setScale(core::types::Vector2(1, 1));
    }

    void SceneEditor::save()
    {
        std::filesystem::path scene_path(*p_file_path);
        if (scene_path.extension() != ".ascn") {
            scene_path += ".ascn";
            p_file_path = scene_path.string();
        }

        project::File scene_file = project::FileSystem::OpenFile(*p_file_path, std::ios::out);
        auto scene_data = glz::write<glz::opts{ .prettify = true }>(m_scene_ctx->getScene()->serialize()).value();
        scene_file.write(scene_data.c_str(), scene_data.size());
    }

    void SceneEditor::load()
    {
        if (!p_file_path)
            return;

        m_scene_ctx->loadSceneFromFile(*p_file_path);
    }

    flecs::entity SceneEditor::getSelectedEntity()
    {
        return m_selected_entity.is_valid() && m_selected_entity.is_alive() ? m_selected_entity : flecs::entity();
    }

    void SceneEditor::setSelectedEntity(flecs::entity new_slected_entity)
    {
        auto it = m_tree_buttons.find(new_slected_entity.id());
        if (it != m_tree_buttons.end() && it->second.is_alive()) {
            core::SignalQueue::QueueScope queue;
            core::ecs::entities::UIButton(it->second).press();
            return;
        }
        m_selected_entity = new_slected_entity;
    }

    void entityComponentFoldableTreeinit(flecs::entity entity, core::ecs::entities::Entity parent, std::vector<std::function<void()>> &update_fns)
    {
        core::ecs::entities::Entity ent(entity);
        std::vector<std::pair<flecs::id, const meta::TypeInfo *>> ti_vector;

        entity.each([&](flecs::id id) {
            if (id.is_pair())
                return;

            const meta::TypeInfo *ti = meta::MetaRegistry::Instance().findByFlecsId(id.raw_id());
            if (!ti || !ti->to_json)
                return;

            const void *comp = entity.try_get(id);
            if (!comp)
                return;

            ti_vector.emplace_back(std::make_pair(id, ti));
        });

        // The widgets write through pointers into the entity's components, taken now. A component added or removed
        // later moves the entity to another table and its data with it: the inspector is then made again, once, unless
        // it was made again in between (its first child is then another entity).
        const ecs_table_t *table = ecs_get_table(entity.world().c_ptr(), entity.id());
        update_fns.push_back([entity, parent, &update_fns, table, queued = std::make_shared<bool>(false)]() {
            if (*queued || !entity.is_alive() || ecs_get_table(entity.world().c_ptr(), entity.id()) == table)
                return;
            *queued = true;
            auto children = parent.getChildren();
            const flecs::entity_t first = children.empty() ? 0 : children[0].getHandle().id();
            core::SignalQueue::Enqueue([entity, parent, &update_fns, first]() {
                auto current = parent.getChildren();
                const flecs::entity_t now_first = current.empty() ? 0 : current[0].getHandle().id();
                if (!entity.is_alive() || !parent.isAlive() || now_first != first)
                    return;
                for (auto &child : current) child.destroy();
                update_fns.clear();
                entityComponentFoldableTreeinit(entity, parent, update_fns);
            });
        });

        for (auto &entity_ti : ti_vector) {
            auto child_UI = core::ecs::EntityRegistry::Create<core::ecs::entities::UIFoldableTreeItem>("Entity::UI::UIRect::UIFoldableTreeItem");
            auto &child_UI_layout = child_UI->getComponentMutable<core::components::Layout>();
            auto &child_UI_rect = child_UI->getComponentMutable<core::components::UIRect>();
            auto title_button = child_UI->getTitleButton();
            auto &title_button_rect = title_button.getComponentMutable<core::components::UIRect>();
            auto &title_button_comp = title_button.getComponentMutable<core::components::UIButton>();
            auto title_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");

            title_button_rect.color = core::types::Color::TRANSPARENT_COL;
            child_UI_rect.color = core::types::Color::TRANSPARENT_COL;
            child_UI_layout.direction = core::components::Layout::Direction::Vertical;
            child_UI_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            child_UI_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            child_UI_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 24.0f, 0.0f };
            child_UI_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
            child_UI_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Start;
            child_UI_layout.child_gap = 8;
            child_UI->setParent(parent);
            title_label->setText(entity_ti.second->name);
            title_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            title_label->setFontSize(16);
            title_label->setParent(title_button);

            for (auto &row : buildFieldWidgetRows(entity_ti.second, entity.try_get_mut(entity_ti.first), child_UI->getChildContainer())) {
                update_fns.push_back([entity, comp_id = entity_ti.first, field_info = row.field, w = row.widget]() {
                    void *ptr = entity.try_get_mut(comp_id);
                    if (!ptr)
                        return;
                    meta::WidgetRegistry::Instance().update(w, ptr, field_info);
                });
            }
        }

        if (!ent.hasScript()) {
            auto add_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto add_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");

            add_label->setText("Add Script");
            add_label->setFontSize(18);
            add_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            add_label->setParent(*add_btn);

            add_btn->getSignal<>("Pressed").connect([entity, parent, &update_fns]() {
                core::ecs::entities::Entity ent(entity);
                if (!ent.isAlive()) {
                    return;
                }
                ent.addScript();

                core::SignalQueue::Enqueue([entity, parent, &update_fns]() {
                    auto children = parent.getChildren();
                    for (auto &child : children) child.destroy();
                    update_fns.clear();
                    entityComponentFoldableTreeinit(entity, parent, update_fns);
                });
            });

            add_btn->setParent(parent);
        }
    }

    void createLeftPanel(atmo::core::ecs::entities::UI &scene_editor_container)
    {
        auto left_panel_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &left_panel_container_layout = left_panel_container->getComponentMutable<core::components::Layout>();

        left_panel_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        left_panel_container_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 320.0f, 320.0f };
        left_panel_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        left_panel_container_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Center;
        left_panel_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        left_panel_container->setParent(scene_editor_container);

        auto left_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIPanel>("Entity::UI::UIRect::UIPanel");
        auto &left_panel_rect = left_panel->getComponentMutable<core::components::UIRect>();
        auto &left_panel_layout = left_panel->getComponentMutable<core::components::Layout>();

        left_panel_rect.color = core::types::Color("F8F9FC");
        left_panel_rect.corner_radius = { 4, 4, 4, 4 };
        left_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        left_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        left_panel_layout.direction = core::components::Layout::Direction::Vertical;
        left_panel_layout.padding = { 16, 16, 8, 8 };
        left_panel_layout.child_gap = 8;
        left_panel->setParent(*left_panel_container);

        auto top_left_panel_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &top_left_panel_container_ui = top_left_panel_container->getComponentMutable<core::components::UI>();
        auto &top_left_panel_container_layout = top_left_panel_container->getComponentMutable<core::components::Layout>();

        top_left_panel_container_ui.modulate.a = 0;
        top_left_panel_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW,
        top_left_panel_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        top_left_panel_container_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 30.0f, 30.0f };
        top_left_panel_container_layout.child_gap = 8;
        top_left_panel_container->setParent(*left_panel);

        auto left_panel_search_bar = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &left_panel_search_bar_rect = left_panel_search_bar->getComponentMutable<core::components::UIRect>();
        auto &left_panel_search_bar_layout = left_panel_search_bar->getComponentMutable<core::components::Layout>();

        left_panel_search_bar_rect.color = core::types::Color::BLACK;
        left_panel_search_bar_rect.color.a = 0.0f;
        left_panel_search_bar_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        left_panel_search_bar_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        left_panel_search_bar->setParent(*top_left_panel_container);

        auto pin_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto &pin_btn_rect = pin_btn->getComponentMutable<core::components::UIRect>();
        pin_btn_rect.color.a = 0;
        pin_btn->getSignal<>("Released").connect([]() { spdlog::info("pin"); });
        pin_btn->setParent(*top_left_panel_container);

        auto pin_btn_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        pin_btn_icon->setTexturePath("project://assets/icons/pin.svg");
        pin_btn_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        pin_btn_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        pin_btn_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 18.0f, 18.0f };
        pin_btn_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        pin_btn_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 18.0f, 18.0f };
        pin_btn_icon->getComponentMutable<core::components::UIImage>().rotation = 45.0f;
        pin_btn_icon->setParent(*pin_btn);

        auto content_left_panel_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &content_left_panel_container_layout = content_left_panel_container->getComponentMutable<core::components::Layout>();

        content_left_panel_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        content_left_panel_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        content_left_panel_container_layout.direction = core::components::Layout::Direction::Vertical;
        content_left_panel_container_layout.child_gap = 8;
        content_left_panel_container->setParent(*left_panel);

        auto add_node_button = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto &add_node_button_rect = add_node_button->getComponentMutable<core::components::UIRect>();
        auto &add_node_button_layout = add_node_button->getComponentMutable<core::components::Layout>();
        auto text = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &text_ui = text->getComponentMutable<core::components::UI>();

        auto add_node_btn_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        add_node_btn_icon->setTexturePath("project://assets/icons/plus.svg");
        add_node_btn_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        add_node_btn_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        add_node_btn_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        add_node_btn_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        add_node_btn_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        add_node_btn_icon->setParent(*add_node_button);

        text->setText("Node");
        text->setFontSize(12);
        text->setFontBold(true);
        text->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        text->setParent(*add_node_button);
        add_node_button_rect.color = core::types::Color("#E3ECF8");
        add_node_button_rect.color.a = 1.0f;
        add_node_button_rect.corner_radius = { 4, 4, 4, 4 };
        add_node_button_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        add_node_button_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        add_node_button_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 36.0f, 36.0f };
        add_node_button->rename("Scene Editor Add Node Button");
        add_node_button->setParent(*content_left_panel_container);

        auto scene_viewport_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &scene_viewport_container_layout = scene_viewport_container->getComponentMutable<core::components::Layout>();

        scene_viewport_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        scene_viewport_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        scene_viewport_container_layout.direction = core::components::Layout::Direction::Vertical;
        scene_viewport_container_layout.clip.horizontal = true;
        scene_viewport_container_layout.clip.vertical = true;
        scene_viewport_container_layout.padding = { 0, 0, 8, 8 };
        scene_viewport_container->setParent(*content_left_panel_container);
        scene_viewport_container->rename("Scene Viewport Container");
    }

    void createRightPanel(atmo::core::ecs::entities::UI &scene_editor_container)
    {
        auto right_panel_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &right_panel_container_layout = right_panel_container->getComponentMutable<core::components::Layout>();
        right_panel_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        right_panel_container_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 320.0f, 320.0f };
        right_panel_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        right_panel_container_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Center;
        right_panel_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        right_panel_container->setParent(scene_editor_container);

        auto right_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIPanel>("Entity::UI::UIRect::UIPanel");
        auto &right_panel_rect = right_panel->getComponentMutable<core::components::UIRect>();
        auto &right_panel_layout = right_panel->getComponentMutable<core::components::Layout>();

        right_panel_rect.color = core::types::Color::WHITE;
        right_panel_rect.corner_radius = { 4, 4, 4, 4 };
        right_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        right_panel_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 0.0f, 320.0f };
        right_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        right_panel_layout.direction = core::components::Layout::Direction::Vertical;
        right_panel_layout.padding = { 16, 16, 8, 8 };
        right_panel_layout.child_gap = 8;
        right_panel->setParent(*right_panel_container);

        auto top_right_panel_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &top_right_panel_container_layout = top_right_panel_container->getComponentMutable<core::components::Layout>();
        top_right_panel_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        top_right_panel_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        top_right_panel_container_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 30.0f, 30.0f };
        top_right_panel_container_layout.child_gap = 8;
        top_right_panel_container->setParent(*right_panel);

        auto right_panel_search_bar = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &right_panel_search_bar_rect = right_panel_search_bar->getComponentMutable<core::components::UIRect>();
        auto &right_panel_search_bar_layout = right_panel_search_bar->getComponentMutable<core::components::Layout>();

        right_panel_search_bar_rect.color = core::types::Color::BLACK;
        right_panel_search_bar_rect.color.a = 0.0f;
        right_panel_search_bar_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        right_panel_search_bar_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        right_panel_search_bar->setParent(*top_right_panel_container);

        auto pin_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto &pin_btn_rect = pin_btn->getComponentMutable<core::components::UIRect>();
        pin_btn_rect.color.a = 0;
        pin_btn->getSignal<>("Released").connect([]() { spdlog::info("pin"); });
        pin_btn->setParent(*top_right_panel_container);

        auto pin_btn_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        pin_btn_icon->setTexturePath("project://assets/icons/pin.svg");
        pin_btn_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        pin_btn_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        pin_btn_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 18.0f, 18.0f };
        pin_btn_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        pin_btn_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 18.0f, 18.0f };
        pin_btn_icon->getComponentMutable<core::components::UIImage>().rotation = 45.0f;
        pin_btn_icon->setParent(*pin_btn);

        auto content_right_panel_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &content_right_panel_container_layout = content_right_panel_container->getComponentMutable<core::components::Layout>();

        content_right_panel_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        content_right_panel_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        content_right_panel_container_layout.direction = core::components::Layout::Direction::Vertical;
        content_right_panel_container_layout.child_gap = 8;
        content_right_panel_container->setParent(*right_panel);

        auto component_viewport_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &component_viewport_container_layout = component_viewport_container->getComponentMutable<core::components::Layout>();

        component_viewport_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        component_viewport_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        component_viewport_container_layout.direction = core::components::Layout::Direction::Vertical;
        component_viewport_container_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        component_viewport_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Start;
        component_viewport_container_layout.padding = { 0, 0, 8, 8 };
        component_viewport_container->setParent(*content_right_panel_container);
        component_viewport_container->rename("Scene Component Container");
    }

    void SceneEditor::initEditorEntity(atmo::core::ecs::entities::UI &container)
    {
        auto scene_editor_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &scene_editor_container_layout = scene_editor_container->getComponentMutable<core::components::Layout>();

        scene_editor_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        scene_editor_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        scene_editor_container_layout.padding = { 16, 16, 8, 16 };
        scene_editor_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::End;
        scene_editor_container->setParent(container);

        createLeftPanel(*scene_editor_container);

        auto middle_panel_spacer = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &middle_panel_spacer_layout = middle_panel_spacer->getComponentMutable<core::components::Layout>();

        middle_panel_spacer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        middle_panel_spacer->setParent(*scene_editor_container);

        createRightPanel(*scene_editor_container);

        auto scene_viewport = scene_editor_container->findChildRecursive("Scene Viewport Container");
        auto component_viewport = scene_editor_container->findChildRecursive("Scene Component Container");
        auto add_node_button = scene_editor_container->findChildRecursive("Scene Editor Add Node Button");

        if (add_node_button.isAlive()) {
            auto wrapped = core::ecs::EntityRegistry::Wrap(add_node_button);
            auto *ui = dynamic_cast<core::ecs::entities::UI *>(wrapped.get());
            ui->getSignal<>("Released").connect([this, button = add_node_button]() {
                createNewEntitySelectionPopup(core::ecs::entities::UI(button.getHandle()).getCanvas(), *m_scene_ctx->getScene());
            });
        }

        if (component_viewport.isAlive() && scene_viewport.isAlive()) {
            if (m_scene_ctx && m_scene_ctx->isReady() && m_scene_ctx->getScene()) {
                for (auto &entity : m_scene_ctx->getScene()->getChildren()) {
                    sceneEntityFoldableTreeinit(entity, scene_viewport, component_viewport);
                }
            }

            m_scene_ctx->getScene()
                ->getSignal<core::ecs::entities::Entity>("child_added")
                .connect([this, scene_viewport, component_viewport](core::ecs::entities::Entity entity) {
                    sceneEntityFoldableTreeinit(entity, scene_viewport, component_viewport);
                });
        }
    }

    struct TreeRowEntities {
        core::ecs::entities::Entity container;
        core::ecs::entities::Entity ui;
        core::ecs::entities::Entity title_label;
        core::ecs::entities::Entity add_child_button;
        core::ecs::entities::Entity load_prefab_button;
        core::ecs::entities::Entity save_prefab_button;
        core::ecs::entities::Entity close_button;
    };

    TreeRowEntities createTreeEntity(core::ecs::entities::Entity entity, core::ecs::entities::Entity parent)
    {
        auto child_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &child_container_layout = child_container->getComponentMutable<core::components::Layout>();
        auto child_UI = core::ecs::EntityRegistry::Create<core::ecs::entities::UIFoldableTreeItem>("Entity::UI::UIRect::UIFoldableTreeItem");
        auto &child_UI_layout = child_UI->getComponentMutable<core::components::Layout>();
        auto &child_UI_rect = child_UI->getComponentMutable<core::components::UIRect>();
        auto child_ui_btn = child_UI->getTitleButton();
        auto title_bar = child_ui_btn.getParent();
        auto &child_ui_btn_rect = child_ui_btn.getComponentMutable<core::components::UIRect>();
        auto title_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");

        child_UI_rect.color = core::types::Color::TRANSPARENT_COL;
        child_container_layout.direction = core::components::Layout::Direction::Vertical;
        child_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        child_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        child_container_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 26.0f, 0.0f };
        child_container_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        child_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        child_UI_layout.direction = core::components::Layout::Direction::Vertical;
        child_UI_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        child_UI_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        child_UI_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 24.0f, 0.0f };
        child_UI_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        child_UI_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        child_UI_layout.child_gap = 8;
        child_ui_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        child_UI->setParent(*child_container);
        child_container->setParent(parent);
        title_label->setText(std::string(entity.name()));
        title_label->setFontSize(12);
        title_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        title_label->setParent(child_ui_btn);

        auto add_child_entity_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto add_child_entity_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        auto &add_child_entity_btn_rect = add_child_entity_btn->getComponentMutable<core::components::UIRect>();
        add_child_entity_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        auto &add_child_entity_btn_layout = add_child_entity_btn->getComponentMutable<core::components::Layout>();
        add_child_entity_btn->getComponentMutable<core::components::UI>().visible = true;
        add_child_entity_btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        add_child_entity_btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        add_child_entity_btn_layout.aspect_ratio = { 1.0f, 1.0f };
        add_child_entity_icon->setTexturePath("project://assets/icons/plus.svg");
        add_child_entity_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        add_child_entity_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        add_child_entity_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        add_child_entity_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        add_child_entity_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        add_child_entity_icon->setParent(*add_child_entity_btn);
        add_child_entity_btn->setParent(title_bar);

        auto load_prefab_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto load_prefab_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        auto &load_prefab_btn_rect = load_prefab_btn->getComponentMutable<core::components::UIRect>();
        load_prefab_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        auto &load_prefab_btn_layout = load_prefab_btn->getComponentMutable<core::components::Layout>();
        load_prefab_btn->getComponentMutable<core::components::UI>().visible = true;
        load_prefab_btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        load_prefab_btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        load_prefab_btn_layout.aspect_ratio = { 1.0f, 1.0f };
        load_prefab_icon->setTexturePath("project://assets/icons/placeholder-folder-open.svg");
        load_prefab_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        load_prefab_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        load_prefab_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        load_prefab_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        load_prefab_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        load_prefab_icon->setParent(*load_prefab_btn);
        load_prefab_btn->setParent(title_bar);

        auto save_prefab_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto save_prefab_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        auto &save_prefab_btn_rect = save_prefab_btn->getComponentMutable<core::components::UIRect>();
        save_prefab_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        auto &save_prefab_btn_layout = save_prefab_btn->getComponentMutable<core::components::Layout>();
        save_prefab_btn->getComponentMutable<core::components::UI>().visible = true;
        save_prefab_btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        save_prefab_btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        save_prefab_btn_layout.aspect_ratio = { 1.0f, 1.0f };
        save_prefab_icon->setTexturePath("project://assets/icons/placeholder-save.svg");
        save_prefab_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        save_prefab_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        save_prefab_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        save_prefab_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        save_prefab_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        save_prefab_icon->setParent(*save_prefab_btn);
        save_prefab_btn->setParent(title_bar);

        auto close_create_entity_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto close_create_entity_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        auto &close_create_entity_btn_rect = close_create_entity_btn->getComponentMutable<core::components::UIRect>();
        close_create_entity_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        auto &close_create_entity_btn_layout = close_create_entity_btn->getComponentMutable<core::components::Layout>();
        close_create_entity_btn->getComponentMutable<core::components::UI>().visible = true;
        close_create_entity_btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        close_create_entity_btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        close_create_entity_btn_layout.aspect_ratio = { 1.0f, 1.0f };
        close_create_entity_icon->setTexturePath("project://assets/icons/x.svg");
        close_create_entity_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        close_create_entity_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        close_create_entity_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        close_create_entity_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        close_create_entity_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        close_create_entity_icon->setParent(*close_create_entity_btn);
        close_create_entity_btn->setParent(title_bar);

        return { *child_container, *child_UI, *title_label, *add_child_entity_btn, *load_prefab_btn, *save_prefab_btn, *close_create_entity_btn };
    }

    void SceneEditor::sceneEntityFoldableTreeinit(
        core::ecs::entities::Entity entity, core::ecs::entities::Entity parent, core::ecs::entities::Entity component_container)
    {
        auto entity_handle = entity.getHandle();
        auto [child_container, child_UI, title_label, add_child_btn, load_prefab_btn, save_prefab_btn, close_create_entity_btn] =
            createTreeEntity(entity, parent);

        auto wrapped = core::ecs::EntityRegistry::Wrap(child_UI);
        auto ui = dynamic_cast<core::ecs::entities::UIFoldableTreeItem *>(wrapped.get());

        auto title_button = ui->getTitleButton();
        auto &title_button_comp = title_button.getComponentMutable<core::components::UIButton>();
        title_button_comp.toggle = true;
        title_button_comp.group = 1;
        title_button_comp.group_highlight = true;
        auto title_button_handle = title_button.getHandle();
        m_tree_buttons[entity_handle.id()] = title_button_handle;

        title_button.getSignal<bool>("Toggle").connect([this, entity_handle, title_button_handle, component_container, child_container](bool state) {
            if (state) {
                m_selected_entity = entity_handle;
                auto children = component_container.getChildren();

                for (auto &child : children) child.destroy();
                m_inspector_update_fns.clear();
                entityComponentFoldableTreeinit(m_selected_entity, component_container, m_inspector_update_fns);
            }
        });

        for (auto &child : entity.getChildren()) sceneEntityFoldableTreeinit(child, ui->getChildContainer(), component_container);

        entity.getSignal<std::string, std::string>("renamed").connect([title_label](const std::string &, const std::string &new_name) {
            if (title_label.isAlive())
                core::ecs::entities::UILabel(title_label.getHandle()).setText(new_name);
        });

        entity.getSignal<core::ecs::entities::Entity>("child_added").connect([this, child_UI, component_container](core::ecs::entities::Entity child) {
            sceneEntityFoldableTreeinit(child, core::ecs::entities::UIFoldableTreeItem(child_UI).getChildContainer(), component_container);
        });

        entity.getParent()
            .getSignal<core::ecs::entities::Entity>("child_removed")
            .connect([this, child_container, entity_handle, component_container](core::ecs::entities::Entity removed_child) mutable {
                if (removed_child.getHandle() != entity_handle)
                    return;

                if (m_selected_entity == entity_handle) {
                    for (auto &child : component_container.getChildren()) child.destroy();
                    m_inspector_update_fns.clear();
                    m_selected_entity = flecs::entity();
                }

                m_tree_buttons.erase(entity_handle.id());
                if (child_container.isAlive())
                    child_container.destroy();
            });

        add_child_btn.getSignal<>("Released").connect([add_child_btn, entity, this]() mutable {
            auto canvas = core::ecs::entities::UI(add_child_btn.getHandle()).getCanvas();
            core::SignalQueue::Enqueue([canvas, entity, this]() mutable { createNewEntitySelectionPopup(canvas, entity); });
        });

        load_prefab_btn.getSignal<>("Released").connect([entity]() {
            core::SignalQueue::Enqueue([entity]() {
                static constexpr SDL_DialogFileFilter filters[] = { { "Prefab", "ascn" } };

                ShowOpenFileDialog(
                    [entity](const std::string &path) {
                        core::SignalQueue::Enqueue([entity, path]() { core::scene::SceneLoader::InstantiatePrefab(path, entity); });
                    },
                    project::ProjectManager::GetCurrentProjectPath().string(),
                    filters);
            });
        });

        save_prefab_btn.getSignal<>("Released").connect([entity]() mutable {
            auto prefab_data = glz::write<glz::opts{ .prettify = true }>(entity.serialize()).value();

            core::SignalQueue::Enqueue([prefab_data = std::move(prefab_data)]() mutable {
                static constexpr SDL_DialogFileFilter filters[] = { { "Prefab", "ascn" } };

                ShowSaveFileDialog(
                    [prefab_data = std::move(prefab_data)](const std::string &path) {
                        std::filesystem::path prefab_path(path);
                        if (prefab_path.extension() != ".ascn")
                            prefab_path += ".ascn";

                        project::File prefab_file = project::FileSystem::OpenFile(prefab_path.string(), std::ios::out);
                        prefab_file.write(prefab_data.c_str(), prefab_data.size());
                        spdlog::info("Saved prefab to {}", prefab_path.string());
                    },
                    project::ProjectManager::GetCurrentProjectPath().string(),
                    filters);
            });
        });

        close_create_entity_btn.getSignal<>("Released").connect([entity]() mutable { core::SignalQueue::Enqueue([entity]() mutable { entity.destroy(); }); });
    };

    void createEntitySelectionPopup(core::ecs::entities::Entity parent)
    {
        auto create_entity_popup = core::ecs::EntityRegistry::Create<core::ecs::entities::UIPopup>("Entity::UI::UIRect::UIPopup");
        auto create_entity_bg = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &create_entity_bg_layout = create_entity_bg->getComponentMutable<core::components::Layout>();
        auto &create_entity_bg_rect = create_entity_bg->getComponentMutable<core::components::UIRect>();

        create_entity_bg_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        create_entity_bg_layout.width.size = 0.45f;
        create_entity_bg_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        create_entity_bg_layout.height.size = 0.75f;
        create_entity_bg_layout.direction = core::components::Layout::Direction::Vertical;
        create_entity_bg_layout.padding = { 8, 8, 8, 8 };
        create_entity_bg_layout.child_gap = 8;
        create_entity_bg_rect.color = core::types::Color("#F8F9FC");
        create_entity_bg->setParent(*create_entity_popup);
        create_entity_popup->setParent(parent);
        create_entity_popup->rename("Create Entity Popup");

        auto create_entity_top_bar = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &create_entity_top_bar_layout = create_entity_top_bar->getComponentMutable<core::components::Layout>();

        create_entity_top_bar_layout.direction = core::components::Layout::Direction::Horizontal;
        create_entity_top_bar_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        create_entity_top_bar_layout.width.size = 1.0f;
        create_entity_top_bar_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        create_entity_top_bar_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 32.0f, 32.0f };
        create_entity_top_bar_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Center;
        create_entity_top_bar_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        create_entity_top_bar->setParent(*create_entity_bg);

        auto label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        label->setFontPath("project://assets/fonts/Nunito/Nunito.ttf");
        label->setFontSize(14);
        label->setFontBold(true);
        label->setText("atmo.create_new_entity");
        label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        label->setParent(*create_entity_top_bar);

        auto close_btn_holder = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto close_btn_holder_layout = close_btn_holder->getComponentMutable<core::components::Layout>();

        close_btn_holder_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        close_btn_holder_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        close_btn_holder_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::End;
        close_btn_holder->setParent(*create_entity_top_bar);

        auto close_create_entity_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto &close_create_entity_btn_rect = close_create_entity_btn->getComponentMutable<core::components::UIRect>();
        auto &close_create_entity_btn_layout = close_create_entity_btn->getComponentMutable<core::components::Layout>();

        close_create_entity_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        close_create_entity_btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        close_create_entity_btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        close_create_entity_btn_layout.aspect_ratio = { 1.0f, 1.0f };
        close_create_entity_btn->setParent(*close_btn_holder);
        close_create_entity_btn->getSignal<>("Released").connect([create_entity_popup]() { create_entity_popup->destroy(); });

        auto close_create_entity_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");

        close_create_entity_icon->setTexturePath("project://assets/icons/x.svg");
        close_create_entity_icon->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        close_create_entity_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        close_create_entity_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        close_create_entity_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        close_create_entity_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        close_create_entity_icon->setParent(*close_create_entity_btn);

        auto entity_creation_button_list = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &entity_creation_button_list_layout = entity_creation_button_list->getComponentMutable<core::components::Layout>();

        entity_creation_button_list_layout.direction = core::components::Layout::Direction::Vertical;
        entity_creation_button_list_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        entity_creation_button_list_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        entity_creation_button_list_layout.child_gap = 8;
        entity_creation_button_list_layout.clip.vertical = true;
        entity_creation_button_list_layout.clip.horizontal = true;
        entity_creation_button_list->setParent(*create_entity_bg);
        entity_creation_button_list->rename("Entity Creation List");
    }

    void SceneEditor::createNewEntitySelectionPopup(core::ecs::entities::Entity popup_parent, core::ecs::entities::Entity new_entity_parent)
    {
        if (!popup_parent.isAlive())
            return;

        auto tree = atmo::core::ecs::EntityRegistry::GetEntriesTree();
        createEntitySelectionPopup(popup_parent);

        core::ecs::entities::Entity create_entity_popup = popup_parent.findChildRecursive("Create Entity Popup");
        auto entity_creation_button_list = popup_parent.findChildRecursive("Entity Creation List");

        if (!create_entity_popup.isAlive() || !entity_creation_button_list.isAlive()) {
            return;
        }

        std::function<void(core::ecs::EntityRegistry::EntryTree &, core::ecs::entities::Entity &)> buildTreeUI;
        buildTreeUI = [&](core::ecs::EntityRegistry::EntryTree &node, core::ecs::entities::Entity &parentUI) {
            size_t pos = node.name.rfind("::");
            std::string label_name = (pos == std::string::npos) ? node.name : node.name.substr(pos + 2);

            if (node.children.empty()) {
                if (!core::ecs::EntityRegistry::IsAbstract(node.name)) {
                    auto button = makeEntityCreationButton(node.name, new_entity_parent);
                    button.getSignal<>("Released").connect([create_entity_popup]() mutable { create_entity_popup.destroy(); });
                    button.setParent(parentUI);
                }
                return;
            }

            auto foldable = core::ecs::EntityRegistry::Create<core::ecs::entities::UIFoldableTreeItem>("Entity::UI::UIRect::UIFoldableTreeItem");
            auto &foldable_rect = foldable->getComponentMutable<core::components::UIRect>();
            auto &foldable_layout = foldable->getComponentMutable<core::components::Layout>();
            auto title_btn = foldable->getTitleButton();
            auto &title_btn_rect = title_btn.getComponentMutable<core::components::UIRect>();
            auto title_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");

            auto entity_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
            entity_icon->getComponentMutable<core::components::UIImage>().texture_path = core::ecs::EntityRegistry::GetIconPath(node.name);
            entity_icon->getComponentMutable<core::components::UI>().modulate = core::ecs::EntityRegistry::GetIconColor(node.name);
            entity_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            entity_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
            entity_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            entity_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
            entity_icon->setParent(title_btn);

            foldable_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            foldable_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            foldable_rect.color = core::types::Color::TRANSPARENT_COL;
            title_btn_rect.color = core::types::Color::TRANSPARENT_COL;
            title_label->setFontPath("project://assets/fonts/Nunito/Nunito.ttf");
            title_label->setText(label_name);
            title_label->setFontSize(11);
            title_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            title_label->setParent(title_btn);
            foldable->setParent(parentUI);
            if (!core::ecs::EntityRegistry::IsAbstract(node.name)) {
                foldable->getTitleButton().getSignal<>("Released").connect([this, create_entity_popup, new_entity_parent, entity = node.name]() mutable {
                    createSceneEntity(entity, new_entity_parent);
                    create_entity_popup.destroy();
                });
            }

            auto childContainer = foldable->getChildContainer();

            for (auto &child : node.children) {
                buildTreeUI(child, childContainer);
            }
        };

        buildTreeUI(tree, entity_creation_button_list);
    }

    core::ecs::entities::UIButton SceneEditor::makeEntityCreationButton(const std::string &entity_id, core::ecs::entities::Entity new_entity_parent)
    {
        auto create_entity_btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto &create_entity_btn_layout = create_entity_btn->getComponentMutable<core::components::Layout>();
        auto &create_entity_btn_rect = create_entity_btn->getComponentMutable<core::components::UIRect>();

        create_entity_btn_rect.color = core::types::Color::TRANSPARENT_COL;
        create_entity_btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        create_entity_btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        create_entity_btn_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 20.0f, 0.0f };
        create_entity_btn_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 20.0f, 0.0f };
        create_entity_btn_layout.padding = { 8, 8, 8, 8 };
        create_entity_btn_layout.child_gap = 8;
        create_entity_btn_layout.direction = core::components::Layout::Direction::Vertical;
        create_entity_btn->getSignal<>("Released").connect([this, entity_id, new_entity_parent]() { createSceneEntity(entity_id, new_entity_parent); });

        auto create_entity_topbar = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto create_entity_topbar_layout = create_entity_topbar->getComponentMutable<core::components::Layout>();

        create_entity_topbar_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        create_entity_topbar_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        create_entity_topbar_layout.child_gap = 8;
        create_entity_topbar->setParent(*create_entity_btn);

        size_t pos = entity_id.rfind("::");
        std::string label_name = (pos == std::string::npos) ? entity_id : entity_id.substr(pos + 2);

        auto entity_icon = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
        entity_icon->getComponentMutable<core::components::UIImage>().texture_path = core::ecs::EntityRegistry::GetIconPath(entity_id);
        entity_icon->getComponentMutable<core::components::UI>().modulate = core::ecs::EntityRegistry::GetIconColor(entity_id);
        entity_icon->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        entity_icon->getComponentMutable<core::components::Layout>().width.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        entity_icon->getComponentMutable<core::components::Layout>().height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        entity_icon->getComponentMutable<core::components::Layout>().height.size = core::components::Layout::SizingAxis::MinMax{ 12.0f, 12.0f };
        entity_icon->setParent(*create_entity_topbar);

        auto label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");

        label->setFontPath("project://assets/fonts/Nunito/Nunito.ttf");
        label->setText(label_name);
        label->setFontSize(11);
        label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        label->setParent(*create_entity_topbar);

        return *create_entity_btn;
    }

    void SceneEditor::createSceneEntity(const std::string &entity_id, core::ecs::entities::Entity parent)
    {
        auto entity = core::ecs::EntityRegistry::CreateIn(&m_scene_ctx->getWorld(), entity_id);
        if (!entity)
            return;

        auto place = [](core::ecs::entities::Entity &child, core::ecs::entities::Entity new_parent, std::string_view type) {
            const std::size_t pos = type.rfind("::");
            child.rename(new_parent.uniqueChildName(pos == std::string_view::npos ? type : type.substr(pos + 2)));
            child.setParent(new_parent);
        };

        if (entity->hasComponent<core::components::UI>() && !parent.hasComponent<core::components::UI>() &&
            !parent.hasComponent<core::components::UICanvas>()) {
            auto canvas = core::ecs::EntityRegistry::CreateIn(&m_scene_ctx->getWorld(), "Entity::UICanvas");
            place(*canvas, parent, "UICanvas");
            place(*entity, *canvas, entity_id);
            return;
        }

        place(*entity, parent, entity_id);
    }
} // namespace atmo::editor

ATMO_REGISTER_EDITOR(atmo::editor::SceneEditor);
