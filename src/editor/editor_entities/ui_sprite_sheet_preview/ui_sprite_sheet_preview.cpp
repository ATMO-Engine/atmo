#include "ui_sprite_sheet_preview.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

#include "meta/auto_register.hpp"
#include "server/rendering/rendering_server.hpp"

namespace atmo::core::ecs::entities
{
    namespace
    {
        const types::Color BACKGROUND{ 0.25f, 0.25f, 0.25f, 1.0f };
        const types::Color OUTSIDE{ 0.0f, 0.0f, 0.0f, 0.6f };
        const types::Color OUTLINE{ 1.0f, 0.8f, 0.0f, 1.0f };
    } // namespace

    void SpriteSheetRenderable::render(server::rendering::CanvasCommandWriter &writer, const server::rendering::Rect2 &rect, float)
    {
        writer.addRect(rect, BACKGROUND);
        const types::Vector2i size = state.sheet_size;
        if (!state.texture.isValid() || size.x <= 0 || size.y <= 0)
            return;

        const float scale = std::min(rect.size.x / static_cast<float>(size.x), rect.size.y / static_cast<float>(size.y));
        const types::Vector2 origin{ rect.position.x + (rect.size.x - static_cast<float>(size.x) * scale) * 0.5f,
                                     rect.position.y + (rect.size.y - static_cast<float>(size.y) * scale) * 0.5f };
        const server::rendering::Rect2 sheet{ origin, { static_cast<float>(size.x) * scale, static_cast<float>(size.y) * scale } };

        writer.pushClip(rect);
        writer.addTextureRect(sheet, state.texture, { .filter = server::rendering::TextureFilter::Nearest });
        writer.addRect(sheet, OUTSIDE);

        const types::Vector2 frame{ static_cast<float>(state.grid.frame_size.x), static_cast<float>(state.grid.frame_size.y) };
        const std::size_t taken = std::min(cells.size(), static_cast<std::size_t>(std::max(state.frame_count, 0)));
        for (std::size_t i = 0; i < taken; ++i) {
            const types::Vector2 corner{ static_cast<float>(cells[i].x), static_cast<float>(cells[i].y) };
            const server::rendering::Rect2 cell{ { origin.x + corner.x * scale, origin.y + corner.y * scale }, { frame.x * scale, frame.y * scale } };
            writer.addTextureRect(
                cell, state.texture, { .source = server::rendering::Rect2{ corner, frame }, .filter = server::rendering::TextureFilter::Nearest });

            const std::array<types::Vector2, 4> outline{ cell.position,
                                                         types::Vector2{ cell.position.x + cell.size.x, cell.position.y },
                                                         types::Vector2{ cell.position.x + cell.size.x, cell.position.y + cell.size.y },
                                                         types::Vector2{ cell.position.x, cell.position.y + cell.size.y } };
            writer.addPolyline(outline, OUTLINE, 1.0f, true);
        }
        writer.popClip();
    }

    void UISpriteSheetPreview::RegisterSystems(flecs::world *world)
    {
        world->observer<components::UISpriteSheetPreview>().event(flecs::OnRemove).each([](flecs::entity, components::UISpriteSheetPreview &comp) {
            server::rendering::RenderingServer::Instance().textureFree(comp.texture);
            comp.texture = {};
            comp.m_renderable.reset();
        });
    }

    void UISpriteSheetPreview::initialize()
    {
        UI::initialize();
        setComponent<components::UISpriteSheetPreview>({});
        getComponentMutable<components::UISpriteSheetPreview>().m_renderable = std::make_shared<SpriteSheetRenderable>();
    }

    void UISpriteSheetPreview::setSheet(const SDL_Surface &sheet)
    {
        auto &comp = getComponentMutable<components::UISpriteSheetPreview>();
        auto &server = server::rendering::RenderingServer::Instance();
        server.textureFree(comp.texture);
        comp.texture = {};
        comp.sheet_size = { sheet.w, sheet.h };
        if (!server.isInitialized() || sheet.w <= 0 || sheet.h <= 0)
            return;

        const std::size_t row = static_cast<std::size_t>(sheet.w) * 4;
        std::vector<std::byte> pixels(row * static_cast<std::size_t>(sheet.h));
        for (int y = 0; y < sheet.h; ++y)
            std::memcpy(
                pixels.data() + static_cast<std::size_t>(y) * row,
                static_cast<const std::byte *>(sheet.pixels) + static_cast<std::size_t>(y) * sheet.pitch,
                row);
        comp.texture = server.texture2dCreate({ .size = { sheet.w, sheet.h }, .debug_name = "sprite sheet preview" }, pixels);
    }

    void UISpriteSheetPreview::setGrid(const image::extension::SheetGrid &grid, int frame_count)
    {
        auto &comp = getComponentMutable<components::UISpriteSheetPreview>();
        comp.grid = grid;
        comp.frame_count = frame_count;
    }

    Clay_ElementDeclaration UISpriteSheetPreview::buildDecl()
    {
        Clay_ElementDeclaration d = UI::buildDecl();

        const auto &comp = getComponent<components::UISpriteSheetPreview>();
        auto *renderable = static_cast<SpriteSheetRenderable *>(comp.m_renderable.get());
        const auto &shown = renderable->state;
        const bool same_grid = shown.sheet_size.x == comp.sheet_size.x && shown.sheet_size.y == comp.sheet_size.y &&
            shown.grid.frame_size.x == comp.grid.frame_size.x && shown.grid.frame_size.y == comp.grid.frame_size.y &&
            shown.grid.margin.x == comp.grid.margin.x && shown.grid.margin.y == comp.grid.margin.y && shown.grid.spacing.x == comp.grid.spacing.x &&
            shown.grid.spacing.y == comp.grid.spacing.y;
        if (!same_grid)
            renderable->cells = image::extension::SheetCells(comp.sheet_size, comp.grid);
        renderable->state = comp;
        renderable->state.m_renderable.reset();

        d.custom.customData = renderable;
        return d;
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UISpriteSheetPreview);
ATMO_REGISTER_COMPONENT(atmo::core::components::UISpriteSheetPreview)
