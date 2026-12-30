// 전경 제어 터미널을 소유하며 종료 시 기존 설정을 복원한다.
#pragma once

#include "keyboard.hpp"
#include <termios.h>

namespace flight {
class QuietTerminal {
  int fd_;              // launch의 표준 입력과 독립적인 터미널 파일이다.
  termios original_{};  // 종료할 때 복구할 터미널 설정이다.
  KeyState state_;      // 읽기 사이에도 마지막 명령의 만료 시각을 유지한다.

 public:
  // 줄바꿈을 기다리지 않고 키를 받도록 설정한다.
  QuietTerminal();
  // 원래 설정을 복원하고 파일을 닫는다.
  ~QuietTerminal();
  // 파일 소유권 중복을 막는다.
  QuietTerminal(const QuietTerminal &) = delete;
  // 다른 터미널의 설정을 덮어쓰지 못하게 한다.
  QuietTerminal &operator=(const QuietTerminal &) = delete;
  // 현재 주기의 속도와 시동 요청을 반환한다.
  Input read();
};
}  // namespace flight
