cmake_minimum_required(VERSION 3.8)
project(k4abt_ros2_publisher)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{ORBBEC_ROOT})
  list(INSERT CMAKE_PREFIX_PATH 0 "$ENV{ORBBEC_ROOT}")
endif()

find_package(ament_cmake REQUIRED)
find_package(k4a REQUIRED)
find_package(k4abt REQUIRED)
find_package(orbbec_body_tracking_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)

add_executable(k4abt_ros2_publisher_node src/k4abt_ros2_publisher_node.cpp)
ament_target_dependencies(k4abt_ros2_publisher_node
  orbbec_body_tracking_msgs
  rclcpp
  sensor_msgs
)
target_link_libraries(k4abt_ros2_publisher_node
  k4a::k4a
  k4abt::k4abt
)

install(TARGETS k4abt_ros2_publisher_node
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
