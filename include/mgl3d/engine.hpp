#pragma once

#include <cstdint>
#include <vector>
#include <memory>
#include <string>

#include <mgl3d/animation.hpp>
#include <mgl3d/application.hpp>
#include <mgl3d/asset.hpp>
#include <mgl3d/audio.hpp>
#include <mgl3d/collision.hpp>
#include <mgl3d/curve.hpp>
#include <mgl3d/export.hpp>
#include <mgl3d/file.hpp>
#include <mgl3d/input.hpp>
#include <mgl3d/log.hpp>
#include <mgl3d/math.hpp>
#include <mgl3d/particle.hpp>
#include <mgl3d/path.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/scene.hpp>
#include <mgl3d/status.hpp>
#include <mgl3d/storage.hpp>
#include <mgl3d/ui.hpp>
#include <mgl3d/update_group.hpp>

namespace mgl3d {

class Engine;  // forward declaration for EngineServices

// ============================================================
// ClearColor — default clear color for the primary view
// ============================================================

struct ClearColor final {
    float red{0.035F};
    float green{0.055F};
    float blue{0.09F};
    float alpha{1.0F};
};

// ============================================================
// EngineConfig — supplied to Engine::initialize()
// ============================================================

struct EngineConfig final {
    std::string application_name{"MGL3D Application"};
    int display_width{1280};
    int display_height{720};
    double fixed_step_seconds{1.0 / 60.0};
    std::uint32_t maximum_catch_up_steps{5};
    std::uint64_t maximum_frames{0};
    bool window_visible{true};
    bool vertical_sync{true};
    bool audio_enabled{true};
    bool debug_services_enabled{true};
    ClearColor clear_color{};
    Logger* logger{nullptr};
};

// ============================================================
// EngineState — observable lifecycle state
// ============================================================

enum class EngineState {
    Uninitialized,
    Initializing,
    Ready,
    Running,
    Suspended,
    ShuttingDown,
    Terminated,
    Failed,
};

// ============================================================
// EngineServices — services the application accesses via
// the reference delivered to on_initialize / on_fixed_update.
// ============================================================

class MGL3D_API EngineServices final {
public:
    EngineServices(const EngineServices&) = delete;
    EngineServices& operator=(const EngineServices&) = delete;

    // -- Lifecycle -------------------------------------------
    void request_exit() noexcept;

    // -- Update groups ---------------------------------------

    // Create a new update group.  Returns a valid handle.
    [[nodiscard]] UpdateGroupId create_update_group(UpdateGroupConfig config = {});

    // Default group: always exists; created during initialization.
    [[nodiscard]] UpdateGroupId default_group_id() const noexcept;

    void set_group_state(UpdateGroupId id, UpdateGroupState state) noexcept;
    [[nodiscard]] UpdateGroupState group_state(UpdateGroupId id) const noexcept;
    [[nodiscard]] UpdateGroupInfo group_info(UpdateGroupId id) const noexcept;

    // -- Platform services -----------------------------------
    [[nodiscard]] RenderSystem&      render()      noexcept;
    [[nodiscard]] InputSystem&       input()       noexcept;
    [[nodiscard]] FileService&       files()       noexcept;
    [[nodiscard]] StorageService&    storage()     noexcept;
    [[nodiscard]] AssetSystem&       assets()      noexcept;
    [[nodiscard]] AnimatorSystem&    animators()   noexcept;
    [[nodiscard]] SceneSystem&       scene()       noexcept;
    [[nodiscard]] CurveSystem&       curves()      noexcept;
    [[nodiscard]] PathSystem&        paths()       noexcept;
    [[nodiscard]] CollisionSystem2D& collision2d() noexcept;
    [[nodiscard]] ParticleSystem&    particles()   noexcept;
    [[nodiscard]] AudioSystem&       audio()       noexcept;
    [[nodiscard]] UiSystem&          ui()          noexcept;

    // Returns the native window handle for platform integration (e.g., Dear ImGui).
    // Native builds: GLFWwindow* cast to void*.  Browser builds: nullptr.
    [[nodiscard]] void* native_window_handle() const noexcept;

    // Copies the frame just drawn as RGBA8 rows, top row first, at framebuffer
    // resolution (screenshots, golden-image tests). Call it from
    // Application::on_imgui, after the scene is drawn and before the frame is
    // presented; anywhere else it returns StatusCode::invalid_state. To include
    // ImGui panels, render them first.
    [[nodiscard]] Status capture_frame(std::vector<std::uint8_t>& out_rgba, int& out_width, int& out_height);

private:
    friend class Engine;
    explicit EngineServices(Engine* engine) noexcept : engine_(engine) {}
    Engine* engine_{nullptr};
};

// ============================================================
// Engine — owns the entire runtime lifecycle
// ============================================================

class MGL3D_API Engine final {
public:
    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) = delete;
    Engine& operator=(Engine&&) = delete;

    [[nodiscard]] Status initialize(Application& application, EngineConfig config);
    [[nodiscard]] int run();
    void request_exit() noexcept;

    [[nodiscard]] EngineState state() const noexcept;

    // Expose subsystems for external integration (e.g. test harnesses).
    [[nodiscard]] InputSystem*       input_system()          noexcept;
    [[nodiscard]] FileService*       file_service()          noexcept;
    [[nodiscard]] StorageService*    storage_service()       noexcept;
    [[nodiscard]] AssetSystem*       asset_system()          noexcept;
    [[nodiscard]] AnimatorSystem*    animator_system()       noexcept;
    [[nodiscard]] SceneSystem*       scene_system()          noexcept;
    [[nodiscard]] CurveSystem*       curve_system()          noexcept;
    [[nodiscard]] PathSystem*        path_system()           noexcept;
    [[nodiscard]] CollisionSystem2D* collision_system_2d()   noexcept;
    [[nodiscard]] ParticleSystem*    particle_system()       noexcept;
    [[nodiscard]] AudioSystem*       audio_system()          noexcept;
    [[nodiscard]] UiSystem*          ui_system()             noexcept;

    // Immutable capability report plus mutable quality state and renderer
    // resource registration (§§8–9, §18.1).  Valid after initialize().
    [[nodiscard]] RenderSystem* render_system() noexcept;

    struct Impl;

private:
    friend class EngineServices;
    EngineServices services_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
