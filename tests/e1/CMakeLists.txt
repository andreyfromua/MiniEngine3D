find_package(doctest REQUIRED)

# Helper function to add an E1 test executable
function(mgl3d_add_e1_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE MGL3D::mgl3d doctest::doctest)
    target_compile_features(${name} PRIVATE cxx_std_20)
    mgl3d_enable_strict_warnings(${name})
    add_test(NAME e1.${name} COMMAND ${name})
    set_tests_properties(e1.${name} PROPERTIES LABELS "e1")
endfunction()

mgl3d_add_e1_test(test_math test_math.cpp)
mgl3d_add_e1_test(test_handle test_handle.cpp)
mgl3d_add_e1_test(test_update_groups test_update_groups.cpp)
mgl3d_add_e1_test(test_input test_input.cpp)
mgl3d_add_e1_test(test_lifecycle test_lifecycle.cpp)

# Verify E1 public headers compile cleanly without private includes
add_executable(e1_public_headers public_header_smoke.cpp)
target_link_libraries(e1_public_headers PRIVATE MGL3D::mgl3d)
target_compile_features(e1_public_headers PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(e1_public_headers)
add_test(NAME e1.public_headers COMMAND e1_public_headers)
set_tests_properties(e1.public_headers PROPERTIES LABELS "e1")

if(MGL3D_BUILD_SAMPLES AND NOT EMSCRIPTEN)
    add_test(NAME e1.engine_smoke COMMAND engine_smoke --hidden --no-vsync --frames 5)
    set_tests_properties(e1.engine_smoke PROPERTIES TIMEOUT 20 LABELS "e1;graphics")
endif()
