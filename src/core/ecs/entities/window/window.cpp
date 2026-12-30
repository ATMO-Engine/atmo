#include "window.hpp"

#include "core/args/arg_manager.hpp"
#include "core/ecs/components.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/ecs/world_context.hpp"
#include "core/types.hpp"
#include "meta/auto_register.hpp"
#include "project/project_manager.hpp"
#include "server/rendering/rendering_server.hpp"
#include "spdlog/spdlog.h"

namespace atmo::core::ecs::entities
{
    void Window::RegisterSystems(flecs::world *world)
    {
        const components::WorldContext *ctx = world->try_get<components::WorldContext>();
        if (ctx && ctx->is_editor_isolated)
            return;

        world->system("PollEvents").kind(flecs::PreUpdate).run([](flecs::iter &it) { server::rendering::RenderingServer::Instance().pollEvents(); });

        world->observer<components::Window>().event(flecs::OnRemove).each([](flecs::entity e, components::Window &window) {
            auto &rendering_server = server::rendering::RenderingServer::Instance();
            if (auto *ctx = e.world().try_get_mut<components::WorldContext>();
                ctx && ctx->viewport.isValid() && ctx->viewport == rendering_server.windowGetViewport(window.rid)) {
                rendering_server.canvasFree(ctx->canvas);
                ctx->canvas = {};
                ctx->viewport = {};
            }

            rendering_server.windowFree(window.rid);
            window.rid = {};

            if (window.close_callback.has_value()) {
                window.close_callback.value()();
            }
        });
    }

    static void RefreshWorldViewport(flecs::entity handle)
    {
        auto &rendering_server = server::rendering::RenderingServer::Instance();
        const auto *window = handle.try_get<components::Window>();
        auto *ctx = handle.world().try_get_mut<components::WorldContext>();
        if (!window || !ctx || !ctx->viewport.isValid() || ctx->viewport != rendering_server.windowGetViewport(window->rid))
            return;

        const types::Vector2i size = rendering_server.windowGetSize(window->rid);
        ctx->viewport_size = { static_cast<float>(size.x), static_cast<float>(size.y) };
        ctx->viewport_dpi = rendering_server.windowGetDpiScale(window->rid);
    }

    void Window::initialize()
    {
        Entity::initialize();

        setComponent<components::Window>({ "Atmo Engine", project::ProjectManager::GetSettings().window.size });
        auto &window = getComponentMutable<components::Window>();

        if (args::ArgManager::Get<bool>("--headless")) {
            window.headless = true;
            window.dpi_scale = { 1.0f, 1.0f };
            return;
        }

        auto &rendering_server = server::rendering::RenderingServer::Instance();
        window.rid = rendering_server.windowCreate({ .title = window.title, .size = window.size });
        if (!window.rid.isValid()) {
            spdlog::error("Failed to create window");
            return;
        }

        window.dpi_scale = rendering_server.windowGetDpiScale(window.rid);

        const server::rendering::ViewportRid viewport = rendering_server.windowGetViewport(window.rid);
        rendering_server.viewportSetClearColor(viewport, project::ProjectManager::GetSettings().window.background_color);
        rendering_server.viewportSetBorderColor(viewport, project::ProjectManager::GetSettings().window.letterbox_color);
        if (auto *ctx = p_handle.world().try_get_mut<components::WorldContext>(); ctx && !ctx->is_editor_isolated && !ctx->canvas.isValid()) {
            ctx->canvas = rendering_server.canvasCreate();
            ctx->viewport = viewport;
            ctx->viewport_size = { static_cast<float>(window.size.x), static_cast<float>(window.size.y) };
            ctx->viewport_dpi = window.dpi_scale;
            rendering_server.viewportSetCanvas(viewport, ctx->canvas);
        }
        rendering_server.windowSetEventCallback(window.rid, [handle = p_handle](const server::rendering::WindowEvent &event) {
            switch (event.type) {
                case server::rendering::WindowEventType::QuitRequested:
                    handle.destruct();
                    break;
                case server::rendering::WindowEventType::Resized:
                    RefreshWorldViewport(handle);
                    break;
                case server::rendering::WindowEventType::DisplayScaleChanged:
                    {
                        entities::Window entity(handle);
                        auto &component = entity.getComponentMutable<components::Window>();
                        component.dpi_scale = server::rendering::RenderingServer::Instance().windowGetDpiScale(component.rid);
                        RefreshWorldViewport(handle);
                        break;
                    }
            }
        });
    }

    bool Window::setTitle(const std::string &name)
    {
        auto window = p_handle.get_ref<components::Window>();

        if (window->headless)
            return false;

        if (!server::rendering::RenderingServer::Instance().windowSetTitle(window->rid, name))
            return false;

        window->title = name;
        return true;
    }

    void Window::setSize(const core::types::Vector2i &size)
    {
        auto window = p_handle.get_ref<components::Window>();

        if (server::rendering::RenderingServer::Instance().windowSetSize(window->rid, size))
            window->size = size;
    }

    types::Vector2 Window::getDPIScale() const noexcept
    {
        return getComponent<components::Window>().dpi_scale;
    }

    void Window::focus()
    {
        auto window = p_handle.get_ref<components::Window>();

        server::rendering::RenderingServer::Instance().windowFocus(window->rid);
    }

    bool Window::setIcon(SDL_Surface *icon)
    {
        auto window = p_handle.get_ref<components::Window>();

        if (window->headless)
            return false;

        return server::rendering::RenderingServer::Instance().windowSetIcon(window->rid, icon);
    }

    void Window::onClose(std::function<void()> callback)
    {
        auto window = p_handle.get_ref<components::Window>();
        window->close_callback = callback;
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::Window);
ATMO_REGISTER_COMPONENT(atmo::core::components::Window);
