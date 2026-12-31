#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <string>

#include "core/ecs/components.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_canvas/ui_canvas.hpp"
#include "core/ecs/entities/ui/ui_checkbox/ui_checkbox.hpp"
#include "core/ecs/entities/ui/ui_dropdown_menu/ui_dropdown_menu.hpp"
#include "core/ecs/entities/ui/ui_slider/ui_slider.hpp"
#include "core/ecs/entities/ui/ui_foldable_tree_item/ui_foldable_tree_item.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/ecs/world_context.hpp"

using atmo::core::ecs::EntityRegistry;
using atmo::core::ecs::entities::Entity;
using atmo::core::ecs::entities::UI;

namespace
{
    /// An editor world with a scene: entities are created in the scene, since Entity::destroy() needs a parent.
    struct TestWorld {
        flecs::world world;
        std::shared_ptr<Entity> scene;

        TestWorld()
        {
            atmo::core::components::register_core_components(world);
            world.set<atmo::core::components::WorldContext>({ .is_editor_isolated = true });
            EntityRegistry::RegisterSystemsForWorld(&world);
            scene = EntityRegistry::CreateIn(&world, "Entity::Scene");
        }

        std::shared_ptr<Entity> create(std::string_view type)
        {
            auto entity = EntityRegistry::CreateIn(&world, type);
            if (entity)
                entity->setParent(*scene);
            return entity;
        }
    };

    std::size_t CountChildren(const Entity &entity)
    {
        return entity.getChildren().size();
    }
} // namespace

TEST_CASE("the parts a widget creates for itself are saved as its children", "[ecs][ui]")
{
    TestWorld test;

    for (const char *type : { "Entity::UI::UIRect::UIButton::UICheckBox", "Entity::UI::UIRect::UISlider", "Entity::UI::UIRect::UIButton::UiDropdownMenu",
                              "Entity::UI::UIRect::UIFoldableTreeItem" }) {
        INFO(type);
        auto widget = test.create(type);
        REQUIRE(widget);
        REQUIRE(CountChildren(*widget) > 0);
        CHECK(widget->serialize().children.size() == CountChildren(*widget));
    }
}

TEST_CASE("a widget loaded from a save has its parts once, with their saved values", "[ecs][ui]")
{
    TestWorld test;
    using atmo::core::types::Color;
    namespace comps = atmo::core::components;

    for (const char *type : { "Entity::UI::UIRect::UIButton::UICheckBox", "Entity::UI::UIRect::UISlider", "Entity::UI::UIRect::UIButton::UiDropdownMenu",
                              "Entity::UI::UIRect::UIFoldableTreeItem" }) {
        INFO(type);
        auto saved = test.create(type);
        const std::size_t all_parts = saved->getChildren(true).size();
        // The user restyles the first part and adds a child of their own.
        auto first_part = saved->getChildren()[0];
        first_part.getComponentMutable<comps::UI>().modulate = Color::RED;
        auto added = test.create("Entity::UI::UILabel");
        added->rename("Added");
        added->setParent(*saved);

        const auto data = saved->serialize();
        saved->destroy();

        auto loaded = test.create(type);
        loaded->deserializeInWorld(data, &test.world);
        CHECK(loaded->getChildren(true).size() == all_parts + 1);
        const auto children = loaded->getChildren();
        CHECK(children[0].getComponent<comps::UI>().modulate == Color::RED);
        CHECK(children.back().name() == "Added");

        // Saving the loaded widget gives the same save again.
        CHECK(loaded->serialize().children.size() == data.children.size());
        loaded->destroy();
    }
}

TEST_CASE("a renamed part is loaded back once, with its new name", "[ecs][ui]")
{
    TestWorld test;

    auto saved = test.create("Entity::UI::UIRect::UISlider");
    saved->getChildren()[0].rename("My handle");
    const auto data = saved->serialize();
    saved->destroy();

    auto loaded = test.create("Entity::UI::UIRect::UISlider");
    loaded->deserializeInWorld(data, &test.world);
    const auto children = loaded->getChildren();
    REQUIRE(children.size() == 1);
    CHECK(children[0].name() == "My handle");
}

TEST_CASE("a deleted part is created again on load, and the items of a dropdown stay in its menu", "[ecs][ui]")
{
    TestWorld test;
    namespace entities = atmo::core::ecs::entities;

    auto saved = test.create("Entity::UI::UIRect::UIButton::UiDropdownMenu");
    entities::UiDropdownMenu saved_dropdown(saved->getHandle());
    auto item = test.create("Entity::UI::UIRect::UIButton");
    item->rename("Item");
    item->setParent(saved_dropdown.getContent());
    saved_dropdown.getLabel().destroy();
    CHECK_FALSE(saved_dropdown.hasParts());
    // Without its label, the dropdown does not touch it.
    saved_dropdown.setText("Options");

    const auto data = saved->serialize();
    REQUIRE(data.children.size() == 1);
    saved->destroy();

    auto loaded = test.create("Entity::UI::UIRect::UIButton::UiDropdownMenu");
    loaded->deserializeInWorld(data, &test.world);
    entities::UiDropdownMenu dropdown(loaded->getHandle());
    REQUIRE(dropdown.hasParts());
    CHECK(loaded->getChildren().size() == 2);
    const auto items = dropdown.getContent().getChildren();
    REQUIRE(items.size() == 1);
    CHECK(items[0].name() == "Item");
}

TEST_CASE("a checkbox without its box can still be checked", "[ecs][ui]")
{
    TestWorld test;

    auto checkbox = test.create("Entity::UI::UIRect::UIButton::UICheckBox");
    checkbox->getChildren()[0].destroy();
    atmo::core::ecs::entities::UICheckBox(checkbox->getHandle()).setChecked(true);
    CHECK(checkbox->getComponent<atmo::core::components::UICheckBox>().checked);
}

TEST_CASE("a label starts with black text", "[ecs][ui]")
{
    TestWorld test;

    auto label = test.create("Entity::UI::UILabel");
    CHECK(label->getComponent<atmo::core::components::UI>().modulate == atmo::core::types::Color::BLACK);
}

TEST_CASE("the checked state of a checkbox is saved", "[ecs][ui]")
{
    TestWorld test;

    auto saved = test.create("Entity::UI::UIRect::UIButton::UICheckBox");
    atmo::core::ecs::entities::UICheckBox(saved->getHandle()).setChecked(true);
    const auto data = saved->serialize();
    saved->destroy();

    auto loaded = test.create("Entity::UI::UIRect::UIButton::UICheckBox");
    loaded->deserializeInWorld(data, &test.world);
    CHECK(loaded->getComponent<atmo::core::components::UICheckBox>().checked);
}

TEST_CASE("a toggle button in a group keeps its own colors", "[ecs][ui]")
{
    TestWorld test;
    namespace comps = atmo::core::components;

    auto button = test.create("Entity::UI::UIRect::UIButton");
    auto &btn = button->getComponentMutable<comps::UIButton>();
    btn.toggle = true;
    btn.group = 7;
    button->getComponentMutable<comps::UIRect>().color = atmo::core::types::Color::RED;

    atmo::core::ecs::entities::UIButton(button->getHandle()).press();
    CHECK(button->getComponent<comps::UIButton>().is_pressed);
    CHECK(button->getComponent<comps::UIRect>().color == atmo::core::types::Color::RED);

    // The editor's own buttons ask for the highlight.
    button->getComponentMutable<comps::UIButton>().group_highlight = true;
    atmo::core::ecs::entities::UIButton(button->getHandle()).press();
    CHECK_FALSE(button->getComponent<comps::UIRect>().color == atmo::core::types::Color::RED);
}

TEST_CASE("a group press inside a QueueScope runs the Toggle handlers after the dispatch", "[ecs][ui]")
{
    TestWorld test;
    namespace comps = atmo::core::components;

    std::vector<std::shared_ptr<atmo::core::ecs::entities::Entity>> rows;
    for (int i = 0; i < 3; ++i) {
        auto row = test.create("Entity::UI::UIRect::UIButton");
        auto &btn = row->getComponentMutable<comps::UIButton>();
        btn.toggle = true;
        btn.group = 9;
        rows.push_back(row);
    }

    // Like the scene editor's inspector: selecting a row creates many buttons, each adding a group listener.
    int created = 0;
    rows[0]->getSignal<bool>("Toggle").connect([&](bool state) {
        if (!state)
            return;
        for (int i = 0; i < 64; ++i) {
            test.create("Entity::UI::UIRect::UIButton");
            ++created;
        }
    });

    {
        atmo::core::SignalQueue::QueueScope queue;
        atmo::core::ecs::entities::UIButton(rows[0]->getHandle()).press();
        CHECK(created == 0);
    }
    CHECK(rows[0]->getComponent<comps::UIButton>().is_pressed);
    CHECK_FALSE(rows[1]->getComponent<comps::UIButton>().is_pressed);

    atmo::core::SignalQueue::Flush();
    CHECK(created == 64);
}

TEST_CASE("a UI entity is drawn by the canvas that is its first ancestor that is not UI", "[ecs][ui]")
{
    TestWorld test;

    auto canvas = test.create("Entity::UICanvas");
    auto rect = test.create("Entity::UI::UIRect");
    auto label = test.create("Entity::UI::UILabel");
    rect->setParent(*canvas);
    label->setParent(*rect);
    CHECK(UI(label->getHandle()).getCanvas() == *canvas);

    auto sprite = test.create("Entity::Entity2d::Sprite2d");
    auto under_sprite = test.create("Entity::UI::UILabel");
    sprite->setParent(*canvas);
    under_sprite->setParent(*sprite);
    CHECK_FALSE(UI(under_sprite->getHandle()).getCanvas().isAlive());

    auto orphan = test.create("Entity::UI::UILabel");
    CHECK_FALSE(UI(orphan->getHandle()).getCanvas().isAlive());
}

TEST_CASE("a UICanvas saves its settings", "[ecs][ui]")
{
    TestWorld test;

    auto canvas = test.create("Entity::UICanvas");
    auto &comp = canvas->getComponentMutable<atmo::core::components::UICanvas>();
    comp.layer = 3;
    comp.visible = false;
    comp.match_window = true;

    const auto data = canvas->serialize();
    canvas->destroy();

    auto loaded = test.create("Entity::UICanvas");
    loaded->deserializeInWorld(data, &test.world);
    const auto &restored = loaded->getComponent<atmo::core::components::UICanvas>();
    CHECK(restored.layer == 3);
    CHECK_FALSE(restored.visible);
    CHECK(restored.match_window);
    CHECK(restored.clay_context == nullptr);
}

TEST_CASE("a slider moves its handle without changing the padding the user set", "[ecs][ui]")
{
    TestWorld test;
    namespace comps = atmo::core::components;

    auto entity = test.create("Entity::UI::UIRect::UISlider");
    atmo::core::ecs::entities::UISlider slider(entity->getHandle());
    entity->getComponentMutable<comps::Layout>().padding.left = 5;
    entity->getComponentMutable<comps::UISlider>().handle_offset = 20.0f;

    CHECK(slider.buildDecl().layout.padding.left == 25);
    CHECK(entity->getComponent<comps::Layout>().padding.left == 5);
}

TEST_CASE("a slider clamps its value when min is not below max", "[ecs][ui]")
{
    TestWorld test;

    auto entity = test.create("Entity::UI::UIRect::UISlider");
    atmo::core::ecs::entities::UISlider slider(entity->getHandle());

    slider.setType(atmo::core::components::UISlider::SliderType::Float, 2.0f, 2.0f);
    slider.setValue(5.0f, false);
    CHECK(slider.getValue() == 2.0f);

    slider.setType(atmo::core::components::UISlider::SliderType::Float, 1.0f, 0.0f);
    slider.setValue(0.5f, false);
    CHECK(slider.getValue() == 0.5f);
    slider.setValue(3.0f, false);
    CHECK(slider.getValue() == 1.0f);
}
