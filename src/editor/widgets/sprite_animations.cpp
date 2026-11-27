#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/ecs/entities/2d/sprite_2d/sprite_2d.hpp"
#include "core/ecs/entities/entity.hpp"
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_foldable_tree_item/ui_foldable_tree_item.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/types.hpp"
#include "editor/animation_utils.hpp"
#include "meta/meta.hpp"

namespace atmo::editor
{
    struct SpriteAnimationsList {
        std::vector<std::string> names;
    };
} // namespace atmo::editor

template <> struct atmo::meta::ComponentMeta<atmo::editor::SpriteAnimationsList> {
    static constexpr const char *name = "SpriteAnimationsList";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(atmo::meta::field<&atmo::editor::SpriteAnimationsList::names>("names").skipFlecs());
};

namespace
{
    using atmo::core::components::SpriteAnimations;
    using atmo::core::components::SpriteAnimationSettings;
    using atmo::core::ecs::EntityRegistry;
    using atmo::core::ecs::entities::Entity;
    using atmo::core::ecs::entities::UI;
    using atmo::core::ecs::entities::UIButton;
    using atmo::core::ecs::entities::UIFoldableTreeItem;
    using atmo::core::ecs::entities::UILabel;
    using atmo::core::ecs::entities::UINumberInput;
    using atmo::core::resource::SpriteAnimation;
    using SizingAxisType = atmo::core::components::Layout::SizingAxis::SizingAxisType;

    // Places of the widgets in a row
    constexpr std::size_t EDITOR = 1;
    constexpr std::size_t RESET = 2;

    const std::vector<SpriteAnimation> &animationsOf(const void *value)
    {
        static const std::vector<SpriteAnimation> none;
        const auto &frames = static_cast<const atmo::core::components::Sprite2d *>(value)->m_frames;
        return frames ? frames->animations() : none;
    }

    std::vector<std::string> namesOf(const void *value)
    {
        std::vector<std::string> names;
        for (const auto &animation : animationsOf(value)) names.push_back(animation.name);
        return names;
    }

    void changeSettings(
        void *value, const atmo::meta::FieldInfo &field, const std::string &name,
        const std::function<void(const SpriteAnimation &, SpriteAnimationSettings &)> &change)
    {
        const auto &animations = animationsOf(value);
        const auto it = std::ranges::find(animations, name, &SpriteAnimation::name);
        if (it == animations.end())
            return;

        SpriteAnimations all;
        field.get(value, &all);
        SpriteAnimationSettings settings = all.get(name);
        change(*it, settings);
        all.set(*it, settings);
        field.set(value, &all);
    }

    std::shared_ptr<UILabel> makeLabel(const std::string &text, Entity parent)
    {
        auto label = EntityRegistry::Create<UILabel>("Entity::UI::UILabel");
        label->setText(text);
        label->setFontSize(12);
        label->getComponentMutable<atmo::core::components::UI>().modulate = atmo::core::types::Color::BLACK;
        label->setParent(parent);
        return label;
    }

    std::shared_ptr<UIButton> makeButton(const std::string &text, Entity parent)
    {
        auto button = EntityRegistry::Create<UIButton>("Entity::UI::UIRect::UIButton");
        auto &layout = button->getComponentMutable<atmo::core::components::Layout>();
        layout.width.type = SizingAxisType::FIT;
        layout.height.type = SizingAxisType::FIT;
        layout.padding.left = 12;
        layout.padding.right = 12;
        button->getComponentMutable<atmo::core::components::UIRect>().color = atmo::core::types::Color::TRANSPARENT_COL;
        makeLabel(text, *button);
        button->setParent(parent);
        return button;
    }

    std::shared_ptr<UI> makeRow(const std::string &text, Entity parent)
    {
        auto row = EntityRegistry::Create<UI>("Entity::UI");
        auto &layout = row->getComponentMutable<atmo::core::components::Layout>();
        layout.direction = atmo::core::components::Layout::Direction::Horizontal;
        layout.width.type = SizingAxisType::GROW;
        layout.child_gap = 8;
        layout.child_alignment.vertical = atmo::core::components::Layout::ChildAlignment::Center;
        makeLabel(text, *row);
        row->setParent(parent);
        return row;
    }

    void makeAnimation(Entity list, void *value, const atmo::meta::FieldInfo &field, const std::string &name)
    {
        auto item = EntityRegistry::Create<UIFoldableTreeItem>("Entity::UI::UIRect::UIFoldableTreeItem");
        auto &layout = item->getComponentMutable<atmo::core::components::Layout>();
        layout.direction = atmo::core::components::Layout::Direction::Vertical;
        layout.width.type = SizingAxisType::GROW;
        layout.height.type = SizingAxisType::FIT;
        item->getComponentMutable<atmo::core::components::UIRect>().color = atmo::core::types::Color::TRANSPARENT_COL;
        item->getComponentMutable<atmo::core::components::UIFoldableTreeItem>().open = false;

        auto title = item->getTitleButton();
        title.getComponentMutable<atmo::core::components::UIRect>().color = atmo::core::types::Color::TRANSPARENT_COL;
        makeLabel(name, title);
        item->setParent(list);

        auto fps_row = makeRow("FPS", item->getChildContainer());
        auto fps = EntityRegistry::Create<UINumberInput>("Entity::UI::UIInput::UINumberInput");
        fps->getComponentMutable<atmo::core::components::UIInput>().input_type = atmo::core::components::UIInput::InputType::Float;
        fps->setParent(*fps_row);
        fps->getSignal<float>("FloatValueChanged").connect([value, field, name](float val) {
            changeSettings(value, field, name, [val](const SpriteAnimation &, SpriteAnimationSettings &settings) {
                settings.fps = std::clamp(val, atmo::editor::MIN_FPS, atmo::editor::MAX_FPS);
            });
        });
        makeButton("Reset", *fps_row)->getSignal<>("Pressed").connect([value, field, name]() {
            changeSettings(value, field, name, [](const SpriteAnimation &, SpriteAnimationSettings &settings) { settings.fps.reset(); });
        });

        auto loop_row = makeRow("Loop", item->getChildContainer());
        makeButton("", *loop_row)->getSignal<>("Pressed").connect([value, field, name]() {
            changeSettings(value, field, name, [](const SpriteAnimation &animation, SpriteAnimationSettings &settings) {
                settings.loop = atmo::editor::NextLoopMode(settings.loop.value_or(animation.loop));
            });
        });
        makeButton("Reset", *loop_row)->getSignal<>("Pressed").connect([value, field, name]() {
            changeSettings(value, field, name, [](const SpriteAnimation &, SpriteAnimationSettings &settings) { settings.loop.reset(); });
        });
    }

    void refreshAnimation(UIFoldableTreeItem item, const SpriteAnimation &animation, const SpriteAnimations &all)
    {
        const SpriteAnimationSettings settings = all.get(animation.name);
        const auto rows = item.getChildContainer().getChildren();

        auto fps = rows[0].getChildren();
        fps[EDITOR].getComponentMutable<atmo::core::components::UINumberInput>().value = all.fps(animation);
        fps[RESET].getComponentMutable<atmo::core::components::UI>().visible = settings.fps.has_value();

        auto loop = rows[1].getChildren();
        UILabel(loop[EDITOR].getChildren()[0].getHandle()).setText(atmo::editor::LoopModeName(all.loop(animation)));
        loop[RESET].getComponentMutable<atmo::core::components::UI>().visible = settings.loop.has_value();
    }
} // namespace

void updateSpriteAnimationsWidget(atmo::core::ecs::entities::Entity widget, void *value, const atmo::meta::FieldInfo &field)
{
    auto names = namesOf(value);
    if (widget.getComponent<atmo::editor::SpriteAnimationsList>().names != names) {
        for (auto &child : widget.getChildren()) child.destroy();
        for (const auto &name : names) makeAnimation(widget, value, field, name);
        widget.setComponent<atmo::editor::SpriteAnimationsList>({ std::move(names) });
    }

    SpriteAnimations all;
    field.get(value, &all);
    const auto items = widget.getChildren();
    const auto &animations = animationsOf(value);
    for (std::size_t i = 0; i < items.size() && i < animations.size(); ++i) refreshAnimation(UIFoldableTreeItem(items[i].getHandle()), animations[i], all);
}

std::optional<atmo::core::ecs::entities::Entity>
createSpriteAnimationsWidget(atmo::core::ecs::entities::Entity parent, void *value, const atmo::meta::FieldInfo &field)
{
    auto list = EntityRegistry::Create<UI>("Entity::UI");
    auto &layout = list->getComponentMutable<atmo::core::components::Layout>();
    layout.direction = atmo::core::components::Layout::Direction::Vertical;
    layout.width.type = SizingAxisType::GROW;
    layout.child_gap = 4;
    list->setComponent<atmo::editor::SpriteAnimationsList>({});

    if (value)
        updateSpriteAnimationsWidget(*list, value, field);
    return *list;
}

ATMO_REGISTER_WIDGET("sprite_animations", createSpriteAnimationsWidget, {}, updateSpriteAnimationsWidget);
ATMO_REGISTER_COMPONENT(atmo::editor::SpriteAnimationsList)
