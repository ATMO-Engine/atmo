#pragma once

#include <flecs.h>
#include <memory>
#include <vector>

#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "impl/clay_types.hpp"

namespace atmo::core::ecs::entities
{
    class UIFoldableTreeGuides : public ClayCustomRenderable
    {
    public:
        struct Anchor {
            Clay_ElementId row{};
            Clay_ElementId stub_target{};
            float stub_offset = -2.0f;
        };

        bool enabled = true;
        float indent = 16.0f;
        float row_height = 24.0f;
        types::Color color{ 0.0f, 0.0f, 0.0f, 0.25f };
        std::vector<Anchor> anchors;

        void render(server::rendering::CanvasCommandWriter &writer, const server::rendering::Rect2 &rect, float raster_scale) override;
    };
} // namespace atmo::core::ecs::entities

namespace atmo::core::components
{
    struct UIFoldableTreeItem {
        bool open = true;
        float indent = 16.0f;
        bool show_guides = true;
        types::Color guide_color{ 0.0f, 0.0f, 0.0f, 0.25f };

        std::shared_ptr<ecs::entities::UIFoldableTreeGuides> guides;

        flecs::entity row;
        flecs::entity chevron;
        flecs::entity chevron_icon;
        flecs::entity title_button;
        flecs::entity trailing;
        flecs::entity child_container;
    };
} // namespace atmo::core::components

template <> struct atmo::meta::ComponentMeta<atmo::core::components::UIFoldableTreeItem> {
    static constexpr const char *name = "FoldableTreeItem";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::UIFoldableTreeItem::open>("open"),
        atmo::meta::field<&atmo::core::components::UIFoldableTreeItem::indent>("indent"),
        atmo::meta::field<&atmo::core::components::UIFoldableTreeItem::show_guides>("show_guides"),
        atmo::meta::field<&atmo::core::components::UIFoldableTreeItem::guide_color>("guide_color").withWidget("color_picker"));
};

namespace atmo::core::ecs::entities
{
    class UIFoldableTreeItem : public EntityRegistry::Registrable<UIFoldableTreeItem, UIRect>
    {
    public:
        using EntityRegistry::Registrable<UIFoldableTreeItem, UIRect>::Registrable;

        static constexpr float row_height = 24.0f;
        static constexpr float chevron_size = 16.0f;
        static constexpr std::uint16_t row_gap = 4;

        static void RegisterSystems(flecs::world *world);

        void initialize();

        static constexpr std::string_view LocalName()
        {
            return "UIFoldableTreeItem";
        }

        UI getRow() const;
        UIButton getOpenButton() const;
        UIButton getTitleButton() const;
        UI getTrailing() const;
        UI getChildContainer() const;

        bool isOpen() const;
        void setOpen(bool open);
        bool hasChildItems() const;

        Clay_ElementDeclaration buildDecl() override;
        void draw(float delta_time) override;
    };
} // namespace atmo::core::ecs::entities
