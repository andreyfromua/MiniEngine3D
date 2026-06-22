#include "platform/input.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include <mgl3d/input.hpp>

namespace mgl3d {

// ============================================================
// Constants
// ============================================================

static constexpr std::size_t k_key_count = 349;
static constexpr std::size_t k_mouse_button_count = 8;
static constexpr std::size_t k_gamepad_count = 4;
static constexpr std::size_t k_gamepad_button_count = 15;
static constexpr std::size_t k_gamepad_axis_count = 6;
static constexpr std::size_t k_no_idx = std::numeric_limits<std::size_t>::max();

// ============================================================
// InputSnapshot::Impl
// ============================================================

struct KeyState { bool pressed{false}; bool held{false}; bool released{false}; };
struct MouseButtonState { bool pressed{false}; bool held{false}; bool released{false}; };
struct GamepadSnap {
    bool connected{false};
    std::array<bool, k_gamepad_button_count> pressed{};
    std::array<bool, k_gamepad_button_count> held{};
    std::array<bool, k_gamepad_button_count> released{};
    std::array<float, k_gamepad_axis_count> axes{};
};

struct InputSnapshot::Impl {
    std::uint64_t tick_index{0};
    std::array<KeyState, k_key_count> keys{};
    std::array<MouseButtonState, k_mouse_button_count> mouse_buttons{};
    Vec2 mouse_position{};
    Vec2 mouse_delta{};
    float scroll_x{0.0f};
    float scroll_y{0.0f};
    std::array<GamepadSnap, k_gamepad_count> gamepads{};
    std::vector<TouchContact> touches{};
    std::string text{};

    struct ActionState {
        float analog{0.0f};
        bool pressed{false};
        bool held{false};
        bool released{false};
    };
    std::unordered_map<std::uint32_t, ActionState> actions{};
};

InputSnapshot::InputSnapshot() : impl_(std::make_unique<Impl>()) {}
InputSnapshot::~InputSnapshot() = default;
InputSnapshot::InputSnapshot(InputSnapshot&&) noexcept = default;
InputSnapshot& InputSnapshot::operator=(InputSnapshot&&) noexcept = default;

static std::size_t key_idx(KeyCode key) noexcept {
    const int i = static_cast<int>(key);
    return (i >= 0 && static_cast<std::size_t>(i) < k_key_count) ? static_cast<std::size_t>(i) : k_no_idx;
}
static std::size_t mb_idx(MouseButton b) noexcept {
    const int i = static_cast<int>(b);
    return (i >= 0 && static_cast<std::size_t>(i) < k_mouse_button_count) ? static_cast<std::size_t>(i) : k_no_idx;
}
static std::size_t gp_idx(int i) noexcept {
    return (i >= 0 && static_cast<std::size_t>(i) < k_gamepad_count) ? static_cast<std::size_t>(i) : k_no_idx;
}
static std::size_t gpb_idx(GamepadButton b) noexcept {
    const int i = static_cast<int>(b);
    return (i >= 0 && static_cast<std::size_t>(i) < k_gamepad_button_count) ? static_cast<std::size_t>(i) : k_no_idx;
}
static std::size_t gpa_idx(GamepadAxis a) noexcept {
    const int i = static_cast<int>(a);
    return (i >= 0 && static_cast<std::size_t>(i) < k_gamepad_axis_count) ? static_cast<std::size_t>(i) : k_no_idx;
}

bool InputSnapshot::action_pressed(ActionId action) const noexcept {
    auto it = impl_->actions.find(action.value);
    return it != impl_->actions.end() && it->second.pressed;
}
bool InputSnapshot::action_held(ActionId action) const noexcept {
    auto it = impl_->actions.find(action.value);
    return it != impl_->actions.end() && it->second.held;
}
bool InputSnapshot::action_released(ActionId action) const noexcept {
    auto it = impl_->actions.find(action.value);
    return it != impl_->actions.end() && it->second.released;
}
float InputSnapshot::action_analog(ActionId action) const noexcept {
    auto it = impl_->actions.find(action.value);
    return it != impl_->actions.end() ? it->second.analog : 0.0f;
}

bool InputSnapshot::key_pressed(KeyCode key) const noexcept {
    const std::size_t i = key_idx(key);
    return i != k_no_idx && impl_->keys[i].pressed;
}
bool InputSnapshot::key_held(KeyCode key) const noexcept {
    const std::size_t i = key_idx(key);
    return i != k_no_idx && impl_->keys[i].held;
}
bool InputSnapshot::key_released(KeyCode key) const noexcept {
    const std::size_t i = key_idx(key);
    return i != k_no_idx && impl_->keys[i].released;
}

bool InputSnapshot::mouse_button_pressed(MouseButton button) const noexcept {
    const std::size_t i = mb_idx(button);
    return i != k_no_idx && impl_->mouse_buttons[i].pressed;
}
bool InputSnapshot::mouse_button_held(MouseButton button) const noexcept {
    const std::size_t i = mb_idx(button);
    return i != k_no_idx && impl_->mouse_buttons[i].held;
}
bool InputSnapshot::mouse_button_released(MouseButton button) const noexcept {
    const std::size_t i = mb_idx(button);
    return i != k_no_idx && impl_->mouse_buttons[i].released;
}
Vec2 InputSnapshot::mouse_position() const noexcept { return impl_->mouse_position; }
Vec2 InputSnapshot::mouse_delta() const noexcept { return impl_->mouse_delta; }
float InputSnapshot::scroll_x() const noexcept { return impl_->scroll_x; }
float InputSnapshot::scroll_y() const noexcept { return impl_->scroll_y; }

bool InputSnapshot::gamepad_button_pressed(GamepadButton b, int gi) const noexcept {
    const std::size_t g = gp_idx(gi), bi = gpb_idx(b);
    return g != k_no_idx && bi != k_no_idx && impl_->gamepads[g].pressed[bi];
}
bool InputSnapshot::gamepad_button_held(GamepadButton b, int gi) const noexcept {
    const std::size_t g = gp_idx(gi), bi = gpb_idx(b);
    return g != k_no_idx && bi != k_no_idx && impl_->gamepads[g].held[bi];
}
bool InputSnapshot::gamepad_button_released(GamepadButton b, int gi) const noexcept {
    const std::size_t g = gp_idx(gi), bi = gpb_idx(b);
    return g != k_no_idx && bi != k_no_idx && impl_->gamepads[g].released[bi];
}
float InputSnapshot::gamepad_axis(GamepadAxis a, int gi) const noexcept {
    const std::size_t g = gp_idx(gi), ai = gpa_idx(a);
    return (g != k_no_idx && ai != k_no_idx) ? impl_->gamepads[g].axes[ai] : 0.0f;
}
bool InputSnapshot::gamepad_connected(int gi) const noexcept {
    const std::size_t g = gp_idx(gi);
    return g != k_no_idx && impl_->gamepads[g].connected;
}
std::span<const TouchContact> InputSnapshot::touches() const noexcept {
    return {impl_->touches.data(), impl_->touches.size()};
}
std::string_view InputSnapshot::text_input() const noexcept { return impl_->text; }
std::uint64_t InputSnapshot::tick_index() const noexcept { return impl_->tick_index; }


// ============================================================
// InputSystem::Impl
// ============================================================

struct ActionBinding {
    enum class Type : std::uint8_t { Key, MouseButton, GamepadButton, GamepadAxis };
    Type type{Type::Key};
    int code{0};
    int gamepad{0};
    float threshold{0.5f};
};

struct NamedAction {
    std::string name;
    std::uint32_t id{0};
    std::vector<ActionBinding> bindings;
};

struct RawAccumulator {
    // Key: -1=no event, 0=released, 1=pressed (last event per key wins)
    std::array<int8_t, k_key_count> key_events{};
    std::array<int8_t, k_mouse_button_count> mouse_events{};
    Vec2 mouse_position{};
    Vec2 prev_mouse_position{};
    bool mouse_position_valid{false};
    float scroll_x{0.0f};
    float scroll_y{0.0f};

    // Gamepad (latest polled state)
    bool gamepad_connected[k_gamepad_count]{};
    std::array<bool, k_gamepad_button_count> gamepad_buttons[k_gamepad_count]{};
    std::array<float, k_gamepad_axis_count> gamepad_axes[k_gamepad_count]{};

    std::vector<TouchContact> touches;
    std::string text;

    void reset() {
        key_events.fill(-1);
        mouse_events.fill(-1);
        scroll_x = 0.0f;
        scroll_y = 0.0f;
        prev_mouse_position = mouse_position;
        touches.clear();
        text.clear();
    }
};

struct InputSystem::Impl {
    std::vector<NamedAction> actions;
    std::uint32_t next_action_id{1};
    float dead_zone{0.1f};

    RawAccumulator raw{};

    // Previous held state (used to compute pressed/released)
    std::array<bool, k_key_count> keys_held{};
    std::array<bool, k_mouse_button_count> mouse_held{};
    std::array<bool, k_gamepad_button_count> gamepad_held[k_gamepad_count]{};

    InputSnapshot current{};

    Impl() { raw.key_events.fill(-1); raw.mouse_events.fill(-1); }
};


InputSystem::InputSystem() : impl_(std::make_unique<Impl>()) {}
InputSystem::~InputSystem() = default;

ActionId InputSystem::action(std::string_view name) {
    for (const auto& a : impl_->actions) {
        if (a.name == name) { return {a.id}; }
    }
    NamedAction na;
    na.name = std::string(name);
    na.id = impl_->next_action_id++;
    impl_->actions.push_back(std::move(na));
    return {impl_->actions.back().id};
}

void InputSystem::bind(ActionId id, KeyCode key) {
    if (!id.is_valid()) { return; }
    for (auto& a : impl_->actions) {
        if (a.id == id.value) {
            ActionBinding b; b.type = ActionBinding::Type::Key;
            b.code = static_cast<int>(key); a.bindings.push_back(b); return;
        }
    }
}
void InputSystem::bind(ActionId id, MouseButton button) {
    if (!id.is_valid()) { return; }
    for (auto& a : impl_->actions) {
        if (a.id == id.value) {
            ActionBinding b; b.type = ActionBinding::Type::MouseButton;
            b.code = static_cast<int>(button); a.bindings.push_back(b); return;
        }
    }
}
void InputSystem::bind(ActionId id, GamepadButton button, int gamepad_index) {
    if (!id.is_valid()) { return; }
    for (auto& a : impl_->actions) {
        if (a.id == id.value) {
            ActionBinding b; b.type = ActionBinding::Type::GamepadButton;
            b.code = static_cast<int>(button); b.gamepad = gamepad_index;
            a.bindings.push_back(b); return;
        }
    }
}
void InputSystem::bind(ActionId id, GamepadAxis axis, float threshold) {
    if (!id.is_valid()) { return; }
    for (auto& a : impl_->actions) {
        if (a.id == id.value) {
            ActionBinding b; b.type = ActionBinding::Type::GamepadAxis;
            b.code = static_cast<int>(axis); b.threshold = threshold;
            a.bindings.push_back(b); return;
        }
    }
}
void InputSystem::clear_bindings(ActionId id) {
    if (!id.is_valid()) { return; }
    for (auto& a : impl_->actions) {
        if (a.id == id.value) { a.bindings.clear(); return; }
    }
}
void InputSystem::set_gamepad_dead_zone(float radius) noexcept {
    impl_->dead_zone = clamp(radius, 0.0f, 1.0f);
}
const InputSnapshot& InputSystem::current_snapshot() const noexcept {
    return impl_->current;
}

// ---- Platform event callbacks (private methods) ----

void InputSystem::on_key(int key_code, bool pressed) noexcept {
    if (key_code >= 0 && static_cast<std::size_t>(key_code) < k_key_count) {
        impl_->raw.key_events[static_cast<std::size_t>(key_code)] = pressed ? int8_t{1} : int8_t{0};
    }
}
void InputSystem::on_mouse_button(int button, bool pressed) noexcept {
    if (button >= 0 && static_cast<std::size_t>(button) < k_mouse_button_count) {
        impl_->raw.mouse_events[static_cast<std::size_t>(button)] = pressed ? int8_t{1} : int8_t{0};
    }
}
void InputSystem::on_mouse_move(float x, float y) noexcept {
    if (!impl_->raw.mouse_position_valid) {
        impl_->raw.prev_mouse_position = {x, y};
        impl_->raw.mouse_position_valid = true;
    }
    impl_->raw.mouse_position = {x, y};
}
void InputSystem::on_scroll(float dx, float dy) noexcept {
    impl_->raw.scroll_x += dx;
    impl_->raw.scroll_y += dy;
}
void InputSystem::on_char(std::uint32_t codepoint) {
    auto& text = impl_->raw.text;
    if (codepoint < 0x80) {
        text += static_cast<char>(codepoint);
    } else if (codepoint < 0x800) {
        text += static_cast<char>(0xC0 | (codepoint >> 6));
        text += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else if (codepoint < 0x10000) {
        text += static_cast<char>(0xE0 | (codepoint >> 12));
        text += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else {
        text += static_cast<char>(0xF0 | (codepoint >> 18));
        text += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        text += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
}
void InputSystem::on_touch(const TouchContact& contact) {
    for (auto& t : impl_->raw.touches) {
        if (t.id == contact.id) { t = contact; return; }
    }
    impl_->raw.touches.push_back(contact);
}
void InputSystem::update_gamepad(
    int index, bool connected,
    const bool* buttons, int btn_count,
    const float* axes, int axis_count
) noexcept {
    const std::size_t g = gp_idx(index);
    if (g == k_no_idx) { return; }
    impl_->raw.gamepad_connected[g] = connected;
    const std::size_t nb = std::min(static_cast<std::size_t>(btn_count), k_gamepad_button_count);
    for (std::size_t b = 0; b < nb; ++b) {
        impl_->raw.gamepad_buttons[g][b] = buttons[b];
    }
    const std::size_t na = std::min(static_cast<std::size_t>(axis_count), k_gamepad_axis_count);
    for (std::size_t a = 0; a < na; ++a) {
        impl_->raw.gamepad_axes[g][a] = axes[a];
    }
}
void InputSystem::clear_held_state() noexcept {
    impl_->keys_held.fill(false);
    impl_->mouse_held.fill(false);
    for (auto& g : impl_->gamepad_held) { g.fill(false); }
    impl_->raw.key_events.fill(-1);
    impl_->raw.mouse_events.fill(-1);
}

// ---- Snapshot production (called by Engine) ----

void InputSystem::produce_snapshot(std::uint64_t tick_index) {
    auto& snap = *impl_->current.impl_;
    snap.tick_index = tick_index;

    // Keyboard
    for (std::size_t i = 0; i < k_key_count; ++i) {
        const int8_t ev = impl_->raw.key_events[i];
        bool& held = impl_->keys_held[i];
        auto& ks = snap.keys[i];
        if (ev == 1) {
            ks.pressed = !held;
            ks.held = true;
            ks.released = false;
            held = true;
        } else if (ev == 0) {
            ks.pressed = false;
            ks.held = false;
            ks.released = held;
            held = false;
        } else {
            ks.pressed = false;
            ks.held = held;
            ks.released = false;
        }
    }

    // Mouse buttons
    for (std::size_t i = 0; i < k_mouse_button_count; ++i) {
        const int8_t ev = impl_->raw.mouse_events[i];
        bool& held = impl_->mouse_held[i];
        auto& ms = snap.mouse_buttons[i];
        if (ev == 1) { ms = {!held, true, false}; held = true; }
        else if (ev == 0) { ms = {false, false, held}; held = false; }
        else { ms = {false, held, false}; }
    }

    snap.mouse_position = impl_->raw.mouse_position;
    snap.mouse_delta = impl_->raw.mouse_position_valid
        ? impl_->raw.mouse_position - impl_->raw.prev_mouse_position
        : Vec2{};
    snap.scroll_x = impl_->raw.scroll_x;
    snap.scroll_y = impl_->raw.scroll_y;

    // Gamepads
    const float dz = impl_->dead_zone;
    for (std::size_t g = 0; g < k_gamepad_count; ++g) {
        auto& gs = snap.gamepads[g];
        gs.connected = impl_->raw.gamepad_connected[g];
        for (std::size_t b = 0; b < k_gamepad_button_count; ++b) {
            const bool cur = impl_->raw.gamepad_buttons[g][b];
            bool& held = impl_->gamepad_held[g][b];
            gs.pressed[b] = cur && !held;
            gs.held[b] = cur;
            gs.released[b] = !cur && held;
            held = cur;
        }
        for (std::size_t a = 0; a < k_gamepad_axis_count; ++a) {
            float v = impl_->raw.gamepad_axes[g][a];
            if (v > -dz && v < dz) { v = 0.0f; }
            gs.axes[a] = v;
        }
    }

    snap.touches = impl_->raw.touches;
    snap.text = impl_->raw.text;

    // Named actions
    snap.actions.clear();
    for (const auto& na : impl_->actions) {
        InputSnapshot::Impl::ActionState as;
        bool prev_held = false;

        for (const auto& binding : na.bindings) {
            bool cur_digital = false;
            float cur_analog = 0.0f;

            if (binding.type == ActionBinding::Type::Key) {
                const int ki_raw = binding.code;
                if (ki_raw >= 0 && static_cast<std::size_t>(ki_raw) < k_key_count) {
                    const std::size_t ki = static_cast<std::size_t>(ki_raw);
                    cur_digital = snap.keys[ki].held;
                    prev_held = impl_->keys_held[ki];
                    cur_analog = cur_digital ? 1.0f : 0.0f;
                }
            } else if (binding.type == ActionBinding::Type::MouseButton) {
                const int mi_raw = binding.code;
                if (mi_raw >= 0 && static_cast<std::size_t>(mi_raw) < k_mouse_button_count) {
                    const std::size_t mi = static_cast<std::size_t>(mi_raw);
                    cur_digital = snap.mouse_buttons[mi].held;
                    cur_analog = cur_digital ? 1.0f : 0.0f;
                }
            } else if (binding.type == ActionBinding::Type::GamepadButton) {
                const std::size_t g = gp_idx(binding.gamepad);
                const std::size_t b = gpb_idx(static_cast<GamepadButton>(binding.code));
                if (g != k_no_idx && b != k_no_idx) {
                    cur_digital = snap.gamepads[g].held[b];
                    cur_analog = cur_digital ? 1.0f : 0.0f;
                }
            } else if (binding.type == ActionBinding::Type::GamepadAxis) {
                const std::size_t g = gp_idx(binding.gamepad);
                const std::size_t a = gpa_idx(static_cast<GamepadAxis>(binding.code));
                if (g != k_no_idx && a != k_no_idx) {
                    cur_analog = snap.gamepads[g].axes[a];
                    cur_digital = std::abs(cur_analog) >= binding.threshold;
                }
            }

            if (cur_analog > as.analog) { as.analog = cur_analog; }
            if (cur_digital && !as.held) { as.pressed = true; }
            as.held = as.held || cur_digital;
        }
        as.released = !as.held && prev_held;
        snap.actions[na.id] = as;
    }

    impl_->raw.reset();
}

}  // namespace mgl3d
