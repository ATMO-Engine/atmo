#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "SDL3/SDL_events.h"
#include "core/input/input_manager.hpp"

using atmo::core::InputManager;

namespace
{
    void Wheel(float x, float y)
    {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.x = x;
        event.wheel.y = y;
        InputManager::ProcessEvent(event, 1.0f / 60.0f);
    }
} // namespace

TEST_CASE("Wheel events add up within a frame and can be consumed", "[input][scroll]")
{
    static const bool registered = [] {
        InputManager::AddInput("test_scroll_consume", new InputManager::MouseScrollEvent(), true);
        return true;
    }();
    REQUIRE(registered);

    InputManager::Tick();
    Wheel(0.0f, 1.0f);
    Wheel(0.25f, 0.5f);
    const auto [delta, delta_time] = InputManager::GetScrollDelta("test_scroll_consume");
    CHECK(delta.x == Catch::Approx(0.25f));
    CHECK(delta.y == Catch::Approx(1.5f));

    InputManager::ConsumeScroll("test_scroll_consume");
    const auto consumed = InputManager::GetScrollDelta("test_scroll_consume").first;
    CHECK(consumed.x == 0.0f);
    CHECK(consumed.y == 0.0f);

    Wheel(0.0f, -1.0f);
    CHECK(InputManager::GetScrollDelta("test_scroll_consume").first.y == Catch::Approx(-1.0f));
    InputManager::Tick();
    CHECK(InputManager::GetScrollDelta("test_scroll_consume").first.y == 0.0f);
}

TEST_CASE("Pinch updates multiply within a frame and can be consumed", "[input][scroll]")
{
    static const bool registered = [] {
        InputManager::AddInput("test_pinch_consume", new InputManager::PinchEvent(), true);
        return true;
    }();
    REQUIRE(registered);

    InputManager::Tick();
    CHECK(InputManager::GetPinchScale("test_pinch_consume") == 0.0f);

    for (const float scale : { 1.1f, 1.2f }) {
        SDL_Event event{};
        event.type = SDL_EVENT_PINCH_UPDATE;
        event.pinch.scale = scale;
        InputManager::ProcessEvent(event, 1.0f / 60.0f);
    }
    CHECK(InputManager::GetPinchScale("test_pinch_consume") == Catch::Approx(1.32f));

    InputManager::ConsumePinch("test_pinch_consume");
    CHECK(InputManager::GetPinchScale("test_pinch_consume") == 0.0f);
    InputManager::Tick();
}
