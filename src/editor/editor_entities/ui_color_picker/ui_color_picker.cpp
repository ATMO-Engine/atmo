#include "ui_color_picker.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entities/ui/ui_slider/ui_slider.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "meta/auto_register.hpp"
#include "spdlog/spdlog.h"

namespace atmo::core::ecs::entities
{
    void UIColorPicker::RegisterSystems(flecs::world *world) {}

    components::UIColorPicker::Row UIColorPicker::setupRow(const std::string &labelText, const std::string &rowName)
    {
        auto color_panel = core::ecs::EntityRegistry::Create<UIRect>("Entity::UI::UIRect");
        auto &color_panel_rect = color_panel->getComponentMutable<core::components::UIRect>();
        color_panel_rect.corner_radius.top_left = 5.0f;
        color_panel_rect.corner_radius.top_right = 5.0f;
        color_panel_rect.corner_radius.bottom_left = 5.0f;
        color_panel_rect.corner_radius.bottom_right = 5.0f;
        color_panel_rect.color = core::types::Color("#7d7d7d");

        auto &color_panel_layout = color_panel->getComponentMutable<core::components::Layout>();
        color_panel_layout.direction = core::components::Layout::Direction::Horizontal;
        color_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        color_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        color_panel_layout.padding.left = 4;
        color_panel_layout.padding.right = 4;
        color_panel_layout.padding.top = 4;
        color_panel_layout.padding.bottom = 4;
        color_panel_layout.child_gap = 4;
        color_panel_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        color_panel->rename(rowName + "panel");
        color_panel->setParent(*this);

        auto colorName = core::ecs::EntityRegistry::Create<UILabel>("Entity::UI::UILabel");
        colorName->setText(labelText);
        colorName->setFontSize(16);
        colorName->rename(rowName + "label");
        colorName->setParent(*color_panel);

        auto slider = core::ecs::EntityRegistry::Create<UISlider>("Entity::UI::UIRect::UISlider");
        slider->setType(core::components::UISlider::SliderType::Float, 0.0f, 1.0f);
        auto &slider_layout = slider->getComponentMutable<core::components::Layout>();
        slider_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        slider_layout.width.size = 0.7f;
        slider_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        slider_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 16.0f, 16.0f };
        slider->rename(rowName + "slider");
        slider->setParent(*color_panel);

        auto numberInput = core::ecs::EntityRegistry::Create<UINumberInput>("Entity::UI::UIInput::UINumberInput");
        auto &input_rect_layout = numberInput->getComponentMutable<core::components::Layout>();
        input_rect_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        input_rect_layout.width.size = 0.1f;

        numberInput->getComponentMutable<core::components::UIInput>().input_type = atmo::core::components::UIInput::InputType::Float;
        numberInput->setNumber(1.0f);

        numberInput->rename(rowName + "input");
        numberInput->setParent(*color_panel);

        return { .slider = slider->getHandle(), .number_input = numberInput->getHandle() };
    }

    void UIColorPicker::initialize()
    {
        UIRect::initialize();

        setComponent<components::UIColorPicker>({});

        createSignal<types::Color>("ColorChanged");
        createSignal<types::Color>("Update preview");

        auto &rect = getComponentMutable<core::components::UIRect>();
        rect.color = core::types::Color("#acacac");

        auto &layout = getComponentMutable<core::components::Layout>();
        layout.direction = core::components::Layout::Direction::Vertical;
        layout.child_gap = 6;
        layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        layout.padding.left = 4;
        layout.padding.right = 4;
        layout.padding.top = 4;
        layout.padding.bottom = 4;

        auto color_preview_background = core::ecs::EntityRegistry::Create<UIRect>("Entity::UI::UIRect");
        auto &color_preview_background_layout = color_preview_background->getComponentMutable<core::components::Layout>();
        color_preview_background_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        color_preview_background_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        color_preview_background_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 20.0f, 20.0f };
        auto &color_preview_background_rect = color_preview_background->getComponentMutable<core::components::UIRect>();
        color_preview_background_rect.corner_radius.top_left = 5.0f;
        color_preview_background_rect.corner_radius.top_right = 5.0f;
        color_preview_background_rect.corner_radius.bottom_left = 5.0f;
        color_preview_background_rect.corner_radius.bottom_right = 5.0f;
        color_preview_background_rect.color = types::Color::WHITE;
        color_preview_background->setParent(*this);

        auto color_preview = core::ecs::EntityRegistry::Create<UIRect>("Entity::UI::UIRect");
        auto &color_preview_layout = color_preview->getComponentMutable<core::components::Layout>();
        color_preview_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        color_preview_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        auto &color_preview_rect = color_preview->getComponentMutable<core::components::UIRect>();
        color_preview_rect.corner_radius.top_left = 5.0f;
        color_preview_rect.corner_radius.top_right = 5.0f;
        color_preview_rect.corner_radius.bottom_left = 5.0f;
        color_preview_rect.corner_radius.bottom_right = 5.0f;
        color_preview->setParent(*color_preview_background);

        auto colorHandle = color_preview->getHandle();
        getSignal<types::Color>("Update preview").connect([colorHandle](types::Color color) {
            if (!colorHandle.is_alive()) {
                return;
            }

            UIRect colorEntity(core::ecs::EntityRegistry::GetEntityFromId(colorHandle));
            auto &color_rect = colorEntity.getComponentMutable<core::components::UIRect>();
            color_rect.color = color;
        });


        auto handle = p_handle;
        { /* Red slider */
            const auto row = setupRow("R", std::string(RowR));
            getComponentMutable<components::UIColorPicker>().red = row;

            auto sliderHandle = row.slider;
            UISlider slider(sliderHandle);

            auto numberHandle = row.number_input;
            UINumberInput numberInput(numberHandle);

            slider.getSignal<float>("FloatValueChanged").connect([handle, numberHandle](float val) {
                if (!handle.is_alive() || !numberHandle.is_alive()) {
                    return;
                }
                core::ecs::entities::UINumberInput nbInput(core::ecs::EntityRegistry::GetEntityFromId(numberHandle));
                auto &nbInput_comp = nbInput.getComponentMutable<core::components::UINumberInput>();
                nbInput_comp.value = val;

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ val, comp.current_color.g, comp.current_color.b, comp.current_color.a });
            });
            numberInput.getSignal<float>("FloatValueChanged").connect([handle, sliderHandle](float val) {
                if (!handle.is_alive() || !sliderHandle.is_alive()) {
                    return;
                }
                UISlider slider(core::ecs::EntityRegistry::GetEntityFromId(sliderHandle));
                slider.setValue(val, false);

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ val, comp.current_color.g, comp.current_color.b, comp.current_color.a });
            });

            numberInput.getSignal<float>("FloatValueChanged").emit(1.0f);
        }
        { /* Green slider */
            const auto row = setupRow("G", std::string(RowG));
            getComponentMutable<components::UIColorPicker>().green = row;

            auto sliderHandle = row.slider;
            UISlider slider(sliderHandle);

            auto numberHandle = row.number_input;
            UINumberInput numberInput(numberHandle);

            slider.getSignal<float>("FloatValueChanged").connect([handle, numberHandle](float val) {
                if (!handle.is_alive() || !numberHandle.is_alive()) {
                    return;
                }
                core::ecs::entities::UINumberInput nbInput(core::ecs::EntityRegistry::GetEntityFromId(numberHandle));
                auto &nbInput_comp = nbInput.getComponentMutable<core::components::UINumberInput>();
                nbInput_comp.value = val;

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ comp.current_color.r, val, comp.current_color.b, comp.current_color.a });
            });
            numberInput.getSignal<float>("FloatValueChanged").connect([handle, sliderHandle](float val) {
                if (!handle.is_alive() || !sliderHandle.is_alive()) {
                    return;
                }
                UISlider slider(core::ecs::EntityRegistry::GetEntityFromId(sliderHandle));
                slider.setValue(val, false);

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ comp.current_color.r, val, comp.current_color.b, comp.current_color.a });
            });

            numberInput.getSignal<float>("FloatValueChanged").emit(1.0f);
        }
        { /* Blue slider */
            const auto row = setupRow("B", std::string(RowB));
            getComponentMutable<components::UIColorPicker>().blue = row;

            auto sliderHandle = row.slider;
            UISlider slider(sliderHandle);

            auto numberHandle = row.number_input;
            UINumberInput numberInput(numberHandle);

            slider.getSignal<float>("FloatValueChanged").connect([handle, numberHandle](float val) {
                if (!handle.is_alive() || !numberHandle.is_alive()) {
                    return;
                }
                core::ecs::entities::UINumberInput nbInput(core::ecs::EntityRegistry::GetEntityFromId(numberHandle));
                auto &nbInput_comp = nbInput.getComponentMutable<core::components::UINumberInput>();
                nbInput_comp.value = val;

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ comp.current_color.r, comp.current_color.g, val, comp.current_color.a });
            });
            numberInput.getSignal<float>("FloatValueChanged").connect([handle, sliderHandle](float val) {
                if (!handle.is_alive() || !sliderHandle.is_alive()) {
                    return;
                }
                UISlider slider(core::ecs::EntityRegistry::GetEntityFromId(sliderHandle));
                slider.setValue(val, false);

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ comp.current_color.r, comp.current_color.g, val, comp.current_color.a });
            });

            numberInput.getSignal<float>("FloatValueChanged").emit(1.0f);
        }
        { /* Alpha slider */
            const auto row = setupRow("A", std::string(RowA));
            getComponentMutable<components::UIColorPicker>().alpha = row;

            auto sliderHandle = row.slider;
            UISlider slider(sliderHandle);

            auto numberHandle = row.number_input;
            UINumberInput numberInput(numberHandle);

            slider.getSignal<float>("FloatValueChanged").connect([handle, numberHandle](float val) {
                if (!handle.is_alive() || !numberHandle.is_alive()) {
                    return;
                }
                core::ecs::entities::UINumberInput nbInput(core::ecs::EntityRegistry::GetEntityFromId(numberHandle));
                auto &nbInput_comp = nbInput.getComponentMutable<core::components::UINumberInput>();
                nbInput_comp.value = val;

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ comp.current_color.r, comp.current_color.g, comp.current_color.b, val });
            });
            numberInput.getSignal<float>("FloatValueChanged").connect([handle, sliderHandle](float val) {
                if (!handle.is_alive() || !sliderHandle.is_alive()) {
                    return;
                }
                UISlider slider(core::ecs::EntityRegistry::GetEntityFromId(sliderHandle));
                slider.setValue(val, false);

                UIColorPicker colorPicker(core::ecs::EntityRegistry::GetEntityFromId(handle));
                auto &comp = colorPicker.getComponentMutable<core::components::UIColorPicker>();
                colorPicker.setColor({ comp.current_color.r, comp.current_color.g, comp.current_color.b, val });
            });

            numberInput.getSignal<float>("FloatValueChanged").emit(1.0f);
        }
    }

    void UIColorPicker::syncRow(const components::UIColorPicker::Row &row, float value)
    {
        if (!row.slider.is_alive() || !row.number_input.is_alive())
            return;

        UISlider(row.slider).setValue(value, false);
        UINumberInput(row.number_input).getComponentMutable<core::components::UINumberInput>().value = value;
    }

    void UIColorPicker::setColor(const types::Color &color)
    {
        auto &comp = getComponentMutable<components::UIColorPicker>();
        comp.current_color = color;

        syncRow(comp.red, color.r);
        syncRow(comp.green, color.g);
        syncRow(comp.blue, color.b);
        syncRow(comp.alpha, color.a);

        getSignal<types::Color>("ColorChanged").emit(comp.current_color);
    }

    types::Color UIColorPicker::getColor() const
    {
        return getComponent<components::UIColorPicker>().current_color;
    }

    Clay_ElementDeclaration UIColorPicker::buildDecl()
    {
        Clay_ElementDeclaration d = UIRect::buildDecl();
        return d;
    }

    void UIColorPicker::draw(float delta_time)
    {
        auto &comp = getComponentMutable<core::components::UIColorPicker>();
        getSignal<types::Color>("Update preview").emit(comp.current_color);
    }
} // namespace atmo::core::ecs::entities

ATMO_REGISTER_ENTITY(entities::UIColorPicker);
ATMO_REGISTER_COMPONENT(atmo::core::components::UIColorPicker)
