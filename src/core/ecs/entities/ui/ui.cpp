#include "ui.hpp"
#include "common/math.hpp"
#include "core/ecs/entities/ui/ui_canvas/ui_canvas.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/window/window.hpp"
#include "meta/auto_register.hpp"

#include "clay.h"
#include "spdlog/spdlog.h"

namespace atmo::core::ecs::entities
{
    void UI::RegisterSystems(flecs::world *world)
    {
        world->component<components::UICustomRenderable>();
    }

    void UI::initialize()
    {
        Entity::initialize();

        setComponent<components::UI>({ .element_id = getIdForEntity() });

        setComponent<components::Layout>({});
    }

    Clay_ElementId UI::getIdForEntity()
    {
        std::string path = std::format("#{}", getID());
        Clay_String s{ false, static_cast<std::int32_t>(path.size()), path.c_str() };
        return Clay_GetElementId(s);
    }

    Clay_ElementDeclaration UI::buildDecl()
    {
        Clay_ElementDeclaration d{};
        d.id = getComponent<components::UI>().element_id;

        if (hasComponent<components::Layout>()) {
            const auto &layout = getComponentMutable<components::Layout>();
            configureSizingAxis(d.layout.sizing.width, layout.width);
            configureSizingAxis(d.layout.sizing.height, layout.height);

            if (layout.aspect_ratio.width > 0.0f && layout.aspect_ratio.height > 0.0f)
                d.aspectRatio = { .aspectRatio = layout.aspect_ratio.width / layout.aspect_ratio.height };

            d.layout.padding.left = layout.padding.left;
            d.layout.padding.right = layout.padding.right;
            d.layout.padding.bottom = layout.padding.bottom;
            d.layout.padding.top = layout.padding.top;

            if (layout.clip.horizontal || layout.clip.vertical)
                d.clip = { .horizontal = layout.clip.horizontal, .vertical = layout.clip.vertical, .childOffset = Clay_GetScrollOffset() };

            d.layout.childAlignment = {
                layout.child_alignment.horizontal == components::Layout::ChildAlignment::Start        ? CLAY_ALIGN_X_LEFT
                    : layout.child_alignment.horizontal == components::Layout::ChildAlignment::Center ? CLAY_ALIGN_X_CENTER
                                                                                                      : CLAY_ALIGN_X_RIGHT,
                layout.child_alignment.vertical == components::Layout::ChildAlignment::Start        ? CLAY_ALIGN_Y_TOP
                    : layout.child_alignment.vertical == components::Layout::ChildAlignment::Center ? CLAY_ALIGN_Y_CENTER
                                                                                                    : CLAY_ALIGN_Y_BOTTOM,
            };

            d.layout.childGap = layout.child_gap;
            d.layout.layoutDirection = layout.direction == components::Layout::Direction::Horizontal ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM;

            if (layout.floating.enabled) {
                d.floating.attachTo = CLAY_ATTACH_TO_ROOT;
                d.floating.offset.x = layout.floating.offest.x;
                d.floating.offset.y = layout.floating.offest.y;
                d.floating.pointerCaptureMode = layout.floating.passthrough_inputs ? CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH : CLAY_POINTER_CAPTURE_MODE_CAPTURE;
            }

            d.floating.zIndex = layout.z_index;
        }

        if (const auto *custom = p_handle.try_get<components::UICustomRenderable>(); custom && custom->renderable)
            d.custom.customData = custom->renderable.get();

        return d;
    }

    void UI::internalDraw(float delta_time)
    {
        std::vector<Entity> children = getChildren();
        bool has_ui_child = false;

        for (auto &entity : children)
            if (entity.hasComponent<components::UI>())
                has_ui_child = true;

        Clay__OpenElement();
        Clay__ConfigureOpenElement(buildDecl());

        draw(delta_time);

        if (has_ui_child) {
            for (auto child : children) {
                if (child.hasComponent<components::UI>())
                    if (child.getComponentMutable<components::UI>().visible == false)
                        continue;
                auto wrapped = EntityRegistry::Wrap(child);
                if (auto *ui = dynamic_cast<entities::UI *>(wrapped.get()))
                    ui->internalDraw(delta_time);
            }
        }

        Clay__CloseElement();
    }

    void UI::draw(float delta_time) {}

    void UI::configureSizingAxis(Clay_SizingAxis &sizing, const components::Layout::SizingAxis &axis)
    {
        const auto *min_max = std::get_if<components::Layout::SizingAxis::MinMax>(&axis.size);
        const auto *percent = std::get_if<float>(&axis.size);
        switch (axis.type) {
            case components::Layout::SizingAxis::SizingAxisType::FIT:
            case components::Layout::SizingAxis::SizingAxisType::GROW:
            case components::Layout::SizingAxis::SizingAxisType::FIXED:
                sizing.size.minMax.min = min_max ? min_max->min : 0.0f;
                sizing.size.minMax.max = min_max ? min_max->max : 0.0f;
                break;
            case components::Layout::SizingAxis::SizingAxisType::PERCENT:
                sizing.size.percent = common::math::Clamp(percent ? *percent : 1.0f, 0.0f, 1.0f);
                break;
        }

        switch (axis.type) {
            case components::Layout::SizingAxis::SizingAxisType::FIT:
                sizing.type = CLAY__SIZING_TYPE_FIT;
                break;
            case components::Layout::SizingAxis::SizingAxisType::GROW:
                sizing.type = CLAY__SIZING_TYPE_GROW;
                break;
            case components::Layout::SizingAxis::SizingAxisType::FIXED:
                sizing.type = CLAY__SIZING_TYPE_FIXED;
                break;
            case components::Layout::SizingAxis::SizingAxisType::PERCENT:
                sizing.type = CLAY__SIZING_TYPE_PERCENT;
                break;
        }
    }

    bool UI::isPointerOver() const
    {
        // The element ids and the pointer state are those of the Clay context of the canvas that draws this entity.
        const Entity canvas = getCanvas();
        if (!canvas.isAlive() || !hasComponent<components::UI>())
            return false;

        Clay_Context *context = canvas.getComponent<components::UICanvas>().clay_context;
        if (!context)
            return false;

        Clay_Context *previous = Clay_GetCurrentContext();
        Clay_SetCurrentContext(context);
        const bool over = Clay_PointerOver(getComponent<components::UI>().element_id);
        if (previous)
            Clay_SetCurrentContext(previous);
        return over;
    }

    std::shared_ptr<entities::Window> UI::getWindow() const
    {
        flecs::entity current = p_handle;

        while (current.is_valid()) {
            if (current.has<components::Window>()) {
                return std::make_shared<entities::Window>(current);
            }
            current = current.parent();
        }

        return nullptr;
    }

    Entity UI::getCanvas() const
    {
        flecs::entity current = p_handle.parent();

        while (current.is_valid() && current.has<components::UI>()) current = current.parent();

        if (current.is_valid() && current.has<components::UICanvas>())
            return Entity(current);
        return Entity();
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UI);
ATMO_REGISTER_COMPONENT(atmo::core::components::UI)
