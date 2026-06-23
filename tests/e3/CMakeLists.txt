find_package(doctest REQUIRED)

function(mgl3d_add_e3_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE MGL3D::mgl3d doctest::doctest)
    target_compile_features(${name} PRIVATE cxx_std_20)
    mgl3d_enable_strict_warnings(${name})
    add_test(NAME e3.${name} COMMAND ${name})
    set_tests_properties(e3.${name} PROPERTIES LABELS "e3")
endfunction()

mgl3d_add_e3_test(e3_test_manifest        test_manifest.cpp)
mgl3d_add_e3_test(e3_test_asset_handles   test_asset_handles.cpp)
mgl3d_add_e3_test(e3_test_load_session    test_load_session.cpp)
mgl3d_add_e3_test(e3_test_subresource     test_subresource.cpp)
mgl3d_add_e3_test(e3_test_glb_loader      test_glb_loader.cpp)

# Public header smoke — must compile with only public includes
add_executable(e3_public_headers public_header_smoke.cpp)
target_link_libraries(e3_public_headers PRIVATE MGL3D::mgl3d)
target_compile_features(e3_public_headers PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(e3_public_headers)
add_test(NAME e3.public_headers COMMAND e3_public_headers)
set_tests_properties(e3.public_headers PROPERTIES LABELS "e3")
