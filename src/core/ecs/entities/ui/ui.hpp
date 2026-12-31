#pragma once

#include <memory>
#include <string>

#include "clay.h"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/window/window.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "impl/clay_types.hpp"
#include "meta/meta.hpp"


namespace atmo::core::components
{
    struct UI {
        bool visible{ true };
        types::Color modulate{ types::Color::WHITE };
        Clay_ElementId element_id{};
    };

    struct UICustomRenderable {
        std::shared_ptr<ClayCustomRenderable> renderable;
    };
} // namespace atmo::core::components

template <> struct atmo::meta::ComponentMeta<atmo::core::components::UI> {
    static constexpr const char *name = "UI";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::UI::UI::visible>("visible"),
        atmo::meta::field<&atmo::core::components::UI::UI::modulate>("modulate").withWidget("color_picker"));
};

namespace atmo::core::ecs::entities
{
    class UI : public EntityRegistry::Registrable<UI, Entity>
    {
    public:
        using EntityRegistry::Registrable<UI, Entity>::Registrable;

        static void RegisterSystems(flecs::world *world);

        void initialize();

        static constexpr std::string_view LocalName()
        {
            return "UI";
        }

        void internalDraw(float delta_time);
        /**
         * @brief
         * Called inside PostUpdate flecs pipeline by InternalDraw
         * @param delta_time Seconds elapsed since the previous frame
         */
        virtual void draw(float delta_time);

        std::shared_ptr<entities::Window> getWindow() const;

        /**
         * @brief The canvas that draws this entity: its first ancestor that is not a UI entity, if that one is a UICanvas.
         * @return The canvas, or an invalid entity when this entity is not drawn.
         */
        Entity getCanvas() const;

        bool isPointerOver() const;

    protected:
        virtual Clay_ElementDeclaration buildDecl();

        Clay_ElementId getIdForEntity();

    private:
        void configureSizingAxis(Clay_SizingAxis &sizing, const components::Layout::SizingAxis &axis);
    };
} // namespace atmo::core::ecs::entities
