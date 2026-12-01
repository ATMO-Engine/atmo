#pragma once

#include <memory>
#include <vector>

#include "SDL3/SDL_surface.h"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/resource/atx/sprite_sheet.hpp"
#include "core/types.hpp"
#include "impl/clay_types.hpp"
#include "server/rendering/rid.hpp"

namespace atmo::core::components
{
    struct UISpriteSheetPreview {
        server::rendering::TextureRid texture;
        types::Vector2i sheet_size;
        image::extension::SheetGrid grid;
        int frame_count = 0;
        std::shared_ptr<ClayCustomRenderable> m_renderable;
    };
} // namespace atmo::core::components

template <> struct atmo::meta::ComponentMeta<atmo::core::components::UISpriteSheetPreview> {
    static constexpr const char *name = "UISpriteSheetPreview";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(atmo::meta::field<&atmo::core::components::UISpriteSheetPreview::frame_count>("frame_count"));
};

namespace atmo::core::ecs::entities
{
    /**
     * @brief Draws a copy of the preview's state, made in UISpriteSheetPreview::buildDecl
     */
    class SpriteSheetRenderable : public ClayCustomRenderable
    {
    public:
        components::UISpriteSheetPreview state;
        std::vector<types::Vector2i> cells;

        void render(server::rendering::CanvasCommandWriter &writer, const server::rendering::Rect2 &rect, float raster_scale) override;
    };

    /**
     * @brief Shows a sprite sheet and how it is sliced
     *
     * The sheet fits in the size given by the layout. The frames that are taken are outlined, the rest is darkened.
     */
    class UISpriteSheetPreview : public EntityRegistry::Registrable<UISpriteSheetPreview, UI>
    {
    public:
        using EntityRegistry::Registrable<UISpriteSheetPreview, UI>::Registrable;

        static void RegisterSystems(flecs::world *world);

        void initialize();

        static constexpr std::string_view LocalName()
        {
            return "UISpriteSheetPreview";
        }

        /**
         * @param sheet Surface in the SDL_PIXELFORMAT_RGBA32 format
         */
        void setSheet(const SDL_Surface &sheet);

        /**
         * @param frame_count Number of frames taken, from the first one
         */
        void setGrid(const image::extension::SheetGrid &grid, int frame_count);

        Clay_ElementDeclaration buildDecl() override;
    };
} // namespace atmo::core::ecs::entities
