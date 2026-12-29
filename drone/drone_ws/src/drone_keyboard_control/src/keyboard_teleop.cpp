// xterm 조종 루프를 실행하고 종료 신호를 받으면 중립 발행 뒤 터미널을 복구한다.
#include "keyboard_teleop.hpp"
#include "xterm_input.hpp"
#include <csignal>
#include <iostream>
#include <thread>

namespace flight {
volatile std::sig_atomic_t stopped = 0;  // 신호 처리기와 루프 사이에 종료 여부만 전달한다.

// SIGINT 또는 SIGTERM을 받으면 일반 실행 흐름에서 중립 발행과 터미널 복원을 진행한다.
void stop(int) { stopped = 1; }
}  // namespace flight

// argc와 argv로 ROS 재매핑을 받고 제어 터미널에서 약 10 ms마다 입력을 읽는다.
int main(int argc, char **argv) {
  using namespace flight;
  const char *pane = std::getenv("TMUX_PANE");  // 실행한 pane의 ID를 환경에서 읽는다.
  if (!pane || !*pane) {
    std::cerr << "Start keyboard control in the Drone xterm opened by sim_run.sh.\n";
    return 1;
  }
  try {
    XtermInput keyboard(pane);  // 조종 창을 찾은 뒤 물리 키 구독을 유지한다.
    QuietTerminal terminal;     // 스코프를 벗어날 때 원래 설정을 복원한다.
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    rclcpp::init(argc, argv, rclcpp::InitOptions{}, rclcpp::SignalHandlerOptions::None);
    auto node = std::make_shared<KeyboardTeleop>();  // 실행기보다 오래 살아 콜백의 this가 유효하다.
    rclcpp::executors::SingleThreadedExecutor executor;  // 입력 사이마다 준비된 응답을 처리한다.
    executor.add_node(node);
    RCLCPP_INFO(node->get_logger(),
                "Fly in this pane: P arm, W/S forward/back, A/D left/right, "
                "Shift/Ctrl climb/descend, Q/E turn. Ctrl+C stops the launch.");
    while (!stopped && rclcpp::ok()) {
      node->update(keyboard.read());
      executor.spin_some();
      terminal.flush();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (rclcpp::ok()) node->update({}, true);
    rclcpp::shutdown();
  } catch (const std::exception &error) {  // error에서 초기화 또는 장치 오류 원인을 표시한다.
    std::cerr << "Cannot read Drone xterm input: " << error.what() << '\n';
    if (rclcpp::ok()) rclcpp::shutdown();
    return 1;
  }
}
