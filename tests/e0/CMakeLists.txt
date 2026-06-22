add_executable(e0_status status_smoke.cpp)
target_link_libraries(e0_status PRIVATE MGL3D::mgl3d)
target_compile_features(e0_status PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(e0_status)

add_executable(e0_public_headers public_header_smoke.cpp)
target_link_libraries(e0_public_headers PRIVATE MGL3D::mgl3d)
target_compile_features(e0_public_headers PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(e0_public_headers)

add_test(NAME e0.status COMMAND e0_status)
add_test(NAME e0.public_headers.compile_and_run COMMAND e0_public_headers)
add_test(
    NAME e0.public_headers.backend_scan
    COMMAND
        "${CMAKE_COMMAND}"
        "-DMGL3D_PUBLIC_INCLUDE_DIR=${PROJECT_SOURCE_DIR}/include/mgl3d"
        -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPublicHeaders.cmake"
)

if(MGL3D_BUILD_SAMPLES AND NOT EMSCRIPTEN)
    add_test(NAME e0.engine_smoke COMMAND engine_smoke --hidden --no-vsync --frames 3)
    set_tests_properties(e0.engine_smoke PROPERTIES TIMEOUT 20)
endif()

set_tests_properties(
    e0.status
    e0.public_headers.compile_and_run
    e0.public_headers.backend_scan
    PROPERTIES LABELS "e0"
)
if(TEST e0.engine_smoke)
    set_tests_properties(e0.engine_smoke PROPERTIES LABELS "e0;graphics")
endif()

