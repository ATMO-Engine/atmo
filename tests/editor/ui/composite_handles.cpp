#include <algorithm>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <flecs.h>

#include "clay.h"
#include "core/ecs/components.hpp"
#include "core/ecs/entities/ui/ui_checkbox/ui_checkbox.hpp"
#include "core/ecs/entities/ui/ui_dropdown_menu/ui_dropdown_menu.hpp"
#include "core/ecs/entities/ui/ui_image/ui_image.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entities/ui/ui_slider/ui_slider.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/ecs/world_context.hpp"
#include "editor/editor_entities/ui_color_picker/ui_color_picker.hpp"
#include "editor/editor_entities/ui_file_explorer/ui_dir_node/ui_dir_node.hpp"
#include "editor/editor_entities/ui_file_explorer/ui_file_node/ui_file_node.hpp"
#include "server/rendering/rendering_server.hpp"

using atmo::core::ecs::EntityRegistry;
using atmo::core::types::Color;

namespace
{
    namespace components = atmo::core::components;
    namespace entities = atmo::core::ecs::entities;

    struct UiWorld {
        flecs::world world;
        void *memory = nullptr;
        Clay_Context *previous = nullptr;

        UiWorld()
        {
            atmo::server::rendering::RenderingServer::Instance();
            world.init_builtin_components();
            components::register_core_components(world);
            world.set<components::WorldContext>({ .is_editor_isolated = true });
            EntityRegistry::RegisterSystemsForWorld(&world);

            const std::uint32_t size = Clay_MinMemorySize();
            memory = std::malloc(size);
            previous = Clay_GetCurrentContext();
            Clay_Initialize(Clay_CreateArenaWithCapacityAndMemory(size, memory), { 400.0f, 400.0f }, {});
        }

        ~UiWorld()
        {
            Clay_SetCurrentContext(previous);
            std::free(memory);
        }

        UiWorld(const UiWorld &) = delete;
        UiWorld &operator=(const UiWorld &) = delete;
    };

    void RenameDescendants(const entities::Entity &entity)
    {
        for (auto &child : entity.getChildren(true)) child.rename("Renamed " + std::to_string(child.getID()));
    }

    void ReverseChildren(const entities::Entity &entity)
    {
        std::vector<flecs::entity_t> ids;
        for (const auto &child : entity.getChildren()) ids.push_back(child.getHandle().id());
        std::ranges::reverse(ids);
        entity.getHandle().set_child_order(ids.data(), static_cast<int32_t>(ids.size()));
    }

    void CheckRow(const components::UIColorPicker::Row &row, float value)
    {
        REQUIRE(row.slider.is_alive());
        REQUIRE(row.number_input.is_alive());
        CHECK(entities::UISlider(row.slider).getValue() == Catch::Approx(value));
        CHECK(std::get<float>(row.number_input.get<components::UINumberInput>().value) == Catch::Approx(value));
    }
} // namespace

TEST_CASE("The color picker keeps its rows in sync whatever its children are named", "[ui][editor]")
{
    UiWorld ui;
    auto picker = EntityRegistry::CreateIn<entities::UIColorPicker>(&ui.world, "Entity::UI::UIRect::UIColorPicker");
    REQUIRE(picker);
    RenameDescendants(*picker);

    picker->setColor(Color(0.1f, 0.2f, 0.3f, 0.4f));

    const auto &comp = picker->getComponent<components::UIColorPicker>();
    CheckRow(comp.red, 0.1f);
    CheckRow(comp.green, 0.2f);
    CheckRow(comp.blue, 0.3f);
    CheckRow(comp.alpha, 0.4f);
}

TEST_CASE("A file node highlights its body whatever its children are named", "[ui][editor]")
{
    UiWorld ui;
    auto node = EntityRegistry::CreateIn<entities::UIFileExplorerFileNode>(&ui.world, "Entity::UI::UIRect::UIButton::UIFileExplorerFileNode");
    REQUIRE(node);
    RenameDescendants(*node);

    const flecs::entity body = node->getComponent<components::UIFileExplorerNode>().body;
    REQUIRE(body.is_alive());
    CHECK(body.get<components::UIRect>().color.a == 0.0f);

    node->setHighlight(true);
    CHECK(body.get<components::UIRect>().color.a == Catch::Approx(0.2f));

    node->setHighlight(false);
    CHECK(body.get<components::UIRect>().color.a == 0.0f);
}

TEST_CASE("A slider exposes its indicator whatever it is named", "[ui][editor]")
{
    UiWorld ui;
    auto slider = EntityRegistry::CreateIn<entities::UISlider>(&ui.world, "Entity::UI::UIRect::UISlider");
    REQUIRE(slider);
    RenameDescendants(*slider);

    REQUIRE(slider->getIndicator().isAlive());
    CHECK(slider->getIndicator().getParent() == *slider);
}

TEST_CASE("A checkbox toggles its icon whatever the order of its children", "[ui][editor]")
{
    UiWorld ui;
    auto checkbox = EntityRegistry::CreateIn<entities::UICheckBox>(&ui.world, "Entity::UI::UIRect::UIButton::UICheckBox");
    REQUIRE(checkbox);
    auto extra = EntityRegistry::CreateIn<entities::UI>(&ui.world, "Entity::UI");
    extra->setParent(*checkbox);
    ReverseChildren(*checkbox);

    const auto comp = checkbox->getComponent<components::UICheckBox>();
    REQUIRE(comp.border.is_alive());
    REQUIRE(comp.check_icon.is_alive());

    checkbox->setChecked(false);
    CHECK_FALSE(comp.check_icon.get<components::UI>().visible);
    checkbox->setChecked(true);
    CHECK(comp.check_icon.get<components::UI>().visible);

    checkbox->removeTexture();
    CHECK_FALSE(comp.border.get<components::UI>().visible);
    CHECK(extra->getComponent<components::UI>().visible);
}

TEST_CASE("A dropdown finds its label and content whatever the order of its children", "[ui][editor]")
{
    UiWorld ui;
    auto dropdown = EntityRegistry::CreateIn<entities::UiDropdownMenu>(&ui.world, "Entity::UI::UIRect::UIButton::UiDropdownMenu");
    REQUIRE(dropdown);
    const auto label = dropdown->getLabel();
    const auto content = dropdown->getContent();
    ReverseChildren(*dropdown);

    CHECK(dropdown->getLabel() == label);
    CHECK(dropdown->getContent() == content);
    CHECK(content.hasComponent<components::UIRect>());

    dropdown->setText("Menu");
    CHECK(dropdown->getLabel().getText() == "Menu");
}
