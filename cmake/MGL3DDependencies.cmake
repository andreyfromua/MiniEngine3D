include_guard(GLOBAL)

include(FetchContent)

set(MGL3D_GLFW_VERSION "3.4")
set(MGL3D_GLAD_VERSION "v2.0.8")
set(MGL3D_GLM_VERSION "1.0.1")
set(MGL3D_DOCTEST_VERSION "v2.4.11")
set(MGL3D_EMSCRIPTEN_VERSION "5.0.3")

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

    if(EMSCRIPTEN)
        if(NOT CMAKE_CXX_COMPILER_VERSION VERSION_EQUAL MGL3D_EMSCRIPTEN_VERSION)
            message(
                FATAL_ERROR
                "MGL3D browser builds require Emscripten ${MGL3D_EMSCRIPTEN_VERSION}; found ${CMAKE_CXX_COMPILER_VERSION}"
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
