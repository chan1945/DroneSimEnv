# 두 조종 실행 파일과 ROS 없이 실행할 수 있는 제어 계산 테스트를 빌드한다.
cmake_minimum_required(VERSION 3.16)
project(drone_keyboard_control)

# 두 노드와 테스트를 모두 C++20으로 컴파일한다.
set(CMAKE_CXX_STANDARD 20)
# 컴파일러가 C++20을 지원하지 않으면 이전 표준으로 낮추지 않고 구성을 중단한다.
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(std_srvs REQUIRED)
find_package(px4_msgs REQUIRED)
find_package(X11 REQUIRED)

add_executable(keyboard_teleop src/keyboard_teleop.cpp src/xterm_input.cpp)
ament_target_dependencies(keyboard_teleop rclcpp geometry_msgs std_srvs)
target_link_libraries(keyboard_teleop X11::X11)

add_executable(px4_offboard src/px4_offboard.cpp)
ament_target_dependencies(px4_offboard rclcpp geometry_msgs std_srvs px4_msgs)

install(TARGETS keyboard_teleop px4_offboard DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY launch DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_control test/test_control.cpp test/test_teleop.cpp)
  target_include_directories(test_control PRIVATE src)
  ament_target_dependencies(test_control geometry_msgs rclcpp std_srvs)
endif()
ament_package()
