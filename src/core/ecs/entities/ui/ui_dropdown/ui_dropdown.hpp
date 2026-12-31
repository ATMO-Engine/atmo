#pragma once

#include <string>
#include <vector>

#include "core/ecs/entities/ui/ui_button/ui_button.hpp"
#include "core/ecs/entities/ui/ui_label/ui_label.hpp"
#include "core/ecs/entities/ui/ui_rect/ui_rect.hpp"

namespace atmo::core::components
{
    struct UiDropdown {
        std::vector<std::string> options;
        int selected = -1;
        bool is_open = false;
    };
} // namespace atmo::core::components

template <> struct atmo::meta::ComponentMeta<atmo::core::components::UiDropdown> {
    static constexpr const char *name = "Select";
    static constexpr const char *category = "UI";
    static constexpr auto fields = std::make_tuple(atmo::meta::field<&atmo::core::components::UiDropdown::selected>("selected"));
};

namespace atmo::core::ecs::entities
{
    /**
     * @brief Button showing the selected option, which opens the list of options when clicked
     *
     * Children: [0] label of the selected option, [1] floating content holding one button per option.
     * Emits "Selected"(int) when the user picks an option, "Opened" and "Closed".
     */
    class UiDropdown : public EntityRegistry::Registrable<UiDropdown, UIButton>
    {
    public:
        using EntityRegistry::Registrable<UiDropdown, UIButton>::Registrable;

        static void RegisterSystems(flecs::world *world);

        void initialize();

        static constexpr std::string_view LocalName()
        {
            return "UiDropdown";
        }

        UILabel getLabel() const;
        UIRect getContent() const;

        /**
         * @brief Replace the options and rebuild the list, keeps the selection if it is still in range
         */
        void setOptions(const std::vector<std::string> &options);
        const std::vector<std::string> &getOptions() const;

        /**
         * @brief Select an option without emitting "Selected", -1 clears the selection
         */
        void setSelected(int index);
        int getSelected() const;

        void open();
        void close();

        Clay_ElementDeclaration buildDecl() override;
        void draw(float delta_time) override;

    private:
        void addOptionItem(int index, const std::string &text);
        void refreshLabel();
        bool isPointerOver() const;
    };
} // namespace atmo::core::ecs::entities
