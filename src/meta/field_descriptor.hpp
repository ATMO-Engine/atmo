#pragma once

#include <cstddef>
#include <optional>
#include <type_traits>
#include <vector>

namespace atmo::meta
{
    namespace detail
    {
        template <typename T> struct MemberTraits;

        template <typename Owner, typename Field> struct MemberTraits<Field Owner::*> {
            using owner_type = Owner;
            using field_type = Field;
        };
    } // namespace detail

    template <typename Owner, auto MemberPtr> struct FieldDescriptor {
        using field_type = typename detail::MemberTraits<decltype(MemberPtr)>::field_type;
        static constexpr auto member_ptr = MemberPtr;

        const char *name = nullptr;     // JSON / flecs key  (required)
        const char *label = nullptr;    // human-readable display name
        const char *tooltip = nullptr;  // editor tooltip
        const char *category = nullptr; // editor group/section
        const char *widget = nullptr;   // widget hint: "color_picker", "file_path", …
        bool read_only = false;
        bool skip_flecs = false;
        bool has_range = false;
        float range_min = 0.0f;
        float range_max = 0.0f;

        [[nodiscard]] constexpr FieldDescriptor withLabel(const char *v) const
        {
            FieldDescriptor copy = *this;
            copy.label = v;
            return copy;
        }

        [[nodiscard]] constexpr FieldDescriptor withTooltip(const char *v) const
        {
            FieldDescriptor copy = *this;
            copy.tooltip = v;
            return copy;
        }

        [[nodiscard]] constexpr FieldDescriptor withCategory(const char *v) const
        {
            FieldDescriptor copy = *this;
            copy.category = v;
            return copy;
        }

        [[nodiscard]] constexpr FieldDescriptor withWidget(const char *v) const
        {
            FieldDescriptor copy = *this;
            copy.widget = v;
            return copy;
        }

        [[nodiscard]] constexpr FieldDescriptor withRange(float mn, float mx) const
        {
            FieldDescriptor copy = *this;
            copy.has_range = true;
            copy.range_min = mn;
            copy.range_max = mx;
            return copy;
        }

        [[nodiscard]] constexpr FieldDescriptor asReadOnly() const
        {
            FieldDescriptor copy = *this;
            copy.read_only = true;
            return copy;
        }

        [[nodiscard]] constexpr FieldDescriptor skipFlecs() const
        {
            FieldDescriptor copy = *this;
            copy.skip_flecs = true;
            return copy;
        }
    };

    /**
     * @brief Factory function to create a FieldDescriptor for a given member pointer.
     *
     * @tparam MemberPtr A pointer to a non-static data member of a struct/class. Example: &MyComponent::position
     * @param name The name of the field, used as the key for serialization and in the editor. Should typically match the member name.
     * @return constexpr auto A FieldDescriptor instance with the specified name and member pointer, and deduced Owner type.
     */
    template <auto MemberPtr> [[nodiscard]] constexpr auto field(const char *name)
    {
        using Owner = typename detail::MemberTraits<decltype(MemberPtr)>::owner_type;
        return FieldDescriptor<Owner, MemberPtr>{ .name = name };
    }

    /**
     * @brief Display names of an enum's values, in value order starting at 0, for the editor's "enum" widget.
     *
     * Specialize it next to the enum: `template <> struct atmo::meta::EnumNames<MyEnum> { static constexpr std::array names{ "A", "B" }; };`
     * An enum without it still gets an "enum" widget, which then shows the numbers.
     */
    template <typename E> struct EnumNames;

    template <typename E>
    concept HasEnumNames = std::is_enum_v<E> && requires { EnumNames<E>::names; };

    /**
     * @brief The widget a field of type T gets when its descriptor names none. Integer types get "int", enums "enum"
     * and types with a ComponentMeta "struct" (see make_field_info); specialize it to give a type its own widget.
     */
    template <typename T> struct DefaultWidget {
        static constexpr const char *value = nullptr;
    };

    template <> struct DefaultWidget<int> {
        static constexpr const char *value = "int";
    };

    template <> struct DefaultWidget<float> {
        static constexpr const char *value = "float";
    };

    template <> struct DefaultWidget<bool> {
        static constexpr const char *value = "bool";
    };

    /**
     * @brief A std::vector<T> gets a generic "vector" widget automatically, but only if its element type already
     * resolves to a widget of its own — vectors of unsupported/composite element types stay unsupported.
     */
    template <typename T> struct DefaultWidget<std::vector<T>> {
        static constexpr const char *value = DefaultWidget<T>::value ? "vector" : nullptr;
    };

} // namespace atmo::meta
