#include "ui_canvas.hpp"

#include <algorithm>
#include <functional>
#include <string_view>
#include <vector>

#include "SDL3/SDL_stdinc.h"
#include "core/ecs/entities/2d/camera_2d/camera_2d.hpp"
#include "core/ecs/entities/2d/camera_2d/canvas_view.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/world_context.hpp"
#include "core/input/input_manager.hpp"
#include "impl/clay_canvas_renderer.hpp"
#include "meta/auto_register.hpp"
#include "project/project_manager.hpp"
#include "server/rendering/rendering_server.hpp"
#include "spdlog/spdlog.h"

#define CLAY_IMPLEMENTATION
#include <clay.h>

namespace atmo::core::ecs::entities
{
    namespace
    {
        using server::rendering::Affine2d;

        constexpr int editor_ui_z_index = 1 << 20;
        const types::Vector2 no_pointer{ -1.0e6f, -1.0e6f };

        types::Vector2 s_pointer = no_pointer;

        struct CanvasFrame {
            types::Vector2 size;
            Affine2d transform = Affine2d::Identity();
            float raster_scale = 1.0f;

            [[nodiscard]] types::Vector2 toCanvas(types::Vector2 window_point) const
            {
                const types::Vector2 origin = transform.apply({ 0.0f, 0.0f });
                const float scale = transform.apply({ 1.0f, 0.0f }).x - origin.x;
                if (scale <= 0.0f)
                    return window_point;
                return { (window_point.x - origin.x) / scale, (window_point.y - origin.y) / scale };
            }
        };

        int EditorZIndex(int layer)
        {
            return layer < 0 ? -editor_ui_z_index + layer : editor_ui_z_index + layer;
        }

        CanvasFrame ComputeFrame(const components::UICanvas &canvas, const components::WorldContext &ctx, const flecs::world &world)
        {
            const auto &settings = project::ProjectManager::GetSettings().window;
            const types::Vector2 design{ static_cast<float>(settings.size.x), static_cast<float>(settings.size.y) };

            if (ctx.is_editor_isolated) {
                // Drawn on the scene canvas, in the window frame: the editor camera scales it.
                const auto *camera = world.try_get<components::WorldCameraState>();
                const float zoom = camera ? camera->zoom : 1.0f;
                return { .size = design, .raster_scale = ctx.viewport_dpi.x * zoom };
            }

            const std::optional<StretchMode> mode = ParseStretchMode(settings.stretch_mode);
            if (canvas.match_window || !mode || *mode == StretchMode::Disabled)
                return { .size = ctx.viewport_size, .raster_scale = ctx.viewport_dpi.x };

            const CanvasView view = ComputeCanvasView(*mode, design, ctx.viewport_size, ctx.viewport_dpi, CameraView{});
            CanvasFrame frame{ .size = design, .transform = view.transform };
            const float scale = view.transform.apply({ 1.0f, 0.0f }).x - view.transform.apply({ 0.0f, 0.0f }).x;
            frame.raster_scale = ctx.viewport_dpi.x * scale;
            return frame;
        }

        void InitClay(components::UICanvas &canvas, types::Vector2 size)
        {
            const std::uint32_t memory_size = Clay_MinMemorySize();
            canvas.clay_arena = Clay_CreateArenaWithCapacityAndMemory(memory_size, SDL_malloc(memory_size));
            canvas.clay_context = Clay_Initialize(canvas.clay_arena, { size.x, size.y }, { .errorHandlerFunction = [](Clay_ErrorData error) {
                                                      spdlog::error("Clay error: {}", std::string_view(error.errorText.chars, error.errorText.length));
                                                  } });
            Clay_SetMeasureTextFunction(impl::ClayMeasureText, nullptr);
        }

        void FreeCanvas(components::UICanvas &canvas)
        {
            auto &server = server::rendering::RenderingServer::Instance();
            server.canvasItemFree(canvas.item);
            if (canvas.rd_canvas.isValid()) {
                if (canvas.attached_viewport.isValid())
                    server.viewportDetachCanvas(canvas.attached_viewport, canvas.rd_canvas);
                server.canvasFree(canvas.rd_canvas);
            }
            canvas.item = {};
            canvas.rd_canvas = {};
            canvas.attached_viewport = {};

            if (canvas.clay_context && Clay_GetCurrentContext() == canvas.clay_context)
                Clay_SetCurrentContext(nullptr);
            canvas.clay_context = nullptr;
            SDL_free(canvas.clay_arena.memory);
            canvas.clay_arena = {};
        }

        void SyncRenderTarget(components::UICanvas &canvas, const components::WorldContext &ctx)
        {
            auto &server = server::rendering::RenderingServer::Instance();

            if (!canvas.item.isValid()) {
                if (ctx.is_editor_isolated) {
                    canvas.item = server.canvasItemCreate(ctx.canvas);
                } else {
                    canvas.rd_canvas = server.canvasCreate();
                    canvas.item = server.canvasItemCreate(canvas.rd_canvas);
                }
                canvas.applied_layer = canvas.layer + 1;
                canvas.applied_visible = !canvas.visible;
            }

            const bool viewport_changed = !ctx.is_editor_isolated && canvas.attached_viewport != ctx.viewport;
            if (canvas.applied_layer != canvas.layer || viewport_changed) {
                if (ctx.is_editor_isolated) {
                    server.canvasItemSetZIndex(canvas.item, EditorZIndex(canvas.layer));
                } else {
                    if (canvas.attached_viewport.isValid() && canvas.attached_viewport != ctx.viewport)
                        server.viewportDetachCanvas(canvas.attached_viewport, canvas.rd_canvas);
                    server.viewportAttachCanvas(ctx.viewport, canvas.rd_canvas, canvas.layer);
                    canvas.attached_viewport = ctx.viewport;
                }
                canvas.applied_layer = canvas.layer;
            }

            if (canvas.applied_visible != canvas.visible) {
                server.canvasItemSetVisible(canvas.item, canvas.visible);
                canvas.applied_visible = canvas.visible;
            }
        }

        bool PointerOverElement()
        {
            const Clay_ElementId root = Clay_GetElementId(CLAY_STRING("Clay__RootContainer"));
            const Clay_ElementIdArray over = Clay_GetPointerOverIds();
            for (std::int32_t i = 0; i < over.length; ++i)
                if (over.internalArray[i].id != root.id)
                    return true;
            return false;
        }

        void LayoutCanvas(flecs::entity handle, components::UICanvas &canvas, const components::WorldContext &ctx, bool &pointer_captured, float delta_time)
        {
            SyncRenderTarget(canvas, ctx);
            if (!canvas.visible)
                return;

            const CanvasFrame frame = ComputeFrame(canvas, ctx, handle.world());
            if (!canvas.clay_context)
                InitClay(canvas, frame.size);

            Clay_SetCurrentContext(canvas.clay_context);
            Clay_SetLayoutDimensions({ frame.size.x, frame.size.y });

            types::Vector2 pointer = no_pointer;
            bool pointer_down = false;
            if (!pointer_captured) {
                pointer = frame.toCanvas(InputManager::GetMousePosition());
                pointer_down = InputManager::IsJustPressed("ui_click") || InputManager::IsPressed("ui_click");
            }
            Clay_SetPointerState({ pointer.x, pointer.y }, pointer_down);
            const bool owns_pointer = !pointer_captured;
            if (owns_pointer && PointerOverElement())
                pointer_captured = true;
            s_pointer = pointer;

            if (owns_pointer) {
                const auto scroll = InputManager::GetScrollDelta("ui_scroll");
                if (scroll.first.x != 0 || scroll.first.y != 0)
                    Clay_UpdateScrollContainers(true, { scroll.first.x, scroll.first.y }, scroll.second);
            }

            Clay_BeginLayout();
            for (auto &child : UICanvas(handle).getChildren()) {
                if (!child.hasComponent<components::UI>() || !child.getComponent<components::UI>().visible)
                    continue;
                auto wrapped = EntityRegistry::Wrap(child);
                if (auto *ui = dynamic_cast<UI *>(wrapped.get()))
                    ui->internalDraw(delta_time);
            }
            const Clay_RenderCommandArray commands = Clay_EndLayout();

            server::rendering::CanvasCommandWriter writer;
            impl::ClayRenderCommands(commands, writer, frame.raster_scale);
            auto &server = server::rendering::RenderingServer::Instance();
            server.canvasItemSetTransform(canvas.item, frame.transform);
            server.canvasItemSetCommands(canvas.item, std::move(writer));
            s_pointer = no_pointer;
        }
    } // namespace

    void UICanvas::RegisterSystems(flecs::world *world)
    {
        world->observer<components::UICanvas>("UICanvas_remove").event(flecs::OnRemove).each([](flecs::entity, components::UICanvas &canvas) {
            FreeCanvas(canvas);
        });

        flecs::query<components::UICanvas> canvases = world->query<components::UICanvas>();
        world->system("UICanvas_Layout").kind(flecs::PostUpdate).run([canvases](flecs::iter &it) {
            const auto *ctx = it.world().try_get<components::WorldContext>();
            if (!ctx || !ctx->canvas.isValid() || !ctx->viewport.isValid())
                return;

            std::vector<flecs::entity> ordered;
            canvases.each([&](flecs::entity e, components::UICanvas &) { ordered.push_back(e); });
            std::ranges::stable_sort(ordered, std::greater{}, [](flecs::entity e) { return e.get<components::UICanvas>().layer; });

            Clay_Context *previous = Clay_GetCurrentContext();
            bool pointer_captured = ctx->is_editor_isolated;
            for (flecs::entity e : ordered) {
                if (auto *canvas = e.try_get_mut<components::UICanvas>())
                    LayoutCanvas(e, *canvas, *ctx, pointer_captured, it.delta_time());
            }
            if (previous)
                Clay_SetCurrentContext(previous);
        });
    }

    void UICanvas::initialize()
    {
        Entity::initialize();

        setComponent<components::UICanvas>({});
    }

    types::Vector2 UICanvas::PointerPosition()
    {
        return s_pointer;
    }

    void UICanvas::primeScrollContainers()
    {
        Clay_Context *context = getComponent<components::UICanvas>().clay_context;
        if (!context)
            return;

        Clay_Context *previous = Clay_GetCurrentContext();
        Clay_SetCurrentContext(context);
        Clay_UpdateScrollContainers(true, { 0.0f, 0.0001f }, 0.0f);
        if (previous)
            Clay_SetCurrentContext(previous);
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UICanvas);
ATMO_REGISTER_COMPONENT(atmo::core::components::UICanvas)
