find_package(doctest REQUIRED)

# Helper for E2 public-API test executables (link only the public engine).
function(mgl3d_add_e2_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE MGL3D::mgl3d doctest::doctest)
    target_compile_features(${name} PRIVATE cxx_std_20)
    mgl3d_enable_strict_warnings(${name})
    add_test(NAME e2.${name} COMMAND ${name})
    set_tests_properties(e2.${name} PROPERTIES LABELS "e2")
endfunction()

mgl3d_add_e2_test(test_quality test_quality.cpp)
mgl3d_add_e2_test(test_shader_packages test_shader_packages.cpp)
mgl3d_add_e2_test(test_materials test_materials.cpp)
mgl3d_add_e2_test(test_render_views test_render_views.cpp)
mgl3d_add_e2_test(test_render_queue test_render_queue.cpp)
mgl3d_add_e2_test(test_shader_preprocessor test_shader_preprocessor.cpp)

# Internal-header test (deferred-deletion queue) needs the private src tree.
add_executable(e2_test_deferred_delete test_deferred_delete.cpp)
target_link_libraries(e2_test_deferred_delete PRIVATE doctest::doctest)
target_include_directories(e2_test_deferred_delete PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(e2_test_deferred_delete PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(e2_test_deferred_delete)
add_test(NAME e2.test_deferred_delete COMMAND e2_test_deferred_delete)
set_tests_properties(e2.test_deferred_delete PROPERTIES LABELS "e2")

# Verify E2 public headers compile cleanly without private includes.
add_executable(e2_public_headers public_header_smoke.cpp)
target_link_libraries(e2_public_headers PRIVATE MGL3D::mgl3d)
target_compile_features(e2_public_headers PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(e2_public_headers)
add_test(NAME e2.public_headers COMMAND e2_public_headers)
set_tests_properties(e2.public_headers PROPERTIES LABELS "e2")

if(MGL3D_BUILD_SAMPLES AND NOT EMSCRIPTEN)
    add_test(NAME e2.engine_smoke COMMAND engine_smoke --hidden --no-vsync --frames 5)
    set_tests_properties(e2.engine_smoke PROPERTIES TIMEOUT 20 LABELS "e2;graphics")
endif()
