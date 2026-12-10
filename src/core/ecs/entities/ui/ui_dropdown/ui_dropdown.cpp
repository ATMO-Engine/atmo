#include "ui_dropdown.hpp"
#include "clay.h"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/input/input_manager.hpp"
#include "core/types.hpp"
#include "meta/auto_register.hpp"

namespace atmo::core::ecs::entities
{
    void UiDropdown::RegisterSystems(flecs::world *world) {}

    void UiDropdown::initialize()
    {
        UIButton::initialize();

        setComponent<components::UiDropdown>({});

        auto &layout = getComponentMutable<components::Layout>();
        layout.child_alignment.horizontal = components::Layout::ChildAlignment::Start;
        layout.padding = { 8, 8, 4, 4 };

        auto &rect = getComponentMutable<components::UIRect>();
        rect.color = types::Color::WHITE;
        rect.corner_radius = { 4, 4, 4, 4 };

        auto label = EntityRegistry::Create<UILabel>("Entity::UI::UILabel");
        label->getComponentMutable<components::UI>().modulate = types::Color::BLACK;
        label->setFontSize(16);
        label->setParent(*this);

        auto content = EntityRegistry::Create<UIRect>("Entity::UI::UIRect");
        auto &content_layout = content->getComponentMutable<components::Layout>();
        auto &content_rect = content->getComponentMutable<components::UIRect>();
        content_layout.direction = components::Layout::Direction::Vertical;
        content_layout.width.type = components::Layout::SizingAxis::SizingAxisType::FIT;
        content_layout.height.type = components::Layout::SizingAxis::SizingAxisType::FIT;
        content_layout.padding = { 4, 4, 4, 4 };
        content_layout.child_gap = 2;
        content_layout.floating.enabled = true;
        content_layout.z_index = 100;
        content_rect.color = types::Color("F5F5F5");
        content_rect.color.a = 1.0f;
        content_rect.corner_radius = { 4, 4, 4, 4 };
        content->getComponentMutable<components::UI>().visible = false;
        content->setParent(*this);

        createSignal<int>("Selected");
        createSignal<>("Opened");
        createSignal<>("Closed");

        auto handle = p_handle;
        getSignal<>("Released").connect([handle]() {
            if (!handle.is_alive())
                return;
            UiDropdown dropdown(handle);
            dropdown.getComponent<components::UiDropdown>().is_open ? dropdown.close() : dropdown.open();
        });
    }

    UILabel UiDropdown::getLabel() const
    {
        return UILabel(getChildren()[0]);
    }

    UIRect UiDropdown::getContent() const
    {
        return UIRect(getChildren()[1]);
    }

    void UiDropdown::setOptions(const std::vector<std::string> &options)
    {
        for (auto &item : getContent().getChildren())
            item.destroy();

        auto &dropdown = getComponentMutable<components::UiDropdown>();
        dropdown.options = options;
        if (dropdown.selected >= static_cast<int>(options.size()))
            dropdown.selected = -1;

        for (int i = 0; i < static_cast<int>(options.size()); i++)
            addOptionItem(i, options[i]);

        refreshLabel();
    }

    const std::vector<std::string> &UiDropdown::getOptions() const
    {
        return getComponent<components::UiDropdown>().options;
    }

    void UiDropdown::setSelected(int index)
    {
        auto &dropdown = getComponentMutable<components::UiDropdown>();
        dropdown.selected = (index >= 0 && index < static_cast<int>(dropdown.options.size())) ? index : -1;
        refreshLabel();
    }

    int UiDropdown::getSelected() const
    {
        return getComponent<components::UiDropdown>().selected;
    }

    void UiDropdown::open()
    {
        auto &dropdown = getComponentMutable<components::UiDropdown>();
        if (dropdown.is_open)
            return;
        dropdown.is_open = true;
        getContent().getComponentMutable<components::UI>().visible = true;
        getSignal<>("Opened").emit();
    }

    void UiDropdown::close()
    {
        auto &dropdown = getComponentMutable<components::UiDropdown>();
        if (!dropdown.is_open)
            return;
        dropdown.is_open = false;
        getContent().getComponentMutable<components::UI>().visible = false;
        getSignal<>("Closed").emit();
    }

    void UiDropdown::addOptionItem(int index, const std::string &text)
    {
        auto item = EntityRegistry::Create<UIButton>("Entity::UI::UIRect::UIButton");
        auto &rect = item->getComponentMutable<components::UIRect>();
        rect.color = types::Color::TRANSPARENT_COL;
        rect.corner_radius = { 4, 4, 4, 4 };
        auto &layout = item->getComponentMutable<components::Layout>();
        layout.width.type = components::Layout::SizingAxis::SizingAxisType::GROW;
        layout.child_alignment.horizontal = components::Layout::ChildAlignment::Start;
        layout.padding = { 8, 8, 4, 4 };

        auto label = EntityRegistry::Create<UILabel>("Entity::UI::UILabel");
        label->getComponentMutable<components::UI>().modulate = types::Color::BLACK;
        label->setFontSize(16);
        label->setText(text);
        label->setParent(*item);

        item->setParent(getContent());

        auto setColor = [item_handle = item->getHandle()](bool active) {
            if (!item_handle.is_alive())
                return;
            auto &item_rect = UIRect(item_handle).getComponentMutable<components::UIRect>();
            item_rect.color = active ? types::Color("DBEAFE") : types::Color::TRANSPARENT_COL;
            item_rect.color.a = active ? 1.0f : 0.0f;
        };
        item->getSignal<>("MouseEntered").connect([setColor]() { setColor(true); });
        item->getSignal<>("MouseExited").connect([setColor]() { setColor(false); });

        auto handle = p_handle;
        item->getSignal<>("Released").connect([handle, index]() {
            if (!handle.is_alive())
                return;
            UiDropdown dropdown(handle);
            dropdown.setSelected(index);
            dropdown.close();
            dropdown.getSignal<int>("Selected").emit(index);
        });
    }

    void UiDropdown::refreshLabel()
    {
        const auto &dropdown = getComponent<components::UiDropdown>();
        getLabel().setText(dropdown.selected >= 0 ? dropdown.options[dropdown.selected] : "");
    }

    bool UiDropdown::isPointerOver() const
    {
        if (Clay_PointerOver(getComponent<components::UI>().element_id))
            return true;
        return Clay_PointerOver(getContent().getComponent<components::UI>().element_id);
    }

    Clay_ElementDeclaration UiDropdown::buildDecl()
    {
        Clay_ElementDeclaration d = UIButton::buildDecl();

        return d;
    }

    void UiDropdown::draw(float delta_time)
    {
        UIButton::draw(delta_time);

        if (!getComponent<components::UiDropdown>().is_open)
            return;

        if (InputManager::IsJustPressed("ui_click") && !isPointerOver()) {
            close();
            return;
        }

        Clay_ElementData data_self = Clay_GetElementData(getComponent<components::UI>().element_id);
        if (!data_self.found)
            return;

        const auto &box = data_self.boundingBox;
        auto &content_layout = getContent().getComponentMutable<components::Layout>();
        content_layout.floating.offest = { box.x, box.y + box.height };
        content_layout.width.size = components::Layout::SizingAxis::MinMax{ box.width, 0.0f };
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UiDropdown)
ATMO_REGISTER_COMPONENT(atmo::core::components::UiDropdown)
