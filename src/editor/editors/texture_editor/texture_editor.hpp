#pragma once

#include <cstdint>
#include <functional>

#include "core/ecs/entities/2d/sprite_2d/sprite_playback.hpp"
#include "core/resource/atx/atmo_format.hpp"
#include "editor/editor_registry.hpp"
#include "editor/editors/editor.hpp"
#include "editor/editors/scene_editor/editor_scene_context.hpp"

namespace atmo::editor
{
    class TextureEditor : public EditorRegistry::Registrable<TextureEditor, Editor>
    {
    public:
        using EditorRegistry::Registrable<TextureEditor, Editor>::Registrable;

        ~TextureEditor() override;

        static constexpr std::string_view LocalName()
        {
            return "TextureEditor";
        }

        std::string_view name() override
        {
            return "atmo.editors.texture_editor.name";
        }

        std::string_view description() override
        {
            return "atmo.editors.texture_editor.description";
        }

        std::string_view iconPath() override
        {
            return "project://assets/icons/brush.svg";
        }

        std::string_view getTypeName() const override
        {
            return FullName();
        }

        std::vector<std::string_view> fileExtensions() const override
        {
            return { ".atx" };
        }

        void init(atmo::core::ecs::entities::UI &container) override;
        void createTools() override;

        void save() override;
        void load() override;

    private:
        std::uint32_t m_tick_callback = 0;
        void refreshTimeline();
        void refreshAllLayerVisible();

        /**
         * @brief Asks for the frame count and frame size, then slices the image into an .atx image
         *
         * @param path Image to import
         * @param sheetSize Size of the whole image, used as the default frame size
         */
        void openSpriteSheetImportPopup(const std::string &path, core::types::Vector2i sheetSize);

        /**
         * @brief Asks for a file name and a format, then exports the image next to the opened file
         *
         * .atx writes the image as is. png, bmp, jpg format also asks which layers to blend and writes
         * every frame of the blend side by side in a sprite sheet.
         */
        void openExportPopup();

        /**
         * @brief Shows the frame step frames away from the current one and highlights it in the timeline
         *
         * @param step Frames to move by, negative to go back, wraps around the frame count
         */
        void stepFrame(int step);

        /**
         * @brief Starts or stops the animation, drawing on the canvas is locked while it plays
         */
        void setPlaying(bool playing);

        /**
         * @brief Plays the selected animation from the current frame, or from the start if it has nothing left to play
         */
        void startPlaying();

        /**
         * @brief Moves the selected animation forward with its own speed and loop mode, called every tick
         *
         * @param deltaTime Seconds since the last tick
         */
        void tickAnimation(float deltaTime);

        /**
         * @return nullptr if the canvas is gone
         */
        image::extension::AtmoFormat *currentImage();

        /**
         * @return nullptr if the canvas is gone or the image has no animation
         */
        const image::extension::Animation *selectedAnimation();

        /**
         * @brief Adds the row of the animations: their buttons, the name of the selected one and its loop mode
         */
        void createAnimationRow(core::ecs::entities::Entity &parent);

        /**
         * @brief Changes the animations of the image at the end of the frame, then shows them
         *
         * The buttons of the animations are replaced, so this can't be done while they are being used.
         */
        void changeAnimations(std::function<void(image::extension::AtmoFormat &)> change);
        void refreshAnimations();

        static constexpr float MIN_FPS = 1.0f;
        static constexpr float MAX_FPS = 240.0f;

        bool m_playing = false;
        core::components::SpritePlayback m_playback;

        bool m_allLayerVisible = true;

        flecs::entity m_root_handle;
        flecs::entity m_toggle_all_label_handle;
        std::vector<flecs::entity> m_visibility_label_handles;
        flecs::entity m_canvas_handle;
        flecs::entity m_timeline_handle;
        flecs::entity m_animation_list_handle;
        flecs::entity m_animation_name_handle;
        flecs::entity m_loop_label_handle;
        flecs::entity m_fps_handle;
        flecs::entity m_viewport_image;
        std::unique_ptr<EditorSceneContext> m_scene_ctx;
        std::vector<std::function<void()>> m_inspector_update_fns;
    };
} // namespace atmo::editor
