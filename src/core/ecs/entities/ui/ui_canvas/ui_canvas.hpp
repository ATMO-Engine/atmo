#pragma once

#include "clay.h"
#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "impl/clay_scroller.hpp"
#include "meta/meta.hpp"
#include "server/rendering/rid.hpp"

namespace atmo::core::components
{
    struct UICanvas {
        int layer = 1;
        bool visible = true;
        bool match_window = false;

        Clay_Context *clay_context = nullptr;
        Clay_Arena clay_arena{};
        /// Smooth wheel scrolling of this canvas's scroll containers (Clay keeps their offsets per context).
        impl::ClayScroller scroller;
        server::rendering::CanvasRid rd_canvas;
        server::rendering::CanvasItemRid item;
        server::rendering::ViewportRid attached_viewport;
        int applied_layer = 0;
        bool applied_visible = true;
    };
} // namespace atmo::core::components

template <> struct atmo::meta::ComponentMeta<atmo::core::components::UICanvas> {
    static constexpr const char *name = "UICanvas";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(
        atmo::meta::field<&atmo::core::components::UICanvas::layer>("layer"), atmo::meta::field<&atmo::core::components::UICanvas::visible>("visible"),
        atmo::meta::field<&atmo::core::components::UICanvas::match_window>("match_window"));
};

namespace atmo::core::ecs::entities
{
    /**
     * @brief Root of a UI tree. Lays out its UI children with its own Clay context and draws them over the world,
     *        whatever the camera. UI entities that are not under a canvas are not drawn.
     *
     *        The layout size is the project's window size, scaled to the window by its stretch mode, or the window
     *        size when the stretch mode is disabled or match_window is set. In the scene editor, the canvas is drawn
     *        in the window frame of the scene, and takes no input.
     */
    class UICanvas : public EntityRegistry::Registrable<UICanvas, Entity>
    {
    public:
        using EntityRegistry::Registrable<UICanvas, Entity>::Registrable;

        static void RegisterSystems(flecs::world *world);

        void initialize();

        static constexpr std::string_view LocalName()
        {
            return "UICanvas";
        }

        /**
         * @brief Position of the pointer in the space of the canvas being laid out. UI entities read it in draw()
         *        instead of InputManager::GetMousePosition(), which is in window space.
         */
        static types::Vector2 PointerPosition();
    };
} // namespace atmo::core::ecs::entities
