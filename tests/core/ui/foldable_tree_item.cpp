#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <flecs.h>

#include "clay.h"
#include "core/ecs/components.hpp"
#include "core/ecs/entities/ui/ui_foldable_tree_item/ui_foldable_tree_item.hpp"
#include "core/ecs/entities/ui/ui_image/ui_image.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/ecs/world_context.hpp"
#include "impl/clay_canvas_renderer.hpp"
#include "server/rendering/canvas_commands.hpp"
#include "server/rendering/rendering_server.hpp"

using atmo::core::ecs::EntityRegistry;
using atmo::core::ecs::entities::UIFoldableTreeItem;
using atmo::core::ecs::entities::UIRect;
using atmo::server::rendering::CanvasCommandWriter;
using atmo::server::rendering::CanvasRectCommand;
using atmo::server::rendering::Rect2;

namespace
{
    namespace components = atmo::core::components;

    struct TreeWorld {
        flecs::world world;
        void *memory = nullptr;
        Clay_Context *previous = nullptr;

        TreeWorld()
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

        ~TreeWorld()
        {
            Clay_SetCurrentContext(previous);
            std::free(memory);
        }

        TreeWorld(const TreeWorld &) = delete;
        TreeWorld &operator=(const TreeWorld &) = delete;

        std::shared_ptr<UIFoldableTreeItem> makeItem()
        {
            return EntityRegistry::CreateIn<UIFoldableTreeItem>(&world, "Entity::UI::UIRect::UIFoldableTreeItem");
        }

        std::shared_ptr<UIRect> makeLeaf()
        {
            auto leaf = EntityRegistry::CreateIn<UIRect>(&world, "Entity::UI::UIRect");
            auto &layout = leaf->getComponentMutable<components::Layout>();
            layout.width.type = components::Layout::SizingAxis::SizingAxisType::FIXED;
            layout.width.size = components::Layout::SizingAxis::MinMax{ 80.0f, 80.0f };
            layout.height.type = components::Layout::SizingAxis::SizingAxisType::FIXED;
            layout.height.size = components::Layout::SizingAxis::MinMax{ 20.0f, 20.0f };
            return leaf;
        }

        std::vector<CanvasRectCommand> frame(UIFoldableTreeItem &root, float raster_scale = 1.0f)
        {
            CanvasCommandWriter writer;
            for (int i = 0; i < 2; ++i) {
                writer.clear();
                Clay_BeginLayout();
                root.internalDraw(0.0f);
                atmo::impl::ClayRenderCommands(Clay_EndLayout(), writer, raster_scale);
            }

            std::vector<CanvasRectCommand> rects;
            for (const auto &command : writer.commands())
                if (const auto *rect = std::get_if<CanvasRectCommand>(&command))
                    rects.push_back(*rect);
            return rects;
        }
    };

    Clay_BoundingBox Box(const atmo::core::ecs::entities::Entity &entity)
    {
        const Clay_ElementData data = Clay_GetElementData(entity.getComponent<components::UI>().element_id);
        REQUIRE(data.found);
        return data.boundingBox;
    }

    std::vector<Rect2> WithColor(const std::vector<CanvasRectCommand> &rects, const atmo::core::types::Color &color)
    {
        std::vector<Rect2> result;
        for (const auto &rect : rects)
            if (std::abs(rect.color[0] - color.r) < 1e-3f && std::abs(rect.color[1] - color.g) < 1e-3f && std::abs(rect.color[2] - color.b) < 1e-3f &&
                std::abs(rect.color[3] - color.a) < 1e-3f)
                result.push_back(rect.rect);
        return result;
    }

    bool ChevronVisible(UIFoldableTreeItem &item)
    {
        for (const auto &child : item.getOpenButton().getChildren())
            if (child.hasComponent<components::UIImage>())
                return child.getComponent<components::UI>().visible;
        return false;
    }
} // namespace

TEST_CASE("A foldable tree item lays its children out below its row, indented", "[ui][tree]")
{
    TreeWorld tree;
    auto root = tree.makeItem();
    auto leaf = tree.makeLeaf();
    leaf->setParent(root->getChildContainer());

    tree.frame(*root);

    const Clay_BoundingBox item = Box(*root);
    const Clay_BoundingBox row = Box(root->getRow());
    const Clay_BoundingBox children = Box(root->getChildContainer());
    const Clay_BoundingBox child = Box(*leaf);

    CHECK(row.x == item.x);
    CHECK(row.height == UIFoldableTreeItem::row_height);
    CHECK(children.y == Catch::Approx(row.y + row.height));
    CHECK(child.x == Catch::Approx(item.x + 16.0f));
    CHECK(child.y == Catch::Approx(row.y + row.height));
}

TEST_CASE("Tree guides draw a trunk under the chevron and a stub to each child", "[ui][tree]")
{
    TreeWorld tree;
    auto root = tree.makeItem();
    const atmo::core::types::Color guide(1.0f, 0.0f, 0.0f, 0.5f);
    root->getComponentMutable<components::UIFoldableTreeItem>().guide_color = guide;

    auto branch = tree.makeItem();
    branch->setParent(root->getChildContainer());
    auto nested = tree.makeLeaf();
    nested->setParent(branch->getChildContainer());
    auto empty_item = tree.makeItem();
    empty_item->setParent(root->getChildContainer());
    auto leaf = tree.makeLeaf();
    leaf->setParent(root->getChildContainer());

    const auto rects = tree.frame(*root);
    const std::vector<Rect2> lines = WithColor(rects, guide);
    REQUIRE(lines.size() == 4);

    const Clay_BoundingBox children = Box(root->getChildContainer());
    const Rect2 &trunk = lines.back();
    CHECK(trunk.position.x == Catch::Approx(children.x + 8.0f));
    CHECK(trunk.size.x == 1.0f);
    CHECK(trunk.position.y == Catch::Approx(children.y));

    const Clay_BoundingBox branch_row = Box(branch->getRow());
    const Clay_BoundingBox empty_title = Box(empty_item->getTitleButton());
    const Clay_BoundingBox leaf_box = Box(*leaf);

    CHECK(lines[0].position.x == Catch::Approx(trunk.position.x + 1.0f));
    CHECK(lines[0].position.y == Catch::Approx(std::round(branch_row.y + 12.0f - 0.5f)));
    CHECK(lines[0].position.x + lines[0].size.x == Catch::Approx(branch_row.x - 2.0f));
    CHECK(lines[1].position.x + lines[1].size.x == Catch::Approx(empty_title.x - 2.0f));
    CHECK(lines[2].position.y == Catch::Approx(std::round(leaf_box.y + 10.0f - 0.5f)));
    CHECK(trunk.position.y + trunk.size.y == Catch::Approx(lines[2].position.y + 1.0f));

    CHECK(WithColor(rects, components::UIFoldableTreeItem{}.guide_color).size() == 2);
    CHECK(ChevronVisible(*branch));
    CHECK_FALSE(ChevronVisible(*empty_item));
}

TEST_CASE("Tree guides are one physical pixel wide and snapped on HiDPI", "[ui][tree]")
{
    TreeWorld tree;
    auto root = tree.makeItem();
    auto leaf = tree.makeLeaf();
    leaf->setParent(root->getChildContainer());

    const auto lines = WithColor(tree.frame(*root, 2.0f), components::UIFoldableTreeItem{}.guide_color);
    REQUIRE(lines.size() == 2);
    for (const Rect2 &line : lines) {
        CHECK(std::min(line.size.x, line.size.y) == 1.0f);
        CHECK(std::fmod(line.position.x * 2.0f, 1.0f) == 0.0f);
        CHECK(std::fmod(line.position.y * 2.0f, 1.0f) == 0.0f);
    }
}

TEST_CASE("A folded tree item hides its children and its guides", "[ui][tree]")
{
    TreeWorld tree;
    auto root = tree.makeItem();
    auto leaf = tree.makeLeaf();
    leaf->setParent(root->getChildContainer());

    root->setOpen(false);
    const auto rects = tree.frame(*root);
    CHECK_FALSE(root->getChildContainer().getComponent<components::UI>().visible);
    CHECK(WithColor(rects, components::UIFoldableTreeItem{}.guide_color).empty());
    CHECK(ChevronVisible(*root));
    CHECK(Box(*root).height == UIFoldableTreeItem::row_height);

    root->setOpen(true);
    root->getComponentMutable<components::UIFoldableTreeItem>().show_guides = false;
    const auto unguided = tree.frame(*root);
    CHECK(root->getChildContainer().getComponent<components::UI>().visible);
    CHECK(WithColor(unguided, components::UIFoldableTreeItem{}.guide_color).empty());
}

TEST_CASE("A foldable tree item finds its parts whatever they are named", "[ui][tree]")
{
    TreeWorld tree;
    auto root = tree.makeItem();
    auto leaf = tree.makeLeaf();
    leaf->setParent(root->getChildContainer());

    const auto row = root->getRow();
    const auto container = root->getChildContainer();
    for (auto &part : root->getChildren(true)) part.rename("Renamed " + std::to_string(part.getID()));

    CHECK(root->getRow() == row);
    CHECK(root->getChildContainer() == container);
    CHECK(root->getOpenButton().getParent() == row);
    CHECK(root->getTitleButton().getParent() == row);
    CHECK(root->getTrailing().getParent() == row);

    const auto rects = tree.frame(*root);
    CHECK(ChevronVisible(*root));
    CHECK(WithColor(rects, components::UIFoldableTreeItem{}.guide_color).size() == 2);
}
