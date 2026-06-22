add_executable(engine_smoke main.cpp)
target_link_libraries(engine_smoke PRIVATE MGL3D::mgl3d)
target_compile_features(engine_smoke PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(engine_smoke)

if(EMSCRIPTEN)
    set_target_properties(engine_smoke PROPERTIES SUFFIX ".html")
    target_link_options(
        engine_smoke
        PRIVATE
            "SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
            "SHELL:-sEXIT_RUNTIME=1"
            "SHELL:-sASSERTIONS=$<IF:$<CONFIG:Debug>,2,0>"
    )
endif()

install(TARGETS engine_smoke RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

