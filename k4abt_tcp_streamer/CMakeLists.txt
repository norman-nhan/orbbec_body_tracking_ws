cmake_minimum_required(VERSION 3.9)
project(k4abt_tcp_streamer LANGUAGES C CXX)

# The shared simple_3d_viewer renderer uses std::optional, so it requires C++17.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The Orbbec container exports this prefix from .container_bashrc.  k4abt is
# installed under /usr, but its k4abtConfig.cmake depends on k4a, whose CMake
# package is supplied by the Orbbec K4A wrapper under ORBBEC_ROOT.
if(DEFINED ENV{ORBBEC_ROOT})
  list(INSERT CMAKE_PREFIX_PATH 0 "$ENV{ORBBEC_ROOT}")
endif()

find_package(k4a REQUIRED)
find_package(k4abt REQUIRED)

# Reuse the same OpenGL skeleton renderer as simple_3d_viewer.  This lets one
# process own the camera, tracker, TCP stream, and local visual check.
set(AZURE_SAMPLE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../Azure-Kinect-Samples/body-tracking-samples")
# Do not import extern/CMakeLists.txt: its nlohmann_json helper uses
# FetchContent, which is unavailable in this Ubuntu 18 CMake version. The
# viewer only needs GLFW, so importing this focused subdirectory is enough.
add_subdirectory("${AZURE_SAMPLE_ROOT}/extern/glfw" "${CMAKE_CURRENT_BINARY_DIR}/azure_sample_glfw")
add_subdirectory("${AZURE_SAMPLE_ROOT}/sample_helper_libs" "${CMAKE_CURRENT_BINARY_DIR}/azure_sample_helpers")

add_executable(k4abt_tcp_streamer src/main.cpp)
target_include_directories(k4abt_tcp_streamer PRIVATE
  include
  "${AZURE_SAMPLE_ROOT}/sample_helper_includes"
)
target_link_libraries(k4abt_tcp_streamer PRIVATE
  k4a::k4a
  k4abt::k4abt
  window_controller_3d::window_controller_3d
  glfw::glfw
)

install(TARGETS k4abt_tcp_streamer RUNTIME DESTINATION bin)
