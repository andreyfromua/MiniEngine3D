include_guard(GLOBAL)

include(FetchContent)

set(MGL3D_GLFW_VERSION "3.4")
set(MGL3D_GLAD_VERSION "v2.0.8")
set(MGL3D_GLM_VERSION "1.0.1")
set(MGL3D_DOCTEST_VERSION "v2.4.11")
set(MGL3D_EMSCRIPTEN_VERSION "5.0.3")
set(MGL3D_CGLTF_VERSION "v1.14")
set(MGL3D_STB_COMMIT "ae721c50eaf761660b4f90cc590453cdb0c2acd0")  # pinned stable
set(MGL3D_JSON_VERSION "v3.11.3")
set(MGL3D_IMGUI_VERSION "v1.91.8")
set(MGL3D_LIBWEBP_VERSION "v1.4.0")

function(mgl3d_fetch_asset_dependencies)
    # cgltf — single-header GLB/glTF parser; no CMakeLists.txt in v1.14
    FetchContent_Declare(
        cgltf
        GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
        GIT_TAG        ${MGL3D_CGLTF_VERSION}
        GIT_SHALLOW    FALSE
    )
    FetchContent_GetProperties(cgltf)
    if(NOT cgltf_POPULATED)
        FetchContent_Populate(cgltf)
    endif()
    add_library(mgl3d_cgltf INTERFACE)
    target_include_directories(mgl3d_cgltf SYSTEM INTERFACE "${cgltf_SOURCE_DIR}")

    # stb — single-header image decoder (stb_image.h); no CMakeLists.txt
    FetchContent_Declare(
        stb
        GIT_REPOSITORY https://github.com/nothings/stb.git
        GIT_TAG        ${MGL3D_STB_COMMIT}
        GIT_SHALLOW    FALSE
    )
    FetchContent_GetProperties(stb)
    if(NOT stb_POPULATED)
        FetchContent_Populate(stb)
    endif()
    add_library(mgl3d_stb INTERFACE)
    target_include_directories(mgl3d_stb SYSTEM INTERFACE "${stb_SOURCE_DIR}")

    # nlohmann/json — header-only JSON parser used for asset manifests
    set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
    set(JSON_Install OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG        ${MGL3D_JSON_VERSION}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(nlohmann_json)
    # Treat its headers as SYSTEM so the engine's strict -Werror flags do not fire
    # inside third-party code (e.g. -Wsign-conversion on newer clang toolchains).
    if(TARGET nlohmann_json)
        get_target_property(_njson_inc nlohmann_json INTERFACE_INCLUDE_DIRECTORIES)
        if(_njson_inc)
            set_target_properties(nlohmann_json PROPERTIES
                INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_njson_inc}")
        endif()
    endif()

    # libwebp — WebP image decoding (decoder only). Portable C; builds native and
    # under Emscripten. Everything but the decoder is disabled to keep it small.
    set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_LIBWEBPMUX OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_WEBP_JS OFF CACHE BOOL "" FORCE)
    set(WEBP_USE_THREAD OFF CACHE BOOL "" FORCE)  # avoid pthread dependency (wasm)
    set(WEBP_LINK_STATIC ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        libwebp
        GIT_REPOSITORY https://github.com/webmproject/libwebp.git
        GIT_TAG        ${MGL3D_LIBWEBP_VERSION}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(libwebp)
    # Expose the public headers (<webp/decode.h>) as a SYSTEM include on the
    # decoder target, so consumers resolve it and strict -Werror ignores its
    # headers. libwebp does not reliably set this itself across toolchains.
    if(TARGET webpdecoder)
        # Wrap in BUILD_INTERFACE: the path lives in the build tree (FetchContent
        # sources), which CMake rejects as a bare INTERFACE include on regenerate
        # ("prefixed in the build directory"). We never install/export webpdecoder,
        # so a build-only interface is correct.
        target_include_directories(webpdecoder SYSTEM INTERFACE
            "$<BUILD_INTERFACE:${libwebp_SOURCE_DIR}/src>")
    endif()
endfunction()

function(mgl3d_link_asset_dependencies target)
    target_link_libraries(${target} PRIVATE mgl3d_cgltf mgl3d_stb nlohmann_json::nlohmann_json webpdecoder)
endfunction()

function(mgl3d_fetch_common_dependencies)
    # GLM — private math backend, always fetched regardless of platform
    set(GLM_ENABLE_CXX_20 ON CACHE BOOL "" FORCE)
    set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        glm
        GIT_REPOSITORY https://github.com/g-truc/glm.git
        GIT_TAG ${MGL3D_GLM_VERSION}
        GIT_SHALLOW TRUE
        # Third-party headers: keep the engine's -Werror flags out of GLM
        # (GCC flags sign conversions inside glm/detail/qualifier.hpp).
        SYSTEM
    )
    FetchContent_MakeAvailable(glm)
endfunction()

function(mgl3d_fetch_test_dependencies)
    # doctest v2.4.11 declares cmake_minimum_required < 3.5; suppress the error.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    FetchContent_Declare(
        doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG ${MGL3D_DOCTEST_VERSION}
        GIT_SHALLOW TRUE
        OVERRIDE_FIND_PACKAGE
    )
    FetchContent_MakeAvailable(doctest)
endfunction()

function(mgl3d_configure_dependencies)
    mgl3d_fetch_common_dependencies()
    mgl3d_fetch_asset_dependencies()

    if(EMSCRIPTEN)
        # CMAKE_CXX_COMPILER_VERSION here is the emsdk toolchain's underlying clang
        # version. Treat the pinned value as a minimum floor rather than an exact
        # match so newer emsdk releases build without churn.
        if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS MGL3D_EMSCRIPTEN_VERSION)
            message(
                FATAL_ERROR
                "MGL3D browser builds require an Emscripten/clang toolchain >= ${MGL3D_EMSCRIPTEN_VERSION}; found ${CMAKE_CXX_COMPILER_VERSION}"
            )
        endif()
        return()
    endif()

    if(MGL3D_USE_SYSTEM_GLFW)
        find_package(glfw3 ${MGL3D_GLFW_VERSION} CONFIG QUIET)
    endif()

    if(NOT TARGET glfw)
        if(NOT MGL3D_FETCH_DEPENDENCIES)
            message(FATAL_ERROR "GLFW ${MGL3D_GLFW_VERSION}+ was not found and dependency fetching is disabled")
        endif()

        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG ${MGL3D_GLFW_VERSION}
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(glfw)
    endif()

    if(MGL3D_USE_APPLE_SYSTEM_OPENGL)
        if(NOT APPLE)
            message(FATAL_ERROR "MGL3D_USE_APPLE_SYSTEM_OPENGL is supported only on Apple platforms")
        endif()
        message(WARNING "Using Apple system OpenGL symbols; this offline development fallback does not satisfy the GLAD release gate")
        return()
    endif()

    if(NOT MGL3D_FETCH_DEPENDENCIES)
        message(FATAL_ERROR "E0 requires the pinned GLAD generator; enable MGL3D_FETCH_DEPENDENCIES")
    endif()

    FetchContent_Declare(
        glad
        GIT_REPOSITORY https://github.com/Dav1dde/glad.git
        GIT_TAG ${MGL3D_GLAD_VERSION}
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR cmake
    )
    FetchContent_MakeAvailable(glad)
    glad_add_library(mgl3d_glad STATIC REPRODUCIBLE LOADER API gl:core=3.3)
    # The static loader is linked into the shared mgl3d library; on Linux that
    # requires position-independent code (macOS builds PIC by default).
    set_target_properties(mgl3d_glad PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()

function(mgl3d_fetch_imgui_dependencies)
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG        ${MGL3D_IMGUI_VERSION}
        GIT_SHALLOW    TRUE
    )
    FetchContent_GetProperties(imgui)
    if(NOT imgui_POPULATED)
        FetchContent_Populate(imgui)
    endif()

    set(IMGUI_SOURCES
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    )
    if(NOT EMSCRIPTEN)
        list(APPEND IMGUI_SOURCES
            ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
            ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
        )
    endif()

    add_library(mgl3d_imgui STATIC ${IMGUI_SOURCES})
    target_include_directories(mgl3d_imgui SYSTEM PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
    )
    if(NOT EMSCRIPTEN)
        find_package(OpenGL REQUIRED)
        target_link_libraries(mgl3d_imgui PRIVATE glfw OpenGL::GL)
        target_compile_definitions(mgl3d_imgui PUBLIC IMGUI_IMPL_OPENGL_LOADER_GLAD2=1)
    else()
        target_compile_definitions(mgl3d_imgui PUBLIC
            IMGUI_IMPL_OPENGL_ES3=1
            MGL3D_PLATFORM_WEB=1
        )
    endif()
    set_target_properties(mgl3d_imgui PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
    # imgui sources generate warnings under strict settings; suppress them for this external target
    if(MSVC)
        target_compile_options(mgl3d_imgui PRIVATE /W0)
    else()
        target_compile_options(mgl3d_imgui PRIVATE -w)
    endif()
endfunction()

function(mgl3d_link_imgui_dependencies target)
    target_link_libraries(${target} PRIVATE mgl3d_imgui)
endfunction()

function(mgl3d_link_math_dependencies target)
    target_link_libraries(${target} PRIVATE glm::glm)
endfunction()

function(mgl3d_link_platform_dependencies target)
    if(EMSCRIPTEN)
        target_compile_definitions(${target} PRIVATE MGL3D_PLATFORM_WEB=1)
        target_link_options(
            ${target}
            PUBLIC
                "SHELL:-sMIN_WEBGL_VERSION=2"
                "SHELL:-sMAX_WEBGL_VERSION=2"
                "SHELL:-sALLOW_MEMORY_GROWTH=1"
                "SHELL:-sINITIAL_MEMORY=134217728"
                "SHELL:-sMAXIMUM_MEMORY=536870912"
        )
    else()
        find_package(OpenGL REQUIRED)
        target_compile_definitions(${target} PRIVATE GLFW_INCLUDE_NONE=1)
        if(MGL3D_USE_APPLE_SYSTEM_OPENGL)
            target_compile_definitions(${target} PRIVATE MGL3D_APPLE_SYSTEM_OPENGL=1)
            target_link_libraries(${target} PRIVATE glfw OpenGL::GL)
        else()
            target_link_libraries(${target} PRIVATE glfw mgl3d_glad OpenGL::GL)
        endif()
    endif()
endfunction()
