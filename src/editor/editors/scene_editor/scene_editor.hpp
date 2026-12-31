#pragma once

#include <cstdint>

#include <memory>
#include <string>
#include <unordered_map>

#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "editor/editor_registry.hpp"
#include "editor/editors/editor.hpp"
#include "editor/editors/scene_editor/editor_scene_context.hpp"

#include "luau/luau.hpp"
#include "luau/script_instance.hpp"

namespace atmo::editor
{
    class SceneEditor : public EditorRegistry::Registrable<SceneEditor, Editor>
    {
    public:
        using EditorRegistry::Registrable<SceneEditor, Editor>::Registrable;

        ~SceneEditor() override;

        static constexpr std::string_view LocalName()
        {
            return "SceneEditor";
        }

        std::string_view name() override
        {
            return "atmo.editors.scene_editor.name";
        }

        std::string_view description() override
        {
            return "atmo.editors.scene_editor.description";
        }

        std::string_view iconPath() override
        {
            return "project://assets/icons/gamepad.svg";
        }

        std::string_view getTypeName() const override
        {
            return FullName();
        }

        std::vector<std::string_view> fileExtensions() const override
        {
            return { ".ascn" };
        }

        void init(atmo::core::ecs::entities::UI &container) override;
        void createTools() override;

        void createDemoEntities();

        void save() override;
        void load() override;

        void
        sceneEntityFoldableTreeinit(core::ecs::entities::Entity entity, core::ecs::entities::Entity parent, core::ecs::entities::Entity component_container);
        void createNewEntitySelectionPopup(core::ecs::entities::Entity popup_parent, core::ecs::entities::Entity new_entity_parent);
        core::ecs::entities::UIButton makeEntityCreationButton(const std::string &entity_id, core::ecs::entities::Entity new_entity_parent);
        void createAddEntityFodableTree(EditorRegistry::EntryTree &tree, core::ecs::entities::Entity parentUI);
        flecs::entity getSelectedEntity();
        void setSelectedEntity(flecs::entity new_slected_entity);
        void initEditorEntity(atmo::core::ecs::entities::UI &container);

        EditorSceneContext *getSceneContext() const
        {
            return m_scene_ctx.get();
        }

    private:
        /**
         * @brief Create an entity of type @p entity_id in the scene, under @p parent. A UI entity whose parent is neither UI
         *        nor a UICanvas is put in a new UICanvas, since UI entities are only drawn under a canvas.
         */
        void createSceneEntity(const std::string &entity_id, core::ecs::entities::Entity parent);

        std::uint32_t m_tick_callback = 0;
        flecs::entity m_selected_entity;
        std::unordered_map<flecs::entity_t, flecs::entity> m_tree_buttons;
        flecs::entity m_viewport_image;
        flecs::entity m_viewport_area;
        std::unique_ptr<EditorSceneContext> m_scene_ctx;
        std::vector<std::function<void()>> m_inspector_update_fns;
    };
} // namespace atmo::editor
