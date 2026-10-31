add_executable(
    engine_showcase
    main.cpp
    actor_bounds.cpp
    scene_loader.cpp
    particle_fx_controller.cpp
    crate_obstacle_system.cpp
    hero_controller.cpp
    hero_locomotion_controller.cpp
    shuriken_projectile_system.cpp
    showcase_gui_controller.cpp
    render_submission_builder.cpp
    debug_drawer.cpp
    lighting_controller.cpp
)
target_link_libraries(engine_showcase PRIVATE MGL3D::mgl3d)
target_compile_features(engine_showcase PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(engine_showcase)

if(APPLE)
    target_compile_definitions(engine_showcase PRIVATE MGL3D_SHOWCASE_CORETEXT=1)
    target_link_libraries(
        engine_showcase
        PRIVATE
            "-framework CoreFoundation"
            "-framework CoreGraphics"
            "-framework CoreText"
    )
endif()

if(TARGET mgl3d_imgui)
    target_link_libraries(engine_showcase PRIVATE mgl3d_imgui)
    target_compile_definitions(engine_showcase PRIVATE MGL3D_SHOWCASE_IMGUI=1)
endif()

if(EMSCRIPTEN)
    set_target_properties(engine_showcase PROPERTIES SUFFIX ".html")
    target_link_options(
        engine_showcase
        PRIVATE
            "SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
            "SHELL:-sEXIT_RUNTIME=1"
            "SHELL:-sASSERTIONS=$<IF:$<CONFIG:Debug>,2,0>"
            "SHELL:-sALLOW_MEMORY_GROWTH=1"
    )
endif()

install(TARGETS engine_showcase RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
