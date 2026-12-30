// launch가 표준 입력을 분리해도 제어 터미널에서 키 문자를 읽는다.
#include "terminal_input.hpp"
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <stdexcept>

namespace flight {
// 원래 설정을 복사해 Ctrl+C는 유지하고 Ctrl+S와 Ctrl+Z의 중단 동작을 막는다.
QuietTerminal::QuietTerminal() : fd_(open("/dev/tty", O_RDONLY | O_NONBLOCK | O_CLOEXEC)) {
  if (fd_ < 0 || tcgetpgrp(fd_) != getpgrp() || tcgetattr(fd_, &original_) < 0) {
    if (fd_ >= 0) close(fd_);
    throw std::runtime_error("Run keyboard control in the foreground of the Drone shell.");
  }
  auto settings = original_;  // 수정한 사본만 커널에 적용한다.
  settings.c_iflag &= ~IXON;
  settings.c_lflag &= ~(ICANON | ECHO | ECHONL);
  settings.c_cc[VSUSP] = 0;
  if (tcsetattr(fd_, TCSAFLUSH, &settings) < 0) {
    close(fd_);
    throw std::runtime_error("터미널 설정 실패");
  }
}

// 조종 종료 후 셸의 줄 편집과 에코를 복구한다.
QuietTerminal::~QuietTerminal() {
  tcsetattr(fd_, TCSAFLUSH, &original_);
  close(fd_);
}

// 한 주기에서 읽은 문자를 순서대로 적용하고 입력이 없어도 만료를 확인한다.
Input QuietTerminal::read() {
  char buffer[256];  // 한 번에 처리할 터미널 입력의 최대 크기다.
  const auto count = ::read(fd_, buffer, sizeof(buffer));  // 대기 없이 준비된 바이트만 가져온다.
  if (count == 0 || (count < 0 && errno != EAGAIN && errno != EINTR))
    throw std::runtime_error("Control terminal disconnected");
  return state_.apply({buffer, count > 0 ? static_cast<size_t>(count) : 0}, Clock::now());
}
}  // namespace flight
