#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <variant>

#include "core/ecs/components.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entities/ui/ui_slider/ui_slider.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/ecs/world_context.hpp"
#include "meta/meta_registry.hpp"
#include "meta/widget_registry.hpp"

// What the scene editor's inspector needs to edit the fields of UI components: each field names a widget that is
// registered, and the integer, enum and nested fields can be read and written through their FieldInfo.

using atmo::meta::FieldInfo;
using atmo::meta::MetaRegistry;
using atmo::meta::TypeInfo;
namespace comps = atmo::core::components;

namespace
{
    const FieldInfo &Field(const TypeInfo &ti, std::string_view name)
    {
        for (const auto &f : ti.fields)
            if (name == f.name)
                return f;
        FAIL("no field " << name << " in " << ti.name);
        return ti.fields.front();
    }

    std::string_view WidgetOf(const TypeInfo &ti, std::string_view name)
    {
        const char *w = Field(ti, name).widget;
        return w ? w : "";
    }

    /// Every field of `ti`, and of the types it shows as a nested list, names a registered widget.
    void CheckAllFieldsHaveWidgets(const TypeInfo &ti)
    {
        for (const auto &f : ti.fields) {
            INFO(ti.name << "." << f.name);
            REQUIRE(f.widget != nullptr);
            CHECK(atmo::meta::WidgetRegistry::Instance().hasWidget(f.widget));
            if (f.nested_type && std::string_view(f.widget) == "struct")
                CheckAllFieldsHaveWidgets(*f.nested_type());
        }
    }
} // namespace

TEST_CASE("every field of the UI components has a widget in the inspector", "[ui][meta]")
{
    for (const char *name :
         { "UI", "Layout", "Rect", "Button", "CheckBox", "UISlider", "Text", "UIInput", "UIImage", "UICanvas", "Dropdown", "FoldableTreeItem" }) {
        INFO(name);
        const auto *ti = MetaRegistry::Instance().find(name);
        REQUIRE(ti != nullptr);
        CheckAllFieldsHaveWidgets(*ti);
    }
}

TEST_CASE("the inspector picks a widget from the type of a field", "[ui][meta]")
{
    const auto *layout = MetaRegistry::Instance().find("Layout");
    REQUIRE(layout != nullptr);
    CHECK(WidgetOf(*layout, "direction") == "enum");
    CHECK(WidgetOf(*layout, "width") == "sizing_axis");
    CHECK(WidgetOf(*layout, "padding") == "struct");
    CHECK(WidgetOf(*layout, "gap") == "int");
    CHECK(WidgetOf(*layout, "child_alignment") == "struct");

    const auto *slider = MetaRegistry::Instance().find("UISlider");
    REQUIRE(slider != nullptr);
    CHECK(WidgetOf(*slider, "type") == "enum");
    CHECK(WidgetOf(*slider, "value") == "int_or_float");

    const auto *label = MetaRegistry::Instance().find("Text");
    REQUIRE(label != nullptr);
    CHECK(WidgetOf(*label, "font_size") == "int");
    CHECK(WidgetOf(*label, "wrap_mode") == "enum");
}

TEST_CASE("an integer field of any size is written clamped to its range", "[ui][meta]")
{
    const auto *layout = MetaRegistry::Instance().find("Layout");
    REQUIRE(layout != nullptr);
    const auto &gap = Field(*layout, "gap");
    REQUIRE(gap.get_integer != nullptr);
    REQUIRE(gap.set_integer != nullptr);
    CHECK(gap.integer_min == 0);
    CHECK(gap.integer_max == 65535);

    comps::Layout data;
    gap.set_integer(&data, 12);
    CHECK(data.child_gap == 12);
    CHECK(gap.get_integer(&data) == 12);
    gap.set_integer(&data, -5);
    CHECK(data.child_gap == 0);
    gap.set_integer(&data, 100000);
    CHECK(data.child_gap == 65535);
}

TEST_CASE("an enum field has its value names and is written by number", "[ui][meta]")
{
    const auto *layout = MetaRegistry::Instance().find("Layout");
    REQUIRE(layout != nullptr);
    const auto &direction = Field(*layout, "direction");
    REQUIRE(direction.enum_count == 2);
    CHECK(std::string_view(direction.enum_names[0]) == "Horizontal");
    CHECK(std::string_view(direction.enum_names[1]) == "Vertical");

    comps::Layout data;
    direction.set_integer(&data, 1);
    CHECK(data.direction == comps::Layout::Direction::Vertical);
    CHECK(direction.get_integer(&data) == 1);
}

TEST_CASE("a nested field gives the fields of its type, at its own offset", "[ui][meta]")
{
    const auto *layout = MetaRegistry::Instance().find("Layout");
    REQUIRE(layout != nullptr);
    const auto &padding = Field(*layout, "padding");
    REQUIRE(padding.nested_type != nullptr);
    const auto &left = Field(*padding.nested_type(), "left");

    comps::Layout data;
    left.set_integer(reinterpret_cast<char *>(&data) + padding.offset, 7);
    CHECK(data.padding.left == 7);
}

TEST_CASE("the Layout fields added to the inspector are saved", "[ui][meta]")
{
    const auto *layout = MetaRegistry::Instance().find("Layout");
    REQUIRE(layout != nullptr);

    comps::Layout saved;
    saved.direction = comps::Layout::Direction::Vertical;
    saved.child_alignment.horizontal = comps::Layout::ChildAlignment::Center;
    saved.clip.vertical = true;
    saved.aspect_ratio = { 16.0f, 9.0f };
    saved.z_index = 4;
    const std::string json = layout->to_json(&saved).dump().value();

    comps::Layout loaded;
    REQUIRE(layout->from_json(&loaded, json));
    CHECK(loaded.direction == comps::Layout::Direction::Vertical);
    CHECK(loaded.child_alignment.horizontal == comps::Layout::ChildAlignment::Center);
    CHECK(loaded.clip.vertical);
    CHECK(loaded.aspect_ratio.width == 16.0f);
    CHECK(loaded.z_index == 4);

    // A save made before these fields existed still loads, with their defaults.
    comps::Layout old;
    REQUIRE(layout->from_json(&old, R"({"gap":3})"));
    CHECK(old.child_gap == 3);
    CHECK(old.direction == comps::Layout::Direction::Horizontal);
}

TEST_CASE("a size whose variant does not match its sizing type is drawn without throwing", "[ui][meta]")
{
    flecs::world world;
    comps::register_core_components(world);
    world.set<comps::WorldContext>({ .is_editor_isolated = true });
    atmo::core::ecs::EntityRegistry::RegisterSystemsForWorld(&world);
    auto scene = atmo::core::ecs::EntityRegistry::CreateIn(&world, "Entity::Scene");
    auto rect = atmo::core::ecs::EntityRegistry::CreateIn(&world, "Entity::UI::UIRect");
    rect->setParent(*scene);

    auto &layout = rect->getComponentMutable<comps::Layout>();
    layout.width.type = comps::Layout::SizingAxis::SizingAxisType::PERCENT;
    layout.width.size = comps::Layout::SizingAxis::MinMax{ 10.0f, 20.0f };
    layout.height.type = comps::Layout::SizingAxis::SizingAxisType::FIXED;
    layout.height.size = 0.5f;

    atmo::core::ecs::entities::UIRect ui(rect->getHandle());
    Clay_ElementDeclaration decl{};
    REQUIRE_NOTHROW(decl = ui.buildDecl());
    CHECK(decl.layout.sizing.width.size.percent == 1.0f);
    CHECK(decl.layout.sizing.height.size.minMax.max == 0.0f);
}
