#include "texture_editor.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include "core/ecs/entities/ui/ui.hpp"
#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_checkbox/ui_checkbox.hpp"
#include "core/ecs/entities/ui/ui_image/ui_image.hpp"
#include "core/ecs/entities/ui/ui_input/ui_number_input/ui_number_input.hpp"
#include "core/ecs/entities/ui/ui_input/ui_text_input/ui_text_input.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_layout.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"
#include "core/ecs/entities/ui/ui_slider/ui_slider.hpp"
#include "core/event/event_registry.hpp"
#include "core/event/events/progress_tick_event/progress_tick_event.hpp"
#include "core/input/input_manager.hpp"
#include "core/resource/atx/sprite_sheet.hpp"
#include "core/types.hpp"
#include "editor/animation_utils.hpp"
#include "editor/editor_entities/ui_color_picker/ui_color_picker.hpp"
#include "editor/editor_entities/ui_drawing_canvas/ui_drawing_canvas.hpp"
#include "editor/editor_entities/ui_file_explorer/ui_file_explorer.hpp"
#include "editor/editor_entities/ui_grid/ui_grid.hpp"
#include "editor/editor_entities/ui_popup/ui_popup.hpp"
#include "editor/editor_entities/ui_sprite_sheet_preview/ui_sprite_sheet_preview.hpp"
#include "editor/editor_registry.hpp"
#include "editor/file_dialog.hpp"
#include "project/file_system.hpp"
#include "project/project_manager.hpp"

namespace atmo::editor
{
    namespace
    {
        /**
         * @return What happens to the frames when frames of another size are added, empty if nothing changes
         */
        std::string PaddingNotice(core::types::Vector2i current, core::types::Vector2i added)
        {
            const core::types::Vector2i size{ std::max(current.x, added.x), std::max(current.y, added.y) };
            if (current.x == added.x && current.y == added.y)
                return "";
            return std::format("Frames become {}x{} px: smaller frames are padded around their center", size.x, size.y);
        }

        /**
         * @brief Settings of the import window, shared by its widgets
         */
        struct SheetImport {
            std::shared_ptr<SDL_Surface> sheet;
            image::extension::SheetGrid grid;
            int frame_count = 0;
            /// Frame size of the open image, when the frames are added to it
            std::optional<core::types::Vector2i> append_to;
            flecs::entity preview;
            flecs::entity count_input;
            flecs::entity found_label;
            flecs::entity notice_label;

            /**
             * @brief Shows the frames the grid finds
             *
             * @param take_all Takes every frame found, else keeps the frame count within them
             */
            void refresh(bool take_all)
            {
                const auto cells = image::extension::SheetCells({ sheet->w, sheet->h }, grid);
                const int found = static_cast<int>(cells.size());
                const int most = std::min(found, static_cast<int>(image::extension::MAX_FRAME_COUNT));
                frame_count = take_all ? most : std::clamp(frame_count, std::min(1, most), most);

                if (count_input.is_alive())
                    core::ecs::entities::UINumberInput(count_input).setNumber(frame_count);
                if (preview.is_alive())
                    core::ecs::entities::UISpriteSheetPreview(preview).setGrid(grid, frame_count);
                if (append_to && notice_label.is_alive())
                    core::ecs::entities::UILabel(notice_label).setText(PaddingNotice(*append_to, grid.frame_size));
                if (!found_label.is_alive())
                    return;

                std::string text = found == 0 ? "No frame fits in the sheet" : std::format("{} frames found", found);
                if (found > most)
                    text += std::format(", only the first {} can be taken", most);
                core::ecs::entities::UILabel(found_label).setText(text);
            }
        };

        std::shared_ptr<core::ecs::entities::UILabel> CreateText(const std::string &text, core::ecs::entities::Entity &parent)
        {
            auto label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            label->setText(text);
            label->setFontSize(12);
            label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            label->setParent(parent);
            return label;
        }

        /**
         * @return The button and its label
         */
        std::pair<std::shared_ptr<core::ecs::entities::UIButton>, std::shared_ptr<core::ecs::entities::UILabel>>
        CreateTextButton(const std::string &text, core::ecs::entities::Entity &parent)
        {
            auto button = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto &layout = button->getComponentMutable<core::components::Layout>();
            button->getComponentMutable<core::components::UIRect>().color = core::types::Color::TRANSPARENT_COL;
            layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            layout.padding.left = 12;
            layout.padding.right = 12;
            auto label = CreateText(text, *button);
            button->setParent(parent);
            return { button, label };
        }
    } // namespace

    TextureEditor::~TextureEditor()
    {
        if (m_tick_callback != 0)
            core::event::EventRegistry::RemoveCallBack<core::event::events::ProgressTickEvent>(m_tick_callback);
    }

    void TextureEditor::init(atmo::core::ecs::entities::UI &container)
    {
        m_root_handle = container.getHandle();

        flecs::entity root = container.getHandle().world().lookup("_Root");
        core::types::Vector2 dpi_scale{ 1.0f, 1.0f };
        if (root.is_valid() && root.has<core::components::Window>())
            dpi_scale = root.get<core::components::Window>().dpi_scale;
        m_scene_ctx = std::make_unique<EditorSceneContext>();
        m_scene_ctx->init(dpi_scale);

        if (m_scene_ctx && m_scene_ctx->isReady()) {
            auto viewport_image = core::ecs::EntityRegistry::Create<core::ecs::entities::UIImage>("Entity::UI::UIImage");
            auto &viewport_img_comp = viewport_image->getComponentMutable<core::components::UIImage>();
            auto &viewport_image_layout = viewport_image->getComponentMutable<core::components::Layout>();

            viewport_img_comp.raw_texture = m_scene_ctx->getViewportTexture();
            viewport_image_layout.floating.enabled = true;
            viewport_image_layout.z_index = -1;
            viewport_image_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            viewport_image_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            viewport_image->setParent(container);
            m_viewport_image = viewport_image->getHandle();
        } else {
            spdlog::error("Couldn't create scene viewport");
        }

        m_tick_callback = core::event::EventRegistry::SetCallBack<core::event::events::ProgressTickEvent>(
            [this, ctx = m_scene_ctx.get(), handle = root, vp_img = m_viewport_image](core::event::events::ProgressTickEvent *evt) {
                if (handle.is_valid() && handle.has<core::components::Window>()) {
                    ctx->setDpiScale(handle.get<core::components::Window>().dpi_scale);

                    if (vp_img.is_valid() && vp_img.has<core::components::UIImage>()) {
                        const auto &img = vp_img.get<core::components::UIImage>();
                        const int w = static_cast<int>(img.rendered_size.x);
                        const int h = static_cast<int>(img.rendered_size.y);
                        if (w > 0 && h > 0)
                            ctx->resize(w, h);
                    }

                    ctx->tick(evt->delta_time);
                }

                auto [scroll, scroll_dt] = core::InputManager::GetScrollDelta("ui_scroll");
                if (scroll.x != 0.0f || scroll.y != 0.0f) {
#if defined(__APPLE__)
                    const bool ctrl_held = SDL_GetModState() & SDL_KMOD_GUI;
#else
                    const bool ctrl_held = SDL_GetModState() & SDL_KMOD_CTRL;
#endif
                    if (ctrl_held) {
                        const float factor = std::pow(1.12f, scroll.y);
                        ctx->zoom(factor, { ctx->getWidth() * 0.5f, ctx->getHeight() * 0.5f });
                    } else {
                        ctx->pan({ -scroll.x * 5.0f, scroll.y * 5.0f });
                    }
                }

                float pinch = core::InputManager::GetPinchScale("ui_pinch");
                if (pinch != 0.0f)
                    ctx->zoom(pinch, { ctx->getWidth() * 0.5f, ctx->getHeight() * 0.5f });

                for (auto &fn : m_inspector_update_fns) fn();

                tickAnimation(evt->delta_time);
            });

        auto texture_editor_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &texture_editor_container_layout = texture_editor_container->getComponentMutable<core::components::Layout>();

        texture_editor_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        texture_editor_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        texture_editor_container_layout.z_index = 0;
        texture_editor_container_layout.padding = { 16, 16, 8, 16 };
        texture_editor_container_layout.child_gap = 8;
        texture_editor_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Start;
        texture_editor_container->setParent(container);

        auto option_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &option_panel_rect = option_panel->getComponentMutable<core::components::UIRect>();
        auto &option_panel_layout = option_panel->getComponentMutable<core::components::Layout>();

        option_panel_rect.color = core::types::Color::WHITE;
        option_panel_layout.direction = core::components::Layout::Direction::Vertical;
        option_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        option_panel_layout.width.size = 0.2f;
        option_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        option_panel_layout.child_gap = 16;
        option_panel->setParent(*texture_editor_container);

        auto texture_editor_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &texture_editor_panel_rect = texture_editor_panel->getComponentMutable<core::components::UIRect>();
        auto &texture_editor_panel_layout = texture_editor_panel->getComponentMutable<core::components::Layout>();

        texture_editor_panel_rect.corner_radius.top_left = 4.0f;
        texture_editor_panel_rect.corner_radius.top_right = 4.0f;
        texture_editor_panel_rect.corner_radius.bottom_left = 4.0f;
        texture_editor_panel_rect.corner_radius.bottom_right = 4.0f;
        texture_editor_panel_rect.color = core::types::Color::TRANSPARENT_COL;
        texture_editor_panel_layout.direction = core::components::Layout::Direction::Vertical;
        texture_editor_panel_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        texture_editor_panel_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        texture_editor_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        texture_editor_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        texture_editor_panel_layout.height.size = 0.45f;
        texture_editor_panel_layout.padding.left = 16;
        texture_editor_panel_layout.padding.right = 16;
        texture_editor_panel_layout.padding.top = 16;
        texture_editor_panel_layout.padding.bottom = 16;
        texture_editor_panel_layout.child_gap = 16;
        texture_editor_panel->setParent(*option_panel);

        auto size_comp_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &size_comp_panel_rect = size_comp_panel->getComponentMutable<core::components::UIRect>();
        auto &size_comp_panel_layout = size_comp_panel->getComponentMutable<core::components::Layout>();

        size_comp_panel_rect.corner_radius.top_left = 5.0f;
        size_comp_panel_rect.corner_radius.top_right = 5.0f;
        size_comp_panel_rect.corner_radius.bottom_left = 5.0f;
        size_comp_panel_rect.corner_radius.bottom_right = 5.0f;
        size_comp_panel_rect.color = core::types::Color::TRANSPARENT_COL;
        size_comp_panel_layout.direction = core::components::Layout::Direction::Horizontal;
        size_comp_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        size_comp_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        size_comp_panel_layout.padding.left = 16;
        size_comp_panel_layout.padding.right = 16;
        size_comp_panel_layout.padding.top = 16;
        size_comp_panel_layout.padding.bottom = 16;
        size_comp_panel_layout.child_gap = 8;
        size_comp_panel->setParent(*texture_editor_panel);

        auto sizeLabel = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        sizeLabel->setText("Size");
        sizeLabel->setFontSize(12);
        sizeLabel->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        sizeLabel->setParent(*size_comp_panel);

        auto sizeSlider = core::ecs::EntityRegistry::Create<core::ecs::entities::UISlider>("Entity::UI::UIRect::UISlider");
        sizeSlider->setType(core::components::UISlider::SliderType::Int, 1, 10);
        sizeSlider->setParent(*size_comp_panel);

        auto sizeNumberInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
        auto &size_input_entity_comp = sizeNumberInput->getComponentMutable<core::components::UIInput>();
        size_input_entity_comp.input_type = atmo::core::components::UIInput::InputType::Int;
        sizeNumberInput->setParent(*size_comp_panel);

        auto width_comp_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &width_comp_panel_rect = width_comp_panel->getComponentMutable<core::components::UIRect>();
        auto &width_comp_panel_layout = width_comp_panel->getComponentMutable<core::components::Layout>();

        width_comp_panel_rect.corner_radius.top_left = 5.0f;
        width_comp_panel_rect.corner_radius.top_right = 5.0f;
        width_comp_panel_rect.corner_radius.bottom_left = 5.0f;
        width_comp_panel_rect.corner_radius.bottom_right = 5.0f;
        width_comp_panel_rect.color = core::types::Color::TRANSPARENT_COL;
        width_comp_panel_layout.direction = core::components::Layout::Direction::Horizontal;
        width_comp_panel_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        width_comp_panel_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        width_comp_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        width_comp_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        width_comp_panel_layout.padding.left = 16;
        width_comp_panel_layout.padding.right = 16;
        width_comp_panel_layout.padding.top = 16;
        width_comp_panel_layout.padding.bottom = 16;
        width_comp_panel_layout.child_gap = 8;
        width_comp_panel->setParent(*texture_editor_panel);

        auto widthLabel = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        widthLabel->setText("Width");
        widthLabel->setFontSize(12);
        widthLabel->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        widthLabel->setParent(*width_comp_panel);

        auto widthNumberInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
        auto &width_input_entity_comp = widthNumberInput->getComponentMutable<core::components::UIInput>();
        width_input_entity_comp.input_type = atmo::core::components::UIInput::InputType::Int;
        widthNumberInput->setParent(*width_comp_panel);

        auto height_comp_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &height_comp_panel_rect = height_comp_panel->getComponentMutable<core::components::UIRect>();
        auto &height_comp_panel_layout = height_comp_panel->getComponentMutable<core::components::Layout>();

        height_comp_panel_rect.corner_radius.top_left = 5.0f;
        height_comp_panel_rect.corner_radius.top_right = 5.0f;
        height_comp_panel_rect.corner_radius.bottom_left = 5.0f;
        height_comp_panel_rect.corner_radius.bottom_right = 5.0f;
        height_comp_panel_rect.color = core::types::Color::TRANSPARENT_COL;
        height_comp_panel_layout.direction = core::components::Layout::Direction::Horizontal;
        height_comp_panel_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        height_comp_panel_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        height_comp_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        height_comp_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        height_comp_panel_layout.padding.left = 16;
        height_comp_panel_layout.padding.right = 16;
        height_comp_panel_layout.padding.top = 16;
        height_comp_panel_layout.padding.bottom = 16;
        height_comp_panel_layout.child_gap = 8;
        height_comp_panel->setParent(*texture_editor_panel);

        auto heightLabel = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        heightLabel->setText("Height");
        heightLabel->setFontSize(12);
        heightLabel->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        heightLabel->setParent(*height_comp_panel);

        auto heightNumberInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
        auto &height_input_entity_comp = heightNumberInput->getComponentMutable<core::components::UIInput>();
        height_input_entity_comp.input_type = atmo::core::components::UIInput::InputType::Int;
        heightNumberInput->setParent(*height_comp_panel);


        auto saveBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto saveBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &saveBtn_rect = saveBtn->getComponentMutable<core::components::UIRect>();
        auto &saveBtn_layout = saveBtn->getComponentMutable<core::components::Layout>();

        saveBtn_label->setText("Save");
        saveBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        saveBtn_label->setFontSize(12);
        saveBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        saveBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        saveBtn_layout.width.size = 0.35f;
        saveBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        saveBtn_layout.height.size = 0.10f;
        saveBtn_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        saveBtn_layout.padding.left = 12;
        saveBtn_label->setParent(*saveBtn);
        saveBtn->setParent(*texture_editor_panel);

        auto importExportContainer = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &importExportContainer_layout = importExportContainer->getComponentMutable<core::components::Layout>();

        importExportContainer->getComponentMutable<core::components::UIRect>().color.a = 0;
        importExportContainer_layout.direction = core::components::Layout::Direction::Horizontal;
        importExportContainer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        importExportContainer_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        importExportContainer_layout.height.size = 0.10f;
        importExportContainer_layout.child_gap = 16;
        importExportContainer_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        importExportContainer->setParent(*texture_editor_panel);

        auto importBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto importBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &importBtn_rect = importBtn->getComponentMutable<core::components::UIRect>();
        auto &importBtn_layout = importBtn->getComponentMutable<core::components::Layout>();

        importBtn_label->setText("Import");
        importBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        importBtn_label->setFontSize(12);
        importBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        importBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        importBtn_layout.width.size = 0.35f;
        importBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        importBtn_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        importBtn_layout.padding.left = 12;
        importBtn_label->setParent(*importBtn);
        importBtn->setParent(*importExportContainer);

        auto exportBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto exportBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &exportBtn_rect = exportBtn->getComponentMutable<core::components::UIRect>();
        auto &exportBtn_layout = exportBtn->getComponentMutable<core::components::Layout>();

        exportBtn_label->setText("Export");
        exportBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        exportBtn_label->setFontSize(12);
        exportBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        exportBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        exportBtn_layout.width.size = 0.35f;
        exportBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        exportBtn_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        exportBtn_layout.padding.left = 12;
        exportBtn_label->setParent(*exportBtn);
        exportBtn->setParent(*importExportContainer);

        auto previewBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto previewBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &previewBtn_rect = previewBtn->getComponentMutable<core::components::UIRect>();
        auto &previewBtn_layout = previewBtn->getComponentMutable<core::components::Layout>();

        previewBtn_label->setText("Preview");
        previewBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        previewBtn_label->setFontSize(12);
        previewBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        previewBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        previewBtn_layout.width.size = 0.35f;
        previewBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        previewBtn_layout.height.size = 0.10f;
        previewBtn_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        previewBtn_layout.padding.left = 12;
        previewBtn_label->setParent(*previewBtn);
        previewBtn->setParent(*texture_editor_panel);

        auto pencilContainer = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &btnContainer_rect = pencilContainer->getComponentMutable<core::components::UIRect>();
        auto &pencilContainer_layout = pencilContainer->getComponentMutable<core::components::Layout>();

        btnContainer_rect.color.a = 0;
        pencilContainer_layout.direction = core::components::Layout::Direction::Horizontal;
        pencilContainer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        pencilContainer_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        pencilContainer_layout.height.size = 0.05f;
        pencilContainer_layout.child_gap = 16;
        pencilContainer_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        pencilContainer->setParent(*texture_editor_panel);

        auto pencilBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto pencilBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &pencilBtn_rect = pencilBtn->getComponentMutable<core::components::UIRect>();
        auto &pencilBtn_layout = pencilBtn->getComponentMutable<core::components::Layout>();
        auto &pencilBtn_btn_comp = pencilBtn->getComponentMutable<core::components::UIButton>();

        pencilBtn_btn_comp.toggle = true;
        pencilBtn_btn_comp.group = 5;
        pencilBtn_label->setText("Draw");
        pencilBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        pencilBtn_label->setFontSize(12);
        pencilBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        pencilBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        pencilBtn_layout.width.size = 0.35f;
        pencilBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        pencilBtn_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        pencilBtn_layout.padding.left = 12;
        pencilBtn_label->setParent(*pencilBtn);
        pencilBtn->setParent(*pencilContainer);

        auto eraserBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto eraserBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &eraserBtn_rect = eraserBtn->getComponentMutable<core::components::UIRect>();
        auto &eraserBtn_layout = eraserBtn->getComponentMutable<core::components::Layout>();
        auto &eraserBtn_btn_comp = eraserBtn->getComponentMutable<core::components::UIButton>();

        eraserBtn_btn_comp.toggle = true;
        eraserBtn_btn_comp.group = 5;
        eraserBtn_label->setText("Erase");
        eraserBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        eraserBtn_label->setFontSize(12);
        eraserBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        eraserBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        eraserBtn_layout.width.size = 0.35f;
        eraserBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        eraserBtn_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::Start;
        eraserBtn_layout.padding.left = 12;
        eraserBtn_label->setParent(*eraserBtn);
        eraserBtn->setParent(*pencilContainer);

        auto fileExplorerContainer = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &fileExplorerContainer_rect = fileExplorerContainer->getComponentMutable<core::components::UIRect>();
        auto &fileExplorerContainer_layout = fileExplorerContainer->getComponentMutable<core::components::Layout>();

        fileExplorerContainer_rect.color = core::types::Color::TRANSPARENT_COL;
        fileExplorerContainer_rect.corner_radius.top_left = 4.0f;
        fileExplorerContainer_rect.corner_radius.top_right = 4.0f;
        fileExplorerContainer_rect.corner_radius.bottom_left = 4.0f;
        fileExplorerContainer_rect.corner_radius.bottom_right = 4.0f;
        fileExplorerContainer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        fileExplorerContainer_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        fileExplorerContainer_layout.height.size = 0.30f;
        fileExplorerContainer_layout.padding.left = 16;
        fileExplorerContainer_layout.padding.right = 16;
        fileExplorerContainer_layout.padding.top = 16;
        fileExplorerContainer_layout.padding.bottom = 16;
        fileExplorerContainer->setParent(*option_panel);

        auto fileExplorer = core::ecs::EntityRegistry::Create<core::ecs::entities::UIFileExplorer>("Entity::UI::UIRect::UIFileExplorer");
        fileExplorer->setParent(*fileExplorerContainer);


        auto colorPickContainer = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &colorPickContaine_rect = colorPickContainer->getComponentMutable<core::components::UIRect>();
        auto &colorPickContainer_layout = colorPickContainer->getComponentMutable<core::components::Layout>();

        colorPickContaine_rect.color = core::types::Color::TRANSPARENT_COL;
        colorPickContaine_rect.corner_radius.top_left = 4.0f;
        colorPickContaine_rect.corner_radius.top_right = 4.0f;
        colorPickContaine_rect.corner_radius.bottom_left = 4.0f;
        colorPickContaine_rect.corner_radius.bottom_right = 4.0f;
        colorPickContainer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        colorPickContainer_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        colorPickContainer_layout.padding.left = 16;
        colorPickContainer_layout.padding.right = 16;
        colorPickContainer_layout.padding.top = 16;
        colorPickContainer_layout.padding.bottom = 16;
        colorPickContainer->setParent(*option_panel);

        auto colorPicker = core::ecs::EntityRegistry::Create<core::ecs::entities::UIColorPicker>("Entity::UI::UIRect::UIColorPicker");
        colorPicker->setParent(*colorPickContainer);

        auto canvas_container = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &canvas_container_layout = canvas_container->getComponentMutable<core::components::Layout>();
        canvas_container_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        canvas_container_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        canvas_container_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Start;
        canvas_container_layout.direction = core::components::Layout::Direction::Vertical;
        canvas_container_layout.child_gap = 8;
        canvas_container->setParent(*texture_editor_container);

        auto canvas_area = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &canvas_area_layout = canvas_area->getComponentMutable<core::components::Layout>();
        canvas_area_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        canvas_area_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        canvas_area_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Start;
        canvas_area->setParent(*canvas_container);

        auto bottom_panel = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &bottom_panel_rect = bottom_panel->getComponentMutable<core::components::UIRect>();
        auto &bottom_panel_layout = bottom_panel->getComponentMutable<core::components::Layout>();

        bottom_panel_rect.color = core::types::Color::WHITE;
        bottom_panel_rect.corner_radius.top_left = 4.0f;
        bottom_panel_rect.corner_radius.top_right = 4.0f;
        bottom_panel_rect.corner_radius.bottom_left = 4.0f;
        bottom_panel_rect.corner_radius.bottom_right = 4.0f;
        bottom_panel_layout.direction = core::components::Layout::Direction::Vertical;
        bottom_panel_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        bottom_panel_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::PERCENT;
        bottom_panel_layout.height.size = 0.30f;
        bottom_panel_layout.padding = { 16, 16, 16, 16 };
        bottom_panel_layout.child_gap = 8;
        bottom_panel->setParent(*canvas_container);

        createAnimationRow(*bottom_panel);

        auto timelineControlsRow = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &timelineControlsRow_layout = timelineControlsRow->getComponentMutable<core::components::Layout>();
        timelineControlsRow_layout.direction = core::components::Layout::Direction::Horizontal;
        timelineControlsRow_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        timelineControlsRow_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        timelineControlsRow_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
        timelineControlsRow_layout.child_gap = 8;
        timelineControlsRow->setParent(*bottom_panel);

        auto timelineControlsSpacer = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &timelineControlsSpacer_layout = timelineControlsSpacer->getComponentMutable<core::components::Layout>();
        timelineControlsSpacer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        timelineControlsSpacer->setParent(*timelineControlsRow);

        auto animationControlButtonContainer = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &animationControlButtonContainer_layout = animationControlButtonContainer->getComponentMutable<core::components::Layout>();
        animationControlButtonContainer_layout.direction = core::components::Layout::Direction::Horizontal;
        animationControlButtonContainer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        animationControlButtonContainer_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        animationControlButtonContainer_layout.child_gap = 8;
        animationControlButtonContainer->setParent(*timelineControlsRow);

        auto makePlaybackBtn = [&animationControlButtonContainer](const std::string &text) {
            auto btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto btn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &btn_rect = btn->getComponentMutable<core::components::UIRect>();
            auto &btn_layout = btn->getComponentMutable<core::components::Layout>();

            btn_label->setText(text);
            btn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            btn_label->setFontSize(12);
            btn_rect.color = core::types::Color::TRANSPARENT_COL;
            btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            btn_layout.padding.left = 12;
            btn_layout.padding.right = 12;
            btn_label->setParent(*btn);
            btn->setParent(*animationControlButtonContainer);
            return btn;
        };

        auto previousFrameBtn = makePlaybackBtn("Previous");
        auto playBtn = makePlaybackBtn("Play");
        auto pauseBtn = makePlaybackBtn("Pause");
        auto nextFrameBtn = makePlaybackBtn("Next");

        auto [onionSkinBtn, onionSkinLabel] = CreateTextButton("Onion skin: Off", *animationControlButtonContainer);
        onionSkinBtn->getSignal<>("Pressed").connect([this, labelHandle = onionSkinLabel->getHandle()]() {
            if (!m_canvas_handle.is_alive() || !labelHandle.is_alive())
                return;
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();
            canvas_comp.onion_skin = !canvas_comp.onion_skin;
            canvas_comp.texture_dirty = true;
            core::ecs::entities::UILabel label(core::ecs::EntityRegistry::GetEntityFromId(labelHandle));
            label.setText(canvas_comp.onion_skin ? "Onion skin: On" : "Onion skin: Off");
        });

        auto fpsLabel = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        fpsLabel->setText("FPS");
        fpsLabel->setFontSize(12);
        fpsLabel->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        fpsLabel->setParent(*animationControlButtonContainer);

        auto fpsNumberInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
        fpsNumberInput->getComponentMutable<core::components::UIInput>().input_type = atmo::core::components::UIInput::InputType::Float;
        fpsNumberInput->setParent(*animationControlButtonContainer);
        m_fps_handle = fpsNumberInput->getHandle();

        fpsNumberInput->getSignal<float>("FloatValueChanged").connect([this](float val) {
            const image::extension::Animation *animation = selectedAnimation();
            if (!animation)
                return;
            if (val < MIN_FPS || val > MAX_FPS)
                spdlog::warn("FPS is not inside {} - {} bounds, clamped", MIN_FPS, MAX_FPS);
            currentImage()->setAnimationPlayback(animation->name, std::clamp(val, MIN_FPS, MAX_FPS), animation->loop);

            core::ecs::entities::UINumberInput fpsInput(core::ecs::EntityRegistry::GetEntityFromId(m_fps_handle));
            fpsInput.setNumber(animation->fps);
        });

        playBtn->getSignal<>("Pressed").connect([this]() { startPlaying(); });
        pauseBtn->getSignal<>("Pressed").connect([this]() { setPlaying(false); });
        previousFrameBtn->getSignal<>("Pressed").connect([this]() {
            setPlaying(false);
            stepFrame(-1);
        });
        nextFrameBtn->getSignal<>("Pressed").connect([this]() {
            setPlaying(false);
            stepFrame(1);
        });

        auto frameBtnContainer = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &frameBtnContainer_layout = frameBtnContainer->getComponentMutable<core::components::Layout>();
        frameBtnContainer_layout.direction = core::components::Layout::Direction::Horizontal;
        frameBtnContainer_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        frameBtnContainer_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        frameBtnContainer_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::End;
        frameBtnContainer_layout.child_gap = 8;
        frameBtnContainer->setParent(*timelineControlsRow);

        auto addFrameBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto addFrameBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &addFrameBtn_rect = addFrameBtn->getComponentMutable<core::components::UIRect>();
        auto &addFrameBtn_layout = addFrameBtn->getComponentMutable<core::components::Layout>();
        addFrameBtn->setParent(*frameBtnContainer);

        addFrameBtn_label->setText("Add Frame");
        addFrameBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        addFrameBtn_label->setFontSize(12);
        addFrameBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        addFrameBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        addFrameBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        addFrameBtn_layout.padding.left = 12;
        addFrameBtn_layout.padding.right = 12;
        addFrameBtn_label->setParent(*addFrameBtn);

        auto deleteFrameBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
        auto deleteFrameBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
        auto &deleteFrameBtn_rect = deleteFrameBtn->getComponentMutable<core::components::UIRect>();
        auto &deleteFrameBtn_layout = deleteFrameBtn->getComponentMutable<core::components::Layout>();
        deleteFrameBtn->setParent(*frameBtnContainer);

        deleteFrameBtn_label->setText("Delete Frame");
        deleteFrameBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
        deleteFrameBtn_label->setFontSize(12);
        deleteFrameBtn_rect.color = core::types::Color::TRANSPARENT_COL;
        deleteFrameBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        deleteFrameBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        deleteFrameBtn_layout.padding.left = 12;
        deleteFrameBtn_layout.padding.right = 12;
        deleteFrameBtn_label->setParent(*deleteFrameBtn);

        auto timeline = core::ecs::EntityRegistry::Create<core::ecs::entities::UIGrid>("Entity::UI::UIRect::UIGrid");
        m_timeline_handle = timeline->getHandle();
        timeline->setParent(*bottom_panel);

        auto canvas = core::ecs::EntityRegistry::Create<core::ecs::entities::UIDrawingCanvas>("Entity::UI::UIDrawingCanvas");
        auto &canvas_layout = canvas->getComponentMutable<core::components::Layout>();
        canvas_layout.z_index = 0;

        auto &canvasInfo = canvas->getComponentMutable<core::components::UIDrawingCanvas>();
        canvasInfo.canvas_size = { 1.0f, 1.0f };
        canvasInfo.zoom = 1.0f;
        canvasInfo.offset = { 0.0f, 0.0f };
        canvas->setParent(*canvas_area);

        auto widthHandle = widthNumberInput->getHandle();
        auto heightHandle = heightNumberInput->getHandle();
        canvas->getSignal<const core::types::Vector2i &>("New Dimensions").connect([widthHandle, heightHandle](const core::types::Vector2i &size) {
            if (!widthHandle.is_alive() || !heightHandle.is_alive()) {
                return;
            }

            core::ecs::entities::UINumberInput widthInput(core::ecs::EntityRegistry::GetEntityFromId(widthHandle));
            auto &widthInput_comp = widthInput.getComponentMutable<core::components::UINumberInput>();
            widthInput_comp.value = size.x;

            core::ecs::entities::UINumberInput heightInput(core::ecs::EntityRegistry::GetEntityFromId(heightHandle));
            auto &heightInput_comp = heightInput.getComponentMutable<core::components::UINumberInput>();
            heightInput_comp.value = size.y;
        });
        canvas->initPixelBuffer(core::ecs::entities::DEFAULT_TEXTURE_SIZE, core::ecs::entities::DEFAULT_TEXTURE_SIZE);

        timeline->getSignal<int, int>("CellSelected").connect([canvasHandle = canvas->getHandle()](int layerIdx, int frameIdx) {
            if (!canvasHandle.is_alive() || layerIdx < 0 || frameIdx < 0) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();
            const auto nameList = canvas_comp.image.layerNames();

            if (layerIdx >= (int)nameList.size()) {
                return;
            }

            canvas_comp.image.selectLayer(nameList[layerIdx]);
            canvas_comp.image.selectFrame(static_cast<std::uint8_t>(frameIdx));
            canvas_comp.texture_dirty = true;
        });

        timeline->setRowBuilder([this](core::ecs::entities::Entity &leading, core::ecs::entities::Entity &actions, int row) {
            if (!m_canvas_handle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            const auto &image = canvas.getComponentMutable<core::components::UIDrawingCanvas>().image;
            const auto names = image.layerNames();
            if (row >= (int)names.size()) {
                return;
            }
            const std::string name = names[row];

            auto visibleBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto visibleBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &visibleBtn_rect = visibleBtn->getComponentMutable<core::components::UIRect>();
            auto &visibleBtn_layout = visibleBtn->getComponentMutable<core::components::Layout>();

            visibleBtn_label->setText(image.isLayerVisible(name) ? "Hide" : "Show");
            visibleBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            visibleBtn_label->setFontSize(12);
            visibleBtn_rect.color = core::types::Color::TRANSPARENT_COL;
            visibleBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            visibleBtn_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 48.0f, 48.0f };
            visibleBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            visibleBtn_label->setParent(*visibleBtn);
            visibleBtn->setParent(leading);

            auto labelHandle = visibleBtn_label->getHandle();
            if (row >= (int)m_visibility_label_handles.size())
                m_visibility_label_handles.resize(row + 1);
            m_visibility_label_handles[row] = labelHandle;
            visibleBtn->getSignal<>("Pressed").connect([this, name, labelHandle]() {
                if (!m_canvas_handle.is_alive() || !labelHandle.is_alive()) {
                    return;
                }
                core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
                auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

                bool visible = !canvas_comp.image.isLayerVisible(name);
                canvas_comp.image.setLayerVisible(name, visible);
                canvas_comp.texture_dirty = true;

                core::ecs::entities::UILabel label(core::ecs::EntityRegistry::GetEntityFromId(labelHandle));
                label.setText(visible ? "Hide" : "Show");

                refreshAllLayerVisible();
            });

            auto deleteBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto deleteBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &deleteBtn_rect = deleteBtn->getComponentMutable<core::components::UIRect>();
            auto &deleteBtn_layout = deleteBtn->getComponentMutable<core::components::Layout>();

            deleteBtn_label->setText("-");
            deleteBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            deleteBtn_label->setFontSize(12);
            deleteBtn_rect.color = core::types::Color::TRANSPARENT_COL;
            deleteBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            deleteBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            deleteBtn_layout.padding.left = 8;
            deleteBtn_layout.padding.right = 8;
            deleteBtn_label->setParent(*deleteBtn);
            deleteBtn->setParent(actions);

            deleteBtn->getSignal<>("Pressed").connect([this, name]() {
                core::SignalQueue::Enqueue([this, name]() {
                    if (!m_canvas_handle.is_alive()) {
                        return;
                    }
                    core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
                    auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

                    if (canvas_comp.image.layerNames().size() <= 1) {
                        return;
                    }

                    canvas_comp.image.removeLayer(name);
                    canvas_comp.texture_dirty = true;
                    refreshTimeline();
                });
            });
        });

        auto moveSelectedLayer = [this](int step) {
            if (!m_canvas_handle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();
            const auto names = canvas_comp.image.layerNames();
            const int from = canvas_comp.image.currentLayer();
            const int to = from + step;

            if (from >= (int)names.size() || to < 0 || to >= (int)names.size()) {
                return;
            }

            canvas_comp.image.moveLayer(names[from], static_cast<std::uint8_t>(to));
            canvas_comp.texture_dirty = true;
            refreshTimeline();
        };

        timeline->setHeaderBuilder([this, moveSelectedLayer](core::ecs::entities::Entity &corner) {
            auto toggleAllBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto toggleAllBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &toggleAllBtn_rect = toggleAllBtn->getComponentMutable<core::components::UIRect>();
            auto &toggleAllBtn_layout = toggleAllBtn->getComponentMutable<core::components::Layout>();

            toggleAllBtn_label->setText(m_allLayerVisible ? "Hide" : "Show");
            m_toggle_all_label_handle = toggleAllBtn_label->getHandle();
            toggleAllBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            toggleAllBtn_label->setFontSize(12);
            toggleAllBtn_rect.color = core::types::Color::TRANSPARENT_COL;
            toggleAllBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            toggleAllBtn_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 48.0f, 48.0f };
            toggleAllBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            toggleAllBtn_label->setParent(*toggleAllBtn);
            toggleAllBtn->setParent(corner);

            toggleAllBtn->getSignal<>("Pressed").connect([this]() {
                if (!m_canvas_handle.is_alive()) {
                    return;
                }
                core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
                auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();
                const auto names = canvas_comp.image.layerNames();

                for (const auto &name : names) canvas_comp.image.setLayerVisible(name, !m_allLayerVisible);
                canvas_comp.texture_dirty = true;

                for (std::size_t i = 0; i < names.size() && i < m_visibility_label_handles.size(); i++) {
                    if (!m_visibility_label_handles[i].is_alive())
                        continue;
                    core::ecs::entities::UILabel label(core::ecs::EntityRegistry::GetEntityFromId(m_visibility_label_handles[i]));
                    label.setText(canvas_comp.image.isLayerVisible(names[i]) ? "Hide" : "Show");
                }

                refreshAllLayerVisible();
            });

            auto layerUpBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto layerUpBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &layerUpBtn_rect = layerUpBtn->getComponentMutable<core::components::UIRect>();
            auto &layerUpBtn_layout = layerUpBtn->getComponentMutable<core::components::Layout>();

            layerUpBtn_label->setText("^");
            layerUpBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            layerUpBtn_label->setFontSize(12);
            layerUpBtn_rect.color = core::types::Color::TRANSPARENT_COL;
            layerUpBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            layerUpBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            layerUpBtn_layout.padding.left = 8;
            layerUpBtn_layout.padding.right = 8;
            layerUpBtn_label->setParent(*layerUpBtn);
            layerUpBtn->setParent(corner);

            auto layerDownBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto layerDownBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &layerDownBtn_rect = layerDownBtn->getComponentMutable<core::components::UIRect>();
            auto &layerDownBtn_layout = layerDownBtn->getComponentMutable<core::components::Layout>();

            layerDownBtn_label->setText("v");
            layerDownBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            layerDownBtn_label->setFontSize(12);
            layerDownBtn_rect.color = core::types::Color::TRANSPARENT_COL;
            layerDownBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            layerDownBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            layerDownBtn_layout.padding.left = 8;
            layerDownBtn_layout.padding.right = 8;
            layerDownBtn_label->setParent(*layerDownBtn);
            layerDownBtn->setParent(corner);

            layerUpBtn->getSignal<>("Pressed").connect([moveSelectedLayer]() { core::SignalQueue::Enqueue([moveSelectedLayer]() { moveSelectedLayer(-1); }); });
            layerDownBtn->getSignal<>("Pressed").connect(
                [moveSelectedLayer]() { core::SignalQueue::Enqueue([moveSelectedLayer]() { moveSelectedLayer(1); }); });

            auto spacer = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
            spacer->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            spacer->setParent(corner);

            auto addLayerBtn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto addLayerBtn_label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            auto &addLayerBtn_rect = addLayerBtn->getComponentMutable<core::components::UIRect>();
            auto &addLayerBtn_layout = addLayerBtn->getComponentMutable<core::components::Layout>();

            addLayerBtn_label->setText("+");
            addLayerBtn_label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            addLayerBtn_label->setFontSize(12);
            addLayerBtn_rect.color = core::types::Color::TRANSPARENT_COL;
            addLayerBtn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            addLayerBtn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            addLayerBtn_layout.padding.left = 8;
            addLayerBtn_layout.padding.right = 8;
            addLayerBtn_label->setParent(*addLayerBtn);
            addLayerBtn->setParent(corner);

            addLayerBtn->getSignal<>("Pressed").connect([this]() {
                core::SignalQueue::Enqueue([this]() {
                    if (!m_canvas_handle.is_alive()) {
                        return;
                    }
                    core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
                    auto &image = canvas.getComponentMutable<core::components::UIDrawingCanvas>().image;
                    const auto names = image.layerNames();

                    std::size_t nb = names.size() + 1;
                    std::string name = std::format("Layer {}", nb);
                    while (std::find(names.begin(), names.end(), name) != names.end()) name = std::format("Layer {}", ++nb);

                    image.addLayer(name);
                    refreshTimeline();
                });
            });
        });


        auto canvasHandle = canvas->getHandle();
        m_canvas_handle = canvasHandle;
        refreshTimeline();

        widthNumberInput->getSignal<int>("IntValueChanged").connect([canvasHandle](int val) {
            if (!canvasHandle.is_alive()) {
                return;
            }
            if (val < 1 || val > core::ecs::entities::MAX_FRAME_SIZE) {
                spdlog::warn("Width is not inside 1 - {} bounds, clamped", core::ecs::entities::MAX_FRAME_SIZE);
                val = common::math::Clamp(val, 1, core::ecs::entities::MAX_FRAME_SIZE);
            }

            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas.resizeCanvas(val, comp.texture_size.y);
        });

        heightNumberInput->getSignal<int>("IntValueChanged").connect([canvasHandle](int val) {
            if (!canvasHandle.is_alive()) {
                return;
            }
            if (val < 1 || val > core::ecs::entities::MAX_FRAME_SIZE) {
                spdlog::warn("Height is not inside 1 - {} bounds, clamped", core::ecs::entities::MAX_FRAME_SIZE);
                val = common::math::Clamp(val, 1, core::ecs::entities::MAX_FRAME_SIZE);
            }

            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas.resizeCanvas(comp.texture_size.x, val);
        });


        auto sizeSliderHandle = sizeSlider->getHandle();
        auto sizeNumberHandle = sizeNumberInput->getHandle();
        sizeSlider->getSignal<int>("IntValueChanged").connect([canvasHandle, sizeNumberHandle](int val) {
            if (!sizeNumberHandle.is_alive() || !canvasHandle.is_alive()) {
                return;
            }
            core::ecs::entities::UINumberInput nbInput(core::ecs::EntityRegistry::GetEntityFromId(sizeNumberHandle));
            auto &nbInput_comp = nbInput.getComponentMutable<core::components::UINumberInput>();
            nbInput_comp.value = val;

            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.brush_radius = val;
        });
        sizeNumberInput->getSignal<int>("IntValueChanged").connect([canvasHandle, sizeSliderHandle](int val) {
            if (!sizeSliderHandle.is_alive() || !canvasHandle.is_alive()) {
                return;
            }
            core::ecs::entities::UISlider slider(core::ecs::EntityRegistry::GetEntityFromId(sizeSliderHandle));
            slider.setValue(val, false);

            auto &comp = slider.getComponentMutable<core::components::UISlider>();
            int value = std::visit([](auto v) { return static_cast<int>(v); }, comp.max);
            if (val > value) {
                return;
            }

            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.brush_radius = val;
        });
        sizeSlider->getSignal<int>("IntValueChanged").emit(1);


        colorPicker->getSignal<core::types::Color>("ColorChanged").connect([canvasHandle](core::types::Color newColor) {
            if (!canvasHandle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.brush_color = newColor;
        });
        auto &colorPicker_comp = colorPicker->getComponentMutable<core::components::UIColorPicker>();
        colorPicker->getSignal<core::types::Color>("ColorChanged").emit(colorPicker_comp.current_color);

        previewBtn->getSignal<>("Pressed").connect([canvasHandle, this]() {
            if (!canvasHandle.is_alive() || atmo::project::ProjectManager::GetSettings().app.default_scene.empty()) {
                return;
            }

            m_scene_ctx->loadSceneFromFile(project::FileSystem::ResolvePath(atmo::project::ProjectManager::GetSettings().app.default_scene).string());

            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.preview = !canvas_comp.preview;
            canvas_comp.zoom = 1.0f;
            canvas_comp.offset = { 0.0f, 0.0f };
        });

        pencilBtn->getSignal<bool>("Toggle").connect([canvasHandle](bool new_state) {
            if (!new_state || !canvasHandle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.pen = core::components::UIDrawingCanvas::DrawType::PENCIL;
        });

        eraserBtn->getSignal<bool>("Toggle").connect([canvasHandle](bool new_state) {
            if (!new_state || !canvasHandle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(canvasHandle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.pen = core::components::UIDrawingCanvas::DrawType::ERASER;
        });

        pencilBtn->press();

        fileExplorer->getSignal<std::string>("FileFocus").connect([this](std::string path) {
            static const std::vector<std::string> extensions = { ".atx", ".png", ".bmp", ".jpg", ".jpeg" };

            std::string ext = std::filesystem::path(path).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (std::find(extensions.begin(), extensions.end(), ext) == extensions.end() || p_file_path == path) {
                return;
            }
            open(path);
        });

        saveBtn->getSignal<>("Pressed").connect([this]() { save(); });

        importBtn->getSignal<>("Released").connect([this, canvasHandle]() {
            ShowOpenFileDialog(
                [this, canvasHandle](const std::string &path) {
                    if (canvasHandle.is_alive())
                        open(path);
                },
                project::ProjectManager::GetCurrentProjectPath().string());
        });

        exportBtn->getSignal<>("Released").connect([this]() { openExportPopup(); });


        addFrameBtn->getSignal<>("Pressed").connect([this]() {
            if (!m_canvas_handle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            canvas_comp.image.addFrame();
            canvas_comp.image.selectFrame(static_cast<std::uint8_t>(canvas_comp.image.frameCount() - 1));
            canvas_comp.texture_dirty = true;
            refreshTimeline();
        });

        deleteFrameBtn->getSignal<>("Pressed").connect([this]() {
            if (!m_canvas_handle.is_alive()) {
                return;
            }
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

            if (canvas_comp.image.frameCount() <= 1) {
                return;
            }

            canvas_comp.image.removeFrame(canvas_comp.image.currentFrameIndex());
            canvas_comp.texture_dirty = true;
            refreshTimeline();
        });
    }

    void TextureEditor::createTools() {}

    void TextureEditor::save()
    {
        if (!p_file_path || !m_canvas_handle.is_alive())
            return;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        canvas.getComponentMutable<core::components::UIDrawingCanvas>().file_path = *p_file_path;
        canvas.saveCanvas();
    }

    void TextureEditor::load()
    {
        if (!p_file_path || !m_canvas_handle.is_alive())
            return;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        const std::string path = *p_file_path;

        std::string ext = std::filesystem::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".atx") {
            canvas.importCanvas(path);
            m_atx_path = path;
            refreshTimeline();
            return;
        }

        p_file_path = m_atx_path;
        openSpriteSheetImportPopup(path);
    }

    void TextureEditor::openSpriteSheetImportPopup(const std::string &path, bool append)
    {
        if (!m_root_handle.is_alive())
            return;
        const image::extension::AtmoFormat *current = currentImage();
        if (append && !current)
            return;

        auto import = std::make_shared<SheetImport>();
        if (append)
            import->append_to = core::types::Vector2i{ current->width(), current->height() };
        try {
            import->sheet.reset(core::ecs::entities::UIDrawingCanvas::LoadRgbaSurface(path), SDL_DestroySurface);
        } catch (const core::ecs::entities::UIDrawingCanvas::ImportException &e) {
            spdlog::warn("{}", e.what());
            return;
        }
        const core::types::Vector2i sheetSize{ import->sheet->w, import->sheet->h };
        import->grid.frame_size = image::extension::GuessFrameSize(sheetSize);

        core::ecs::entities::UI root(core::ecs::EntityRegistry::GetEntityFromId(m_root_handle));

        auto popup = core::ecs::EntityRegistry::Create<core::ecs::entities::UIPopup>("Entity::UI::UIRect::UIPopup");
        popup->setParent(root);

        auto popup_bg = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &popup_bg_rect = popup_bg->getComponentMutable<core::components::UIRect>();
        auto &popup_bg_layout = popup_bg->getComponentMutable<core::components::Layout>();
        popup_bg_rect.color = core::types::Color::WHITE;
        popup_bg_rect.corner_radius = { 4.0f, 4.0f, 4.0f, 4.0f };
        popup_bg_layout.direction = core::components::Layout::Direction::Vertical;
        popup_bg_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        popup_bg_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 560.0f, 560.0f };
        popup_bg_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        popup_bg_layout.padding = { 16, 16, 16, 16 };
        popup_bg_layout.child_gap = 12;
        popup_bg->setParent(*popup);

        auto makeLabel = [](const std::string &text, int fontSize) {
            auto label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            label->setText(text);
            label->setFontSize(fontSize);
            label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            return label;
        };

        makeLabel(append ? "Add a sprite sheet as an animation" : "Import sprite sheet", 14)->setParent(*popup_bg);
        makeLabel(std::format("{}: {}x{} px", std::filesystem::path(path).filename().string(), sheetSize.x, sheetSize.y), 12)->setParent(*popup_bg);

        auto preview = core::ecs::EntityRegistry::Create<core::ecs::entities::UISpriteSheetPreview>("Entity::UI::UISpriteSheetPreview");
        auto &preview_layout = preview->getComponentMutable<core::components::Layout>();
        preview_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        preview_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        preview_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 320.0f, 320.0f };
        preview->setSheet(*import->sheet);
        preview->setParent(*popup_bg);
        import->preview = preview->getHandle();

        auto makeRow = [&popup_bg, &makeLabel](const std::string &text) {
            auto row = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
            auto &row_layout = row->getComponentMutable<core::components::Layout>();
            row_layout.direction = core::components::Layout::Direction::Horizontal;
            row_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            row_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            row_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
            row_layout.child_gap = 8;
            row->setParent(*popup_bg);

            auto label = makeLabel(text, 12);
            label->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            label->setParent(*row);
            return row;
        };

        auto makeIntInput = [](core::ecs::entities::Entity row, int value, int minimum, std::function<void(int)> changed) {
            auto input = core::ecs::EntityRegistry::Create<core::ecs::entities::UINumberInput>("Entity::UI::UIInput::UINumberInput");
            input->getComponentMutable<core::components::UIInput>().input_type = atmo::core::components::UIInput::InputType::Int;
            auto &input_layout = input->getComponentMutable<core::components::Layout>();
            input_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            input_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 72.0f, 72.0f };
            input->setNumber(value);
            input->setParent(row);
            input->getSignal<int>("IntValueChanged").connect([handle = input->getHandle(), minimum, changed = std::move(changed)](int newValue) {
                if (newValue < minimum && handle.is_alive())
                    core::ecs::entities::UINumberInput(handle).setNumber(minimum);
                changed(std::max(newValue, minimum));
            });
            return input->getHandle();
        };

        auto sizeRow = makeRow("Frame size");
        makeIntInput(*sizeRow, import->grid.frame_size.x, 1, [import](int value) {
            import->grid.frame_size.x = value;
            import->refresh(true);
        });
        makeIntInput(*sizeRow, import->grid.frame_size.y, 1, [import](int value) {
            import->grid.frame_size.y = value;
            import->refresh(true);
        });

        auto marginRow = makeRow("Margin");
        makeIntInput(*marginRow, 0, 0, [import](int value) {
            import->grid.margin.x = value;
            import->refresh(true);
        });
        makeIntInput(*marginRow, 0, 0, [import](int value) {
            import->grid.margin.y = value;
            import->refresh(true);
        });

        auto spacingRow = makeRow("Spacing");
        makeIntInput(*spacingRow, 0, 0, [import](int value) {
            import->grid.spacing.x = value;
            import->refresh(true);
        });
        makeIntInput(*spacingRow, 0, 0, [import](int value) {
            import->grid.spacing.y = value;
            import->refresh(true);
        });

        auto countRow = makeRow("Frame count");
        import->count_input = makeIntInput(*countRow, 0, 1, [import](int value) {
            import->frame_count = value;
            import->refresh(false);
        });

        auto foundLabel = makeLabel("", 12);
        foundLabel->setParent(*popup_bg);
        import->found_label = foundLabel->getHandle();
        if (append) {
            auto noticeLabel = makeLabel("", 12);
            noticeLabel->setParent(*popup_bg);
            import->notice_label = noticeLabel->getHandle();
        }
        import->refresh(true);

        auto nameRow = makeRow(append ? "Animation name" : "File name");
        auto nameInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UITextInput>("Entity::UI::UIInput::UITextInput");
        nameInput->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        nameInput->setValue(std::filesystem::path(path).stem().string());
        nameInput->setParent(*nameRow);

        auto errorLabel = makeLabel("", 12);
        errorLabel->getComponentMutable<core::components::UI>().modulate = core::types::Color::RED;
        errorLabel->setParent(*popup_bg);

        auto btnRow = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &btnRow_layout = btnRow->getComponentMutable<core::components::Layout>();
        btnRow_layout.direction = core::components::Layout::Direction::Horizontal;
        btnRow_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        btnRow_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        btnRow_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::End;
        btnRow_layout.child_gap = 8;
        btnRow->setParent(*popup_bg);

        auto makeTextBtn = [&btnRow, &makeLabel](const std::string &text) {
            auto btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto &btn_layout = btn->getComponentMutable<core::components::Layout>();
            btn->getComponentMutable<core::components::UIRect>().color = core::types::Color::TRANSPARENT_COL;
            btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            btn_layout.padding.left = 12;
            btn_layout.padding.right = 12;
            makeLabel(text, 12)->setParent(*btn);
            btn->setParent(*btnRow);
            return btn;
        };

        auto cancelBtn = makeTextBtn("Cancel");
        cancelBtn->getSignal<>("Released").connect([popup]() { popup->destroy(); });

        auto importBtn = makeTextBtn(append ? "Add" : "Import");
        importBtn->getSignal<>("Released")
            .connect([this, path, append, popup, import, nameInputHandle = nameInput->getHandle(), errorLabelHandle = errorLabel->getHandle()]() {
                if (!nameInputHandle.is_alive())
                    return;

                auto showError = [errorLabelHandle](const std::string &message) {
                    if (errorLabelHandle.is_alive())
                        core::ecs::entities::UILabel(core::ecs::EntityRegistry::GetEntityFromId(errorLabelHandle)).setText(message);
                };

                std::string fileName = core::ecs::entities::UITextInput(core::ecs::EntityRegistry::GetEntityFromId(nameInputHandle)).getText();
                if (append) {
                    if (fileName.empty()) {
                        showError("Invalid animation name");
                        return;
                    }
                    if (import->frame_count < 1) {
                        showError("No frame to import");
                        return;
                    }

                    image::extension::AtmoFormat image;
                    try {
                        image = image::extension::SliceSpriteSheet(*import->sheet, import->grid, import->frame_count);
                    } catch (const std::invalid_argument &e) {
                        showError(e.what());
                        return;
                    }
                    if (fileName != image::extension::DEFAULT_ANIMATION_NAME)
                        image.renameAnimation(std::string(image::extension::DEFAULT_ANIMATION_NAME), fileName);

                    appendAnimations(std::move(image));
                    popup->destroy();
                    return;
                }

                if (fileName.empty() || fileName.find_first_of("/\\") != std::string::npos) {
                    showError("Invalid file name");
                    return;
                }
                if (std::filesystem::path(fileName).extension() != ".atx")
                    fileName += ".atx";
                const std::filesystem::path target = project::FileSystem::ResolvePath(path).parent_path() / fileName;
                std::error_code ec;
                if (std::filesystem::exists(target, ec)) {
                    showError(std::format("{} already exists", fileName));
                    return;
                }
                if (import->frame_count < 1) {
                    showError("No frame to import");
                    return;
                }

                image::extension::AtmoFormat image;
                try {
                    image = image::extension::SliceSpriteSheet(*import->sheet, import->grid, import->frame_count);
                } catch (const std::invalid_argument &e) {
                    showError(e.what());
                    return;
                }
                if (!image.save(target.string())) {
                    showError(std::format("Could not write {}", fileName));
                    return;
                }

                spdlog::info("Sprite sheet imported to {}", target.string());
                popup->destroy();
                open(target.string());
            });
    }

    void TextureEditor::addAnimationsFrom(const std::string &path)
    {
        std::string ext = std::filesystem::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".atx") {
            openSpriteSheetImportPopup(path, true);
            return;
        }

        const image::extension::AtmoFormat *current = currentImage();
        auto other = std::make_shared<image::extension::AtmoFormat>();
        if (!current || !m_root_handle.is_alive() || !other->load(path))
            return;

        const std::string notice = PaddingNotice({ current->width(), current->height() }, { other->width(), other->height() });
        if (notice.empty()) {
            appendAnimations(*other);
            return;
        }

        core::ecs::entities::UI root(core::ecs::EntityRegistry::GetEntityFromId(m_root_handle));
        auto popup = core::ecs::EntityRegistry::Create<core::ecs::entities::UIPopup>("Entity::UI::UIRect::UIPopup");
        popup->setParent(root);

        auto box = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &box_rect = box->getComponentMutable<core::components::UIRect>();
        auto &box_layout = box->getComponentMutable<core::components::Layout>();
        box_rect.color = core::types::Color::WHITE;
        box_rect.corner_radius = { 4.0f, 4.0f, 4.0f, 4.0f };
        box_layout.direction = core::components::Layout::Direction::Vertical;
        box_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        box_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        box_layout.padding = { 16, 16, 16, 16 };
        box_layout.child_gap = 12;
        box->setParent(*popup);

        CreateText(std::format("Add the animations of {}", std::filesystem::path(path).filename().string()), *box);
        CreateText(notice, *box);

        auto buttons = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &buttons_layout = buttons->getComponentMutable<core::components::Layout>();
        buttons_layout.direction = core::components::Layout::Direction::Horizontal;
        buttons_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        buttons_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        buttons_layout.child_alignment.horizontal = core::components::Layout::ChildAlignment::End;
        buttons_layout.child_gap = 8;
        buttons->setParent(*box);

        CreateTextButton("Cancel", *buttons).first->getSignal<>("Released").connect([popup]() { popup->destroy(); });
        CreateTextButton("Add", *buttons).first->getSignal<>("Released").connect([this, popup, other]() {
            appendAnimations(*other);
            popup->destroy();
        });
    }

    void TextureEditor::appendAnimations(image::extension::AtmoFormat other)
    {
        core::SignalQueue::Enqueue([this, other = std::make_shared<image::extension::AtmoFormat>(std::move(other))]() {
            if (!m_canvas_handle.is_alive())
                return;

            setPlaying(false);
            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            canvas.appendAnimations(*other);
            refreshTimeline();
        });
    }

    void TextureEditor::openExportPopup()
    {
        if (!m_root_handle.is_alive() || !m_canvas_handle.is_alive())
            return;

        constexpr int FORMAT_BUTTON_GROUP = 6;
        static constexpr std::string_view ATMO_EXTENSION = ".atx";
        static const std::vector<std::string> extensions = { ".atx", ".png", ".bmp", ".jpg" };

        core::ecs::entities::UI root(core::ecs::EntityRegistry::GetEntityFromId(m_root_handle));
        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        const auto &image = canvas.getComponentMutable<core::components::UIDrawingCanvas>().image;
        const auto layerNames = image.layerNames();

        std::filesystem::path exportDir = project::ProjectManager::GetCurrentProjectPath();
        std::string defaultName = "texture";
        if (p_file_path) {
            const auto opened = project::FileSystem::ResolvePath(*p_file_path);
            exportDir = opened.parent_path();
            defaultName = opened.stem().string();
        }

        auto selectedExt = std::make_shared<std::string>(".png");
        auto selectedLayers = std::make_shared<std::vector<bool>>();
        for (const auto &name : layerNames) selectedLayers->push_back(image.isLayerVisible(name));

        auto popup = core::ecs::EntityRegistry::Create<core::ecs::entities::UIPopup>("Entity::UI::UIRect::UIPopup");
        popup->setParent(root);

        auto popup_bg = core::ecs::EntityRegistry::Create<core::ecs::entities::UIRect>("Entity::UI::UIRect");
        auto &popup_bg_rect = popup_bg->getComponentMutable<core::components::UIRect>();
        auto &popup_bg_layout = popup_bg->getComponentMutable<core::components::Layout>();
        popup_bg_rect.color = core::types::Color::WHITE;
        popup_bg_rect.corner_radius = { 4.0f, 4.0f, 4.0f, 4.0f };
        popup_bg_layout.direction = core::components::Layout::Direction::Vertical;
        popup_bg_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
        popup_bg_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 320.0f, 320.0f };
        popup_bg_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        popup_bg_layout.padding = { 16, 16, 16, 16 };
        popup_bg_layout.child_gap = 12;
        popup_bg->setParent(*popup);

        auto makeLabel = [](const std::string &text, int fontSize) {
            auto label = core::ecs::EntityRegistry::Create<core::ecs::entities::UILabel>("Entity::UI::UILabel");
            label->setText(text);
            label->setFontSize(fontSize);
            label->getComponentMutable<core::components::UI>().modulate = core::types::Color::BLACK;
            return label;
        };

        auto makeRow = [](core::ecs::entities::Entity &parent) {
            auto row = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
            auto &row_layout = row->getComponentMutable<core::components::Layout>();
            row_layout.direction = core::components::Layout::Direction::Horizontal;
            row_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
            row_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            row_layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
            row_layout.child_gap = 8;
            row->setParent(parent);
            return row;
        };

        auto makeTextBtn = [&makeLabel](core::ecs::entities::Entity &parent, const std::string &text) {
            auto btn = core::ecs::EntityRegistry::Create<core::ecs::entities::UIButton>("Entity::UI::UIRect::UIButton");
            auto &btn_layout = btn->getComponentMutable<core::components::Layout>();
            btn->getComponentMutable<core::components::UIRect>().color = core::types::Color::TRANSPARENT_COL;
            btn_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            btn_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            btn_layout.padding.left = 12;
            btn_layout.padding.right = 12;
            makeLabel(text, 12)->setParent(*btn);
            btn->setParent(parent);
            return btn;
        };

        makeLabel("Export texture", 14)->setParent(*popup_bg);

        auto nameRow = makeRow(*popup_bg);
        makeLabel("File name", 12)->setParent(*nameRow);
        auto nameInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UITextInput>("Entity::UI::UIInput::UITextInput");
        nameInput->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        nameInput->setValue(defaultName);
        nameInput->setParent(*nameRow);

        auto formatRow = makeRow(*popup_bg);
        makeLabel("Format", 12)->setParent(*formatRow);

        auto layerSection = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        auto &layerSection_layout = layerSection->getComponentMutable<core::components::Layout>();
        layerSection_layout.direction = core::components::Layout::Direction::Vertical;
        layerSection_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        layerSection_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
        layerSection_layout.child_gap = 4;
        layerSection->setParent(*popup_bg);

        makeLabel("Layers to blend", 12)->setParent(*layerSection);
        for (std::size_t i = 0; i < layerNames.size(); i++) {
            auto layerRow = makeRow(*layerSection);

            auto checkbox = core::ecs::EntityRegistry::Create<core::ecs::entities::UICheckBox>("Entity::UI::UIRect::UIButton::UICheckBox");
            auto &checkbox_layout = checkbox->getComponentMutable<core::components::Layout>();
            checkbox_layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            checkbox_layout.width.size = core::components::Layout::SizingAxis::MinMax{ 20.0f, 20.0f };
            checkbox_layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIXED;
            checkbox_layout.height.size = core::components::Layout::SizingAxis::MinMax{ 20.0f, 20.0f };
            checkbox->setParent(*layerRow);

            makeLabel(layerNames[i], 12)->setParent(*layerRow);

            checkbox->getSignal<bool>("Toggle").connect([selectedLayers, i](bool new_state) { (*selectedLayers)[i] = new_state; });

            const bool checked = (*selectedLayers)[i];
            checkbox->getComponentMutable<core::components::UIButton>().is_pressed = checked;
            checkbox->getSignal<bool>("Toggle").emit(checked);
        }

        for (const auto &ext : extensions) {
            auto formatBtn = makeTextBtn(*formatRow, ext);
            auto &formatBtn_comp = formatBtn->getComponentMutable<core::components::UIButton>();
            formatBtn_comp.toggle = true;
            formatBtn_comp.group = FORMAT_BUTTON_GROUP;

            formatBtn->getSignal<bool>("Toggle").connect([selectedExt, ext, layerSectionHandle = layerSection->getHandle()](bool new_state) {
                if (!new_state)
                    return;
                *selectedExt = ext;
                if (layerSectionHandle.is_alive()) {
                    core::ecs::entities::UI section(core::ecs::EntityRegistry::GetEntityFromId(layerSectionHandle));
                    section.getComponentMutable<core::components::UI>().visible = ext != ATMO_EXTENSION;
                }
            });

            if (ext == *selectedExt)
                formatBtn->press();
        }

        auto errorLabel = makeLabel("", 12);
        errorLabel->getComponentMutable<core::components::UI>().modulate = core::types::Color::RED;
        errorLabel->setParent(*popup_bg);

        auto btnRow = makeRow(*popup_bg);
        btnRow->getComponentMutable<core::components::Layout>().child_alignment.horizontal = core::components::Layout::ChildAlignment::End;

        auto cancelBtn = makeTextBtn(*btnRow, "Cancel");
        cancelBtn->getSignal<>("Released").connect([popup]() { popup->destroy(); });

        auto exportBtn = makeTextBtn(*btnRow, "Export");
        exportBtn->getSignal<>("Released")
            .connect([this,
                      popup,
                      exportDir,
                      layerNames,
                      selectedExt,
                      selectedLayers,
                      nameInputHandle = nameInput->getHandle(),
                      errorLabelHandle = errorLabel->getHandle()]() {
                if (!m_canvas_handle.is_alive() || !nameInputHandle.is_alive())
                    return;

                auto showError = [errorLabelHandle](const std::string &message) {
                    if (!errorLabelHandle.is_alive())
                        return;
                    core::ecs::entities::UILabel errorLabel(core::ecs::EntityRegistry::GetEntityFromId(errorLabelHandle));
                    errorLabel.setText(message);
                };

                core::ecs::entities::UITextInput nameInput(core::ecs::EntityRegistry::GetEntityFromId(nameInputHandle));
                std::string fileName = nameInput.getText();
                if (fileName.empty() || fileName.find_first_of("/\\") != std::string::npos) {
                    showError("Invalid file name");
                    return;
                }
                if (std::filesystem::path(fileName).extension() != *selectedExt)
                    fileName += *selectedExt;
                const std::string path = (exportDir / fileName).string();

                core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
                auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();

                bool exported = false;
                if (*selectedExt == ATMO_EXTENSION) {
                    exported = canvas_comp.image.save(path);
                } else {
                    std::vector<std::string> layersToBlend;
                    for (std::size_t i = 0; i < layerNames.size(); i++)
                        if ((*selectedLayers)[i])
                            layersToBlend.push_back(layerNames[i]);

                    if (layersToBlend.empty()) {
                        showError("Select at least one layer");
                        return;
                    }
                    exported = canvas.exportSpriteSheet(path, layersToBlend);
                }

                if (!exported) {
                    showError(std::format("Could not write {}", fileName));
                    return;
                }

                spdlog::info("Texture exported to {}", path);
                popup->destroy();
            });
    }

    void TextureEditor::refreshTimeline()
    {
        if (!m_canvas_handle.is_alive() || !m_timeline_handle.is_alive())
            return;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        core::ecs::entities::UIGrid timeline(core::ecs::EntityRegistry::GetEntityFromId(m_timeline_handle));
        const auto &image = canvas.getComponentMutable<core::components::UIDrawingCanvas>().image;

        std::vector<std::string> frames;
        for (std::size_t i = 0; i < image.frameCount(); i++) frames.push_back(std::to_string(i + 1));

        m_visibility_label_handles.clear();
        timeline.setLabels(image.layerNames(), frames);
        timeline.select(image.currentLayer(), image.currentFrameIndex(), false);

        refreshAllLayerVisible();
        refreshAnimations();
    }

    image::extension::AtmoFormat *TextureEditor::currentImage()
    {
        if (!m_canvas_handle.is_alive())
            return nullptr;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        return &canvas.getComponentMutable<core::components::UIDrawingCanvas>().image;
    }

    const image::extension::Animation *TextureEditor::selectedAnimation()
    {
        const image::extension::AtmoFormat *current = currentImage();
        return current && !current->animations().empty() ? &current->animations()[current->currentAnimationIndex()] : nullptr;
    }

    void TextureEditor::createAnimationRow(core::ecs::entities::Entity &parent)
    {
        auto makeRow = [](core::ecs::entities::Entity &rowParent) {
            auto row = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
            auto &layout = row->getComponentMutable<core::components::Layout>();
            layout.direction = core::components::Layout::Direction::Horizontal;
            layout.width.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            layout.height.type = core::components::Layout::SizingAxis::SizingAxisType::FIT;
            layout.child_alignment.vertical = core::components::Layout::ChildAlignment::Center;
            layout.child_gap = 8;
            row->setParent(rowParent);
            return row;
        };

        auto row = makeRow(parent);
        row->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;

        CreateText("Animations", *row);
        m_animation_list_handle = makeRow(*row)->getHandle();

        auto addBtn = CreateTextButton("+", *row).first;
        addBtn->getSignal<>("Pressed").connect([this]() {
            changeAnimations([](image::extension::AtmoFormat &image) {
                std::size_t nb = image.animations().size() + 1;
                std::string name = std::format("animation_{}", nb);
                while (image.findAnimation(name)) name = std::format("animation_{}", ++nb);

                image.addAnimation(name);
                image.selectAnimation(name);
            });
        });

        auto deleteBtn = CreateTextButton("-", *row).first;
        deleteBtn->getSignal<>("Pressed").connect([this]() {
            const image::extension::Animation *animation = selectedAnimation();
            if (animation)
                changeAnimations([name = animation->name](image::extension::AtmoFormat &image) { image.removeAnimation(name); });
        });

        auto addFromFileBtn = CreateTextButton("Add from file", *row).first;
        addFromFileBtn->getSignal<>("Released").connect([this]() {
            ShowOpenFileDialog(
                [this, canvasHandle = m_canvas_handle](const std::string &path) {
                    if (canvasHandle.is_alive())
                        addAnimationsFrom(path);
                },
                project::ProjectManager::GetCurrentProjectPath().string());
        });

        auto spacer = core::ecs::EntityRegistry::Create<core::ecs::entities::UI>("Entity::UI");
        spacer->getComponentMutable<core::components::Layout>().width.type = core::components::Layout::SizingAxis::SizingAxisType::GROW;
        spacer->setParent(*row);

        CreateText("Name", *row);
        auto nameInput = core::ecs::EntityRegistry::Create<core::ecs::entities::UITextInput>("Entity::UI::UIInput::UITextInput");
        nameInput->setParent(*row);
        m_animation_name_handle = nameInput->getHandle();
        nameInput->getSignal<std::string>("StringValueChanged").connect([this](const std::string &newName) {
            const image::extension::Animation *animation = selectedAnimation();
            if (animation)
                changeAnimations([name = animation->name, newName](image::extension::AtmoFormat &image) { image.renameAnimation(name, newName); });
        });

        auto [loopBtn, loopLabel] = CreateTextButton("", *row);
        m_loop_label_handle = loopLabel->getHandle();
        loopBtn->getSignal<>("Pressed").connect([this]() {
            const image::extension::Animation *animation = selectedAnimation();
            if (!animation)
                return;
            currentImage()->setAnimationPlayback(animation->name, animation->fps, NextLoopMode(animation->loop));
            m_playback.restart();

            core::ecs::entities::UILabel loopLabel(core::ecs::EntityRegistry::GetEntityFromId(m_loop_label_handle));
            loopLabel.setText(LoopModeName(animation->loop));
        });
    }

    void TextureEditor::changeAnimations(std::function<void(image::extension::AtmoFormat &)> change)
    {
        core::SignalQueue::Enqueue([this, change = std::move(change)]() {
            image::extension::AtmoFormat *current = currentImage();
            if (!current)
                return;

            setPlaying(false);
            change(*current);

            core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
            canvas.getComponentMutable<core::components::UIDrawingCanvas>().texture_dirty = true;
            refreshTimeline();
        });
    }

    void TextureEditor::refreshAnimations()
    {
        const image::extension::Animation *selected = selectedAnimation();
        if (!selected || !m_animation_list_handle.is_alive() || !m_animation_name_handle.is_alive() || !m_loop_label_handle.is_alive() ||
            !m_fps_handle.is_alive())
            return;

        core::ecs::entities::UI list(core::ecs::EntityRegistry::GetEntityFromId(m_animation_list_handle));
        for (auto &child : list.getChildren()) child.destroy();

        for (const auto &animation : currentImage()->animations()) {
            auto button = CreateTextButton(animation.name, list).first;
            auto &rect = button->getComponentMutable<core::components::UIRect>();
            rect.corner_radius = { 4, 4, 4, 4 };
            if (&animation == selected)
                rect.color = core::types::Color("DBEAFE");

            button->getSignal<>("Pressed").connect(
                [this, name = animation.name]() { changeAnimations([name](image::extension::AtmoFormat &image) { image.selectAnimation(name); }); });
        }

        core::ecs::entities::UITextInput nameInput(core::ecs::EntityRegistry::GetEntityFromId(m_animation_name_handle));
        nameInput.setValue(selected->name);

        core::ecs::entities::UILabel loopLabel(core::ecs::EntityRegistry::GetEntityFromId(m_loop_label_handle));
        loopLabel.setText(LoopModeName(selected->loop));

        core::ecs::entities::UINumberInput fpsInput(core::ecs::EntityRegistry::GetEntityFromId(m_fps_handle));
        fpsInput.setNumber(selected->fps);
    }

    void TextureEditor::stepFrame(int step)
    {
        if (!m_canvas_handle.is_alive() || !m_timeline_handle.is_alive())
            return;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();
        const int count = static_cast<int>(canvas_comp.image.frameCount());
        if (count <= 0)
            return;

        const int frame = ((canvas_comp.image.currentFrameIndex() + step) % count + count) % count;
        canvas_comp.image.selectFrame(static_cast<std::uint8_t>(frame));
        canvas_comp.texture_dirty = true;

        core::ecs::entities::UIGrid timeline(core::ecs::EntityRegistry::GetEntityFromId(m_timeline_handle));
        timeline.select(canvas_comp.image.currentLayer(), frame, false);
    }

    void TextureEditor::setPlaying(bool playing)
    {
        m_playing = playing;
        if (!m_canvas_handle.is_alive())
            return;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        auto &canvas_comp = canvas.getComponentMutable<core::components::UIDrawingCanvas>();
        canvas_comp.drawing_locked = playing;
        canvas_comp.texture_dirty = true;
    }

    void TextureEditor::startPlaying()
    {
        const image::extension::Animation *animation = selectedAnimation();
        if (!animation)
            return;

        m_playback.restart();
        if (animation->loop == image::extension::LoopMode::Once && currentImage()->currentFrameIndex() + 1 >= animation->frame_nb)
            stepFrame(1);
        setPlaying(true);
    }

    void TextureEditor::tickAnimation(float deltaTime)
    {
        const image::extension::Animation *animation = selectedAnimation();
        if (!m_playing || !animation)
            return;

        // The frame can be changed from the timeline while the animation plays
        const int current = currentImage()->currentFrameIndex();
        if (m_playback.frame != current) {
            m_playback.restart();
            m_playback.frame = current;
        }

        const bool finished = m_playback.advance(animation->frame_nb, deltaTime * animation->fps, animation->loop);
        if (m_playback.frame != current)
            stepFrame(m_playback.frame - current);
        if (finished)
            setPlaying(false);
    }

    void TextureEditor::refreshAllLayerVisible()
    {
        if (!m_canvas_handle.is_alive())
            return;

        core::ecs::entities::UIDrawingCanvas canvas(core::ecs::EntityRegistry::GetEntityFromId(m_canvas_handle));
        const auto &image = canvas.getComponentMutable<core::components::UIDrawingCanvas>().image;
        const auto names = image.layerNames();

        auto isVisible = [&](const std::string &name) { return image.isLayerVisible(name); };
        if (m_allLayerVisible && std::none_of(names.begin(), names.end(), isVisible))
            m_allLayerVisible = false;
        else if (!m_allLayerVisible && std::all_of(names.begin(), names.end(), isVisible))
            m_allLayerVisible = true;

        if (!m_toggle_all_label_handle.is_alive())
            return;

        core::ecs::entities::UILabel label(core::ecs::EntityRegistry::GetEntityFromId(m_toggle_all_label_handle));
        label.setText(m_allLayerVisible ? "Hide" : "Show");
    }
} // namespace atmo::editor

ATMO_REGISTER_EDITOR(atmo::editor::TextureEditor);
