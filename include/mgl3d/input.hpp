#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <mgl3d/export.hpp>
#include <mgl3d/math.hpp>

namespace mgl3d {

namespace detail { class Platform; }

// ============================================================
// KeyCode — named keyboard keys (values match GLFW key codes)
// ============================================================

enum class KeyCode : std::int32_t {
    Unknown = -1,
    Space = 32,
    Apostrophe = 39,
    Comma = 44,
    Minus = 45,
    Period = 46,
    Slash = 47,
    Num0 = 48, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Semicolon = 59,
    Equal = 61,
    A = 65, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    LeftBracket = 91,
    Backslash = 92,
    RightBracket = 93,
    GraveAccent = 96,
    World1 = 161,
    World2 = 162,
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262, Left = 263, Down = 264, Up = 265,
    PageUp = 266, PageDown = 267,
    Home = 268, End = 269,
    CapsLock = 280, ScrollLock = 281, NumLock = 282,
    PrintScreen = 283, Pause = 284,
    F1 = 290, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Kp0 = 320, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9,
    KpDecimal = 330, KpDivide = 331, KpMultiply = 332,
    KpSubtract = 333, KpAdd = 334, KpEnter = 335, KpEqual = 336,
    LeftShift = 340, LeftControl = 341, LeftAlt = 342, LeftSuper = 343,
    RightShift = 344, RightControl = 345, RightAlt = 346, RightSuper = 347,
    Menu = 348,
};

// ============================================================
// MouseButton
// ============================================================

enum class MouseButton : std::int32_t {
    Left = 0, Right = 1, Middle = 2,
    Button4 = 3, Button5 = 4, Button6 = 5, Button7 = 6, Button8 = 7,
};

// ============================================================
// GamepadButton — Standard Gamepad mapping
// ============================================================

enum class GamepadButton : std::int32_t {
    A = 0, B = 1, X = 2, Y = 3,
    LeftBumper = 4, RightBumper = 5,
    Back = 6, Start = 7, Guide = 8,
    LeftThumb = 9, RightThumb = 10,
    DpadUp = 11, DpadRight = 12, DpadDown = 13, DpadLeft = 14,
};

enum class GamepadAxis : std::int32_t {
    LeftX = 0, LeftY = 1,
    RightX = 2, RightY = 3,
    LeftTrigger = 4, RightTrigger = 5,
};

// ============================================================
// TouchPhase
// ============================================================

enum class TouchPhase : std::uint8_t {
    Began, Moved, Stationary, Ended, Cancelled,
};

struct TouchContact {
    std::uint64_t id{0};
    TouchPhase phase{TouchPhase::Stationary};
    Vec2 position{};
    Vec2 delta{};
    float pressure{1.0f};
};

// ============================================================
// ActionId — named input action handle
// ============================================================

struct ActionId {
    std::uint32_t value{0};

    [[nodiscard]] constexpr bool is_valid() const noexcept { return value != 0; }
    [[nodiscard]] constexpr bool operator==(const ActionId& rhs) const noexcept = default;
    [[nodiscard]] static constexpr ActionId null() noexcept { return {0}; }
};

// ============================================================
// InputSnapshot — immutable per-tick input state
// ============================================================

class MGL3D_API InputSnapshot final {
public:
    InputSnapshot();
    ~InputSnapshot();

    InputSnapshot(const InputSnapshot&) = delete;
    InputSnapshot& operator=(const InputSnapshot&) = delete;
    InputSnapshot(InputSnapshot&&) noexcept;
    InputSnapshot& operator=(InputSnapshot&&) noexcept;

    [[nodiscard]] bool action_pressed(ActionId action) const noexcept;
    [[nodiscard]] bool action_held(ActionId action) const noexcept;
    [[nodiscard]] bool action_released(ActionId action) const noexcept;
    [[nodiscard]] float action_analog(ActionId action) const noexcept;

    [[nodiscard]] bool key_pressed(KeyCode key) const noexcept;
    [[nodiscard]] bool key_held(KeyCode key) const noexcept;
    [[nodiscard]] bool key_released(KeyCode key) const noexcept;

    [[nodiscard]] bool mouse_button_pressed(MouseButton button) const noexcept;
    [[nodiscard]] bool mouse_button_held(MouseButton button) const noexcept;
    [[nodiscard]] bool mouse_button_released(MouseButton button) const noexcept;
    [[nodiscard]] Vec2 mouse_position() const noexcept;
    [[nodiscard]] Vec2 mouse_delta() const noexcept;
    [[nodiscard]] float scroll_x() const noexcept;
    [[nodiscard]] float scroll_y() const noexcept;

    [[nodiscard]] bool gamepad_button_pressed(GamepadButton button, int gamepad_index = 0) const noexcept;
    [[nodiscard]] bool gamepad_button_held(GamepadButton button, int gamepad_index = 0) const noexcept;
    [[nodiscard]] bool gamepad_button_released(GamepadButton button, int gamepad_index = 0) const noexcept;
    [[nodiscard]] float gamepad_axis(GamepadAxis axis, int gamepad_index = 0) const noexcept;
    [[nodiscard]] bool gamepad_connected(int gamepad_index = 0) const noexcept;

    [[nodiscard]] std::span<const TouchContact> touches() const noexcept;
    [[nodiscard]] std::string_view text_input() const noexcept;
    [[nodiscard]] std::uint64_t tick_index() const noexcept;

    struct Impl;

private:
    friend class InputSystem;
    std::unique_ptr<Impl> impl_;
};

// ============================================================
// InputSystem — collects events and produces per-tick snapshots
// ============================================================

class MGL3D_API InputSystem final {
public:
    InputSystem();
    ~InputSystem();

    InputSystem(const InputSystem&) = delete;
    InputSystem& operator=(const InputSystem&) = delete;

    [[nodiscard]] ActionId action(std::string_view name);

    void bind(ActionId action_id, KeyCode key);
    void bind(ActionId action_id, MouseButton button);
    void bind(ActionId action_id, GamepadButton button, int gamepad_index = 0);
    void bind(ActionId action_id, GamepadAxis axis, float threshold = 0.5f);
    void clear_bindings(ActionId action_id);

    void set_gamepad_dead_zone(float radius) noexcept;

    [[nodiscard]] const InputSnapshot& current_snapshot() const noexcept;

    struct Impl;

private:
    friend class Engine;
    friend class detail::Platform;

    // Called by Engine at each fixed-tick boundary.
    void produce_snapshot(std::uint64_t tick_index);

    // Called by Platform event callbacks.
    void on_key(int key_code, bool pressed) noexcept;
    void on_mouse_button(int button, bool pressed) noexcept;
    void on_mouse_move(float x, float y) noexcept;
    void on_scroll(float dx, float dy) noexcept;
    void on_char(std::uint32_t codepoint);
    void on_touch(const TouchContact& contact);
    void update_gamepad(int index, bool connected,
                        const bool* buttons, int btn_count,
                        const float* axes, int axis_count) noexcept;
    void clear_held_state() noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
