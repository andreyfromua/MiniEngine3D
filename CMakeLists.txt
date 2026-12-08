cmake_minimum_required(VERSION 3.25)

project(
    MGL3D
    VERSION 0.1.0
    DESCRIPTION "Minimal portable OpenGL 3D engine"
    LANGUAGES C CXX
)

include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Samples and tests default to on only when the engine is the top-level
# project, so a host application that adds it with FetchContent or
# add_subdirectory builds just the library.
if(PROJECT_IS_TOP_LEVEL)
    set(_mgl3d_tests_default ${BUILD_TESTING})
else()
    set(_mgl3d_tests_default OFF)
endif()
option(MGL3D_BUILD_SAMPLES "Build standalone engine samples" ${PROJECT_IS_TOP_LEVEL})
option(MGL3D_BUILD_TESTS "Build engine verification targets" ${_mgl3d_tests_default})
option(
    MGL3D_BUILD_IMGUI
    "Provide the mgl3d_imgui target (Dear ImGui with the engine's GLFW/OpenGL backends) for host applications"
    ON
)
option(MGL3D_FETCH_DEPENDENCIES "Fetch dependencies unavailable on the host" ON)
option(MGL3D_USE_SYSTEM_GLFW "Prefer a system GLFW package for native builds" ON)
option(
    MGL3D_USE_APPLE_SYSTEM_OPENGL
    "Use Apple OpenGL symbols for an offline development build instead of generated GLAD"
    OFF
)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(MGL3DWarnings)
include(MGL3DDependencies)

mgl3d_configure_dependencies()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/include/mgl3d/version.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/mgl3d/version.hpp"
    @ONLY
)

if(EMSCRIPTEN)
    add_library(mgl3d STATIC)
else()
    add_library(mgl3d SHARED)
endif()
add_library(MGL3D::mgl3d ALIAS mgl3d)

target_sources(
    mgl3d
    PRIVATE
        # Core
        src/core/assert.cpp
        src/core/log.cpp
        src/core/math.cpp
        # Engine
        src/engine.cpp
        # Platform
        src/platform/file_service.cpp
        src/platform/input.cpp
        src/platform/platform.cpp
        src/platform/storage.cpp
        # Renderer
        src/render/clear_frame_renderer.cpp
        src/render/gl_device.cpp
        src/render/render_system.cpp
        src/render/shader_preprocessor.cpp
        # Asset system (E3)
        src/asset/asset_system.cpp
        src/asset/glb_loader.cpp
        # Animation system (E4)
        src/animation/animator_system.cpp
        # Scene and curve systems (E5a)
        src/scene/scene_system.cpp
        src/curve/curve_system.cpp
        # Path and collision systems (E5b)
        src/path/path_system.cpp
        src/collision/collision_system.cpp
        # Particle system (E5c)
        src/particle/particle_system.cpp
        # Audio system (E5d)
        src/audio/audio_system.cpp
        # UI, diagnostics, and quality (E5e)
        src/ui/ui_system.cpp
)

target_compile_features(mgl3d PUBLIC cxx_std_20)
target_compile_definitions(
    mgl3d
    PRIVATE
        $<$<PLATFORM_ID:Darwin>:GL_SILENCE_DEPRECATION>
)
if(NOT EMSCRIPTEN)
    target_compile_definitions(
        mgl3d
        PUBLIC MGL3D_SHARED=1
        PRIVATE MGL3D_BUILDING_LIBRARY=1
    )
endif()
target_include_directories(
    mgl3d
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

mgl3d_enable_strict_warnings(mgl3d)
mgl3d_link_math_dependencies(mgl3d)
mgl3d_link_platform_dependencies(mgl3d)
mgl3d_link_asset_dependencies(mgl3d)

set_target_properties(
    mgl3d
    PROPERTIES
        CXX_EXTENSIONS OFF
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        POSITION_INDEPENDENT_CODE ON
        VERSION "${PROJECT_VERSION}"
        SOVERSION "${PROJECT_VERSION_MAJOR}"
        EXPORT_NAME mgl3d
)

if(MGL3D_FETCH_DEPENDENCIES AND (MGL3D_BUILD_IMGUI OR MGL3D_BUILD_SAMPLES))
    mgl3d_fetch_imgui_dependencies()
endif()

if(MGL3D_BUILD_SAMPLES)
    add_subdirectory(apps/engine_smoke)
    add_subdirectory(apps/particle_lab)    # E5f particle laboratory
    add_subdirectory(apps/engine_showcase) # E6 interactive engine showcase
    add_subdirectory(apps/platformer_playable_demo) # E7 single-scene WebGL2 browser demo
endif()

if(MGL3D_BUILD_TESTS AND BUILD_TESTING)
    if(MGL3D_FETCH_DEPENDENCIES)
        mgl3d_fetch_test_dependencies()
    endif()
    add_subdirectory(tests/e0)
    add_subdirectory(tests/e1)
    add_subdirectory(tests/e2)
    add_subdirectory(tests/e3)
    add_subdirectory(tests/e4)
    add_subdirectory(tests/e5a)
    add_subdirectory(tests/e5b)
    add_subdirectory(tests/e5c)
    add_subdirectory(tests/e5d)
    add_subdirectory(tests/e5e)
    add_subdirectory(tests/e5f)  # Renderer feature layer and visual/performance verification
    add_subdirectory(tests/e6)   # Interactive engine showcase
endif()

# The installable SDK package (library + export set) is a native concern. On
# Emscripten mgl3d is STATIC, so its export set would require every private
# dependency (stb, nlohmann_json) to be exported too; the browser build only
# needs the app executable, not an installable SDK, so skip these rules.
if(NOT EMSCRIPTEN)
    install(
        TARGETS mgl3d
        EXPORT MGL3DTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/mgl3d"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
        FILES_MATCHING PATTERN "*.hpp"
    )
    install(
        FILES "${CMAKE_CURRENT_BINARY_DIR}/generated/mgl3d/version.hpp"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/mgl3d"
    )
    install(
        EXPORT MGL3DTargets
        FILE MGL3DTargets.cmake
        NAMESPACE MGL3D::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/MGL3D"
    )

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MGL3DConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/MGL3DConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/MGL3D"
    )
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/MGL3DConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMajorVersion
    )
    install(
        FILES
            "${CMAKE_CURRENT_BINARY_DIR}/MGL3DConfig.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/MGL3DConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/MGL3D"
    )
endif()
