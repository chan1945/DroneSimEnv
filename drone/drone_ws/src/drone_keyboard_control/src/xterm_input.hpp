// X11 연결과 제어 터미널의 수명을 조종 루프에 한정한다.
#ifndef DRONE_KEYBOARD_CONTROL_SRC_XTERM_INPUT_HPP_
#define DRONE_KEYBOARD_CONTROL_SRC_XTERM_INPUT_HPP_

#include "keyboard.hpp"
#include <memory>
#include <string>
#include <termios.h>

namespace flight {
class XtermInput {
  struct Connection;
  std::unique_ptr<Connection> connection_;  // Xlib 매크로가 ROS 헤더에 노출되지 않게 구현을 감춘다.
 public:
  // pane을 보고 있는 클라이언트와 포커스가 있는 창을 연결한다.
  explicit XtermInput(const std::string &pane);
  // 소유한 X11 연결을 닫아 이벤트 구독을 해제한다.
  ~XtermInput();
  // 현재 창과 pane에 유효한 물리 키만 반환한다.
  Input read();
};

class QuietTerminal {
  int fd_;              // 표준 입력 대신 제어 터미널을 직접 연다.
  termios original_{};  // 종료 시 되돌릴 원래 터미널 속성이다.
 public:
  // 전경 프로세스인지 확인한 뒤 에코와 흐름 제어를 끈다.
  QuietTerminal();
  // 예외로 루프를 떠날 때도 원래 속성을 복원한다.
  ~QuietTerminal();
  // 키 문자가 다음 셸 명령에 섞이지 않도록 입력 큐를 비운다.
  void flush() const;
};
}  // namespace flight

#endif  // DRONE_KEYBOARD_CONTROL_SRC_XTERM_INPUT_HPP_
