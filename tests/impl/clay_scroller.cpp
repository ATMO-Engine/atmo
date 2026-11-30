#include <cstdlib>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "clay.h"
#include "impl/clay_scroller.hpp"

namespace
{
    class ScrollLayout
    {
    public:
        ScrollLayout()
        {
            const std::uint32_t size = Clay_MinMemorySize();
            m_memory = std::malloc(size);
            m_previous = Clay_GetCurrentContext();
            Clay_Initialize(Clay_CreateArenaWithCapacityAndMemory(size, m_memory), { 200.0f, 200.0f }, {});
            frame({ 0.0f, 0.0f });
            frame({ 0.0f, 0.0f });
        }

        ~ScrollLayout()
        {
            Clay_SetCurrentContext(m_previous);
            std::free(m_memory);
        }

        ScrollLayout(const ScrollLayout &) = delete;
        ScrollLayout &operator=(const ScrollLayout &) = delete;

        bool frame(Clay_Vector2 wheel, float delta_time = 1.0f / 60.0f, bool shift = false)
        {
            Clay_SetPointerState(pointer, false);
            const bool taken = scroller.update(wheel, shift, delta_time);

            Clay_BeginLayout();
            Open({ .id = CLAY_ID("Root"), .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) } } });
            OpenClip(CLAY_ID("Outer"), 100.0f, 100.0f, true, false);
            OpenClip(CLAY_ID("Inner"), 100.0f, 50.0f, true, true);
            Open({ .id = CLAY_ID("InnerContent"), .layout = { .sizing = { CLAY_SIZING_FIXED(300), CLAY_SIZING_FIXED(200) } } });
            Clay__CloseElement();
            Clay__CloseElement();
            Open({ .id = CLAY_ID("Filler"), .layout = { .sizing = { CLAY_SIZING_FIXED(100), CLAY_SIZING_FIXED(250) } } });
            Clay__CloseElement();
            Clay__CloseElement();
            Clay__CloseElement();
            Clay_EndLayout();
            return taken;
        }

        void settle()
        {
            for (int i = 0; i < 120; ++i) frame({ 0.0f, 0.0f });
        }

        static Clay_Vector2 Offset(Clay_ElementId id)
        {
            const Clay_ScrollContainerData data = Clay_GetScrollContainerData(id);
            REQUIRE(data.found);
            return *data.scrollPosition;
        }

        Clay_Vector2 pointer{ 50.0f, 25.0f };
        atmo::impl::ClayScroller scroller;

    private:
        static void Open(const Clay_ElementDeclaration &declaration)
        {
            Clay__OpenElement();
            Clay__ConfigureOpenElement(declaration);
        }

        static void OpenClip(Clay_ElementId id, float width, float height, bool vertical, bool horizontal)
        {
            Clay__OpenElement();
            Clay__ConfigureOpenElement(
                {
                    .id = id,
                    .layout = { .sizing = { CLAY_SIZING_FIXED(width), CLAY_SIZING_FIXED(height) }, .layoutDirection = CLAY_TOP_TO_BOTTOM },
                    .clip = { .horizontal = horizontal, .vertical = vertical, .childOffset = Clay_GetScrollOffset() },
                });
        }

        void *m_memory = nullptr;
        Clay_Context *m_previous = nullptr;
    };
} // namespace

TEST_CASE("A wheel notch scrolls the innermost container smoothly", "[ui][scroll]")
{
    ScrollLayout layout;

    layout.frame({ 0.0f, -1.0f });
    const float first = ScrollLayout::Offset(CLAY_ID("Inner")).y;
    CHECK(first < 0.0f);
    CHECK(first > -atmo::impl::ClayScroller::wheel_step);
    CHECK(layout.scroller.isAnimating());

    layout.settle();
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == Catch::Approx(-atmo::impl::ClayScroller::wheel_step));
    CHECK(ScrollLayout::Offset(CLAY_ID("Outer")).y == 0.0f);
    CHECK_FALSE(layout.scroller.isAnimating());
}

TEST_CASE("Wheel scrolling stops at the end of the content and does not pass to the parent", "[ui][scroll]")
{
    ScrollLayout layout;

    layout.frame({ 0.0f, -20.0f });
    layout.settle();
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == Catch::Approx(-150.0f));

    layout.frame({ 0.0f, -1.0f });
    layout.settle();
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == Catch::Approx(-150.0f));
    CHECK(ScrollLayout::Offset(CLAY_ID("Outer")).y == 0.0f);

    layout.frame({ 0.0f, 20.0f });
    layout.settle();
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == 0.0f);
}

TEST_CASE("Wheel input goes to the container under the pointer", "[ui][scroll]")
{
    ScrollLayout layout;
    layout.pointer = { 50.0f, 80.0f };

    layout.frame({ 0.0f, -1.0f });
    layout.settle();
    CHECK(ScrollLayout::Offset(CLAY_ID("Outer")).y == Catch::Approx(-atmo::impl::ClayScroller::wheel_step));
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == 0.0f);
}

TEST_CASE("Trackpad deltas scroll immediately and by smaller steps", "[ui][scroll]")
{
    ScrollLayout layout;

    layout.frame({ 0.0f, -0.5f });
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == Catch::Approx(-0.5f * atmo::impl::ClayScroller::precise_step));

    layout.frame({ 0.0f, -2.0f });
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == Catch::Approx(-2.5f * atmo::impl::ClayScroller::precise_step));
}

TEST_CASE("Shift turns vertical wheel input into horizontal scrolling", "[ui][scroll]")
{
    ScrollLayout layout;

    layout.frame({ 0.0f, -1.0f }, 1.0f / 60.0f, true);
    layout.settle();
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).x == Catch::Approx(-atmo::impl::ClayScroller::wheel_step));
    CHECK(ScrollLayout::Offset(CLAY_ID("Inner")).y == 0.0f);
}

TEST_CASE("The scroller reports whether a container took the wheel", "[ui][scroll]")
{
    ScrollLayout layout;

    CHECK(layout.frame({ 0.0f, -1.0f }));
    CHECK_FALSE(layout.frame({ 0.0f, 0.0f }));

    layout.frame({ 0.0f, -20.0f });
    layout.settle();
    CHECK(layout.frame({ 0.0f, -1.0f }));

    layout.pointer = { 150.0f, 150.0f };
    CHECK_FALSE(layout.frame({ 0.0f, -1.0f }));
}
