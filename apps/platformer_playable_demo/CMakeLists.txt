# platformer_playable_demo — single-scene WebGL2 browser demo (E7).
# Reuses engine_showcase's gameplay modules by compiling their translation units
# into this target (engine_showcase itself is left untouched). Only this app is
# built for the browser (Emscripten / WebGL2).

set(SHOWCASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../engine_showcase")

# Reused engine_showcase gameplay modules (the cohesive, app-agnostic pieces).
set(REUSED_SHOWCASE_SOURCES
    "${SHOWCASE_DIR}/actor_bounds.cpp"
    "${SHOWCASE_DIR}/scene_loader.cpp"
    "${SHOWCASE_DIR}/lighting_controller.cpp"
    "${SHOWCASE_DIR}/particle_fx_controller.cpp"
    "${SHOWCASE_DIR}/crate_obstacle_system.cpp"
    "${SHOWCASE_DIR}/hero_controller.cpp"
    "${SHOWCASE_DIR}/hero_locomotion_controller.cpp"
    "${SHOWCASE_DIR}/shuriken_projectile_system.cpp"
    "${SHOWCASE_DIR}/render_submission_builder.cpp"
    "${SHOWCASE_DIR}/showcase_gui_controller.cpp"
)

add_executable(
    platformer_playable_demo
    # App-specific composition (thin, this app owns it)
    main.cpp
    platformer_app.cpp
    demo_frontend.cpp
    # Reused gameplay modules
    ${REUSED_SHOWCASE_SOURCES}
)

target_include_directories(platformer_playable_demo PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${SHOWCASE_DIR}"
)

target_link_libraries(platformer_playable_demo PRIVATE MGL3D::mgl3d)
target_compile_features(platformer_playable_demo PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(platformer_playable_demo)

# The reused engine_showcase sources are owned by that app and must stay
# unmodified. They were written for 64-bit native and trip strict -Werror
# narrowing/sign warnings under the 32-bit wasm toolchain, so relax -Werror for
# just those translation units (warnings still print). The demo's own sources
# above keep the full strict treatment.
set_source_files_properties(${REUSED_SHOWCASE_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-Wno-error")

if(APPLE)
    # crate_obstacle_system uses CoreText for procedural label textures.
    target_compile_definitions(platformer_playable_demo PRIVATE MGL3D_SHOWCASE_CORETEXT=1)
    target_link_libraries(
        platformer_playable_demo
        PRIVATE
            "-framework CoreFoundation"
            "-framework CoreGraphics"
            "-framework CoreText"
    )
endif()

# Native ImGui panels come from the reused ShowcaseGuiController; on web there is
# no GLFW window, so the frontend factory falls back to the null frontend.
if(TARGET mgl3d_imgui AND NOT EMSCRIPTEN)
    target_link_libraries(platformer_playable_demo PRIVATE mgl3d_imgui)
    target_compile_definitions(platformer_playable_demo PRIVATE
        MGL3D_SHOWCASE_IMGUI=1   # enables ShowcaseGuiController's ImGui path
        MGL3D_DEMO_IMGUI=1       # selects ImGuiDemoFrontend in the factory
    )
endif()

# ---- Browser (Emscripten / WebGL2) target -------------------------------------
if(EMSCRIPTEN)
    set_target_properties(platformer_playable_demo PROPERTIES SUFFIX ".html")
    # Relink (regenerate the .html/.data) whenever the shell, a scene manifest, or
    # a preloaded asset changes — otherwise those edits are silently ignored because
    # they are not compiled sources, and the .data keeps the stale bundle.
    file(GLOB PLATFORMER_PRELOAD_DEPS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/scenes/*"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/*.glb")
    set_target_properties(platformer_playable_demo PROPERTIES
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html;${PLATFORMER_PRELOAD_DEPS}")
    target_link_options(
        platformer_playable_demo
        PRIVATE
            "SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
            "SHELL:-sALLOW_MEMORY_GROWTH=1"
            "SHELL:-sASSERTIONS=$<IF:$<CONFIG:Debug>,2,0>"
            # Persistent interactive loop (emscripten_set_main_loop keeps runtime alive).
            "SHELL:-sEXIT_RUNTIME=0"
            # Async HTTP asset fetch (emscripten_fetch) needs the Fetch API.
            "SHELL:-sFETCH=1"
            # Stage the scene manifest AND its GLB models into the virtual FS at
            # their native repo-relative paths, so the loader's synchronous
            # std::ifstream reads (manifest + models) resolve unchanged in-browser.
            "SHELL:--preload-file ${CMAKE_CURRENT_SOURCE_DIR}/scenes@/apps/platformer_playable_demo/scenes"
            "SHELL:--preload-file ${CMAKE_CURRENT_SOURCE_DIR}/assets@/apps/platformer_playable_demo/assets"
    )
endif()

install(TARGETS platformer_playable_demo RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
