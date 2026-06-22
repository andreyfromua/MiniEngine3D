#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/input.hpp>

using namespace mgl3d;

// ============================================================
// KeyCode enum values must match GLFW
// ============================================================

TEST_CASE("KeyCode values match expected GLFW mapping") {
    CHECK(static_cast<int>(KeyCode::Space)  == 32);
    CHECK(static_cast<int>(KeyCode::A)      == 65);
    CHECK(static_cast<int>(KeyCode::Z)      == 90);
    CHECK(static_cast<int>(KeyCode::Escape) == 256);
    CHECK(static_cast<int>(KeyCode::Enter)  == 257);
    CHECK(static_cast<int>(KeyCode::Tab)    == 258);
}

// ============================================================
// MouseButton enum
// ============================================================

TEST_CASE("MouseButton enum values are distinct") {
    CHECK(MouseButton::Left   != MouseButton::Right);
    CHECK(MouseButton::Right  != MouseButton::Middle);
    CHECK(MouseButton::Left   != MouseButton::Middle);
}

// ============================================================
// GamepadButton enum
// ============================================================

TEST_CASE("GamepadButton A=0 and DpadLeft=14") {
    CHECK(static_cast<int>(GamepadButton::A)        == 0);
    CHECK(static_cast<int>(GamepadButton::DpadLeft) == 14);
}

// ============================================================
// GamepadAxis enum
// ============================================================

TEST_CASE("GamepadAxis LeftX=0 and RightTrigger=5") {
    CHECK(static_cast<int>(GamepadAxis::LeftX)        == 0);
    CHECK(static_cast<int>(GamepadAxis::RightTrigger) == 5);
}

// ============================================================
// ActionId
// ============================================================

TEST_CASE("ActionId null is not valid") {
    ActionId id = ActionId::null();
    CHECK(!id.is_valid());
}

TEST_CASE("ActionId equality") {
    ActionId a{1};
    ActionId b{1};
    ActionId c{2};
    CHECK(a == b);
    CHECK(a != c);
}

// ============================================================
// TouchPhase enum
// ============================================================

TEST_CASE("TouchPhase enum values are distinct") {
    CHECK(TouchPhase::Began    != TouchPhase::Moved);
    CHECK(TouchPhase::Moved    != TouchPhase::Ended);
    CHECK(TouchPhase::Ended    != TouchPhase::Cancelled);
}

// ============================================================
// TouchContact struct
// ============================================================

TEST_CASE("TouchContact stores id and position") {
    TouchContact tc{};
    tc.id       = 42;
    tc.position = {320.0f, 240.0f};
    tc.phase    = TouchPhase::Moved;
    CHECK(tc.id == 42);
    CHECK(tc.position.x == 320.0f);
    CHECK(tc.position.y == 240.0f);
    CHECK(tc.phase == TouchPhase::Moved);
}

// ============================================================
// InputSystem / InputSnapshot construction
// ============================================================

TEST_CASE("InputSystem constructs without throwing") {
    CHECK_NOTHROW(InputSystem sys{});
}

TEST_CASE("InputSnapshot constructs without throwing") {
    CHECK_NOTHROW(InputSnapshot snap{});
}

TEST_CASE("InputSnapshot initial state: no keys pressed") {
    InputSnapshot snap{};
    CHECK(!snap.key_pressed(KeyCode::Space));
    CHECK(!snap.key_held(KeyCode::Space));
    CHECK(!snap.key_released(KeyCode::Space));
}

TEST_CASE("InputSnapshot initial state: no mouse buttons pressed") {
    InputSnapshot snap{};
    CHECK(!snap.mouse_button_pressed(MouseButton::Left));
    CHECK(!snap.mouse_button_held(MouseButton::Left));
    CHECK(!snap.mouse_button_released(MouseButton::Left));
}

TEST_CASE("InputSnapshot initial state: mouse delta is zero") {
    InputSnapshot snap{};
    auto delta = snap.mouse_delta();
    CHECK(delta.x == 0.0f);
    CHECK(delta.y == 0.0f);
}

TEST_CASE("InputSnapshot initial state: scroll delta is zero") {
    InputSnapshot snap{};
    CHECK(snap.scroll_x() == 0.0f);
    CHECK(snap.scroll_y() == 0.0f);
}

TEST_CASE("InputSnapshot initial state: no touch contacts") {
    InputSnapshot snap{};
    CHECK(snap.touches().empty());
}

TEST_CASE("InputSnapshot initial state: typed text is empty") {
    InputSnapshot snap{};
    CHECK(snap.text_input().empty());
}

// ============================================================
// InputSystem action registration
// ============================================================

TEST_CASE("InputSystem: action() returns valid ActionId for new name") {
    InputSystem sys{};
    ActionId id = sys.action("jump");
    CHECK(id.is_valid());
}

TEST_CASE("InputSystem: action() returns same id for same name") {
    InputSystem sys{};
    ActionId a = sys.action("fire");
    ActionId b = sys.action("fire");
    CHECK(a == b);
}

TEST_CASE("InputSystem: action() returns different ids for different names") {
    InputSystem sys{};
    ActionId a = sys.action("run");
    ActionId b = sys.action("jump");
    CHECK(a != b);
}

TEST_CASE("InputSystem: bind key then action is unset in initial snapshot") {
    InputSystem sys{};
    ActionId jump = sys.action("jump");
    sys.bind(jump, KeyCode::Space);

    // No input events fed — snapshot should show no action
    const InputSnapshot& snap = sys.current_snapshot();
    CHECK(!snap.action_pressed(jump));
    CHECK(!snap.action_held(jump));
}

// ============================================================
// Dead zone
// ============================================================

TEST_CASE("InputSystem: set_gamepad_dead_zone accepts valid values") {
    InputSystem sys{};
    CHECK_NOTHROW(sys.set_gamepad_dead_zone(0.0f));
    CHECK_NOTHROW(sys.set_gamepad_dead_zone(0.15f));
    CHECK_NOTHROW(sys.set_gamepad_dead_zone(1.0f));
}
