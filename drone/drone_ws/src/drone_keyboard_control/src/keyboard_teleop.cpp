// 터미널 조종 루프를 실행하고 종료 신호를 받으면 중립 발행 뒤 터미널을 복구한다.
#include "keyboard_teleop.hpp"
#include "terminal_input.hpp"
#include <csignal>
#include <iostream>
#include <thread>

namespace flight {
volatile std::sig_atomic_t stopped = 0;  // 신호 처리기와 루프 사이에 종료 여부만 전달한다.

// 종료 신호을 받으면 일반 실행 흐름에서 중립 발행과 터미널 복원을 진행한다.
void stop(int) { stopped = 1; }
}  // namespace flight

// argc와 argv로 ROS 재매핑을 받고 제어 터미널에서 약 10 ms마다 입력을 읽는다.
int main(int argc, char **argv) {
  using namespace flight;
  try {
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    std::signal(SIGHUP, stop);
    QuietTerminal terminal;  // 종료 시 터미널 설정을 복구한다.
    rclcpp::init(argc, argv, rclcpp::InitOptions{}, rclcpp::SignalHandlerOptions::None);
    auto node = std::make_shared<KeyboardTeleop>();  // 실행기보다 오래 살아 콜백의 this가 유효하다.
    rclcpp::executors::SingleThreadedExecutor executor;  // 입력 사이마다 준비된 응답을 처리한다.
    executor.add_node(node);
    RCLCPP_INFO(node->get_logger(),
                "Fly in this terminal: P arm, W/S forward/back, A/D left/right, "
                "R/F climb/descend, Q/E turn. Ctrl+C stops the launch.");
    while (!stopped && rclcpp::ok()) {
      node->update(terminal.read());
      executor.spin_some();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (rclcpp::ok()) node->update({}, true);
    rclcpp::shutdown();
  } catch (const std::exception &error) {  // error에서 초기화 또는 장치 오류 원인을 표시한다.
    std::cerr << "Cannot read control terminal input: " << error.what() << '\n';
    if (rclcpp::ok()) rclcpp::shutdown();
    return 1;
  }
}
