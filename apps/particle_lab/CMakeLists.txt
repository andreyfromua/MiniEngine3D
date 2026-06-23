add_executable(particle_lab main.cpp)
target_link_libraries(particle_lab PRIVATE MGL3D::mgl3d)
target_compile_features(particle_lab PRIVATE cxx_std_20)
mgl3d_enable_strict_warnings(particle_lab)

install(TARGETS particle_lab RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
