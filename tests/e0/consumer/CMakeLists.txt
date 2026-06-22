cmake_minimum_required(VERSION 3.25)
project(MGL3DExternalConsumer LANGUAGES CXX)

find_package(MGL3D 0.1 CONFIG REQUIRED)

add_executable(mgl3d_external_consumer main.cpp)
target_link_libraries(mgl3d_external_consumer PRIVATE MGL3D::mgl3d)
target_compile_features(mgl3d_external_consumer PRIVATE cxx_std_20)

