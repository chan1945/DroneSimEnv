// 터미널의 마지막 조종 문자와 반복 간격을 기체 기준 속도로 변환한다.
#pragma once

#include "control.hpp"
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <chrono>
#include <string_view>

namespace flight {
using Clock = std::chrono::steady_clock;
using Twist = geometry_msgs::msg::TwistStamped;

struct Input {
  char key = 0;       // 현재 유효한 소문자 조종 키 하나이며 0은 중립이다.
  bool arm = false;   // 이번 표본에 새 시동 요청이 있으면 참이다.
};

// key가 지정한 축 하나에만 부호를 적용한다.
inline Command velocity_for_key(char key) {
  switch (key) {
    case 'w': return {2, 0, 0, 0};
    case 's': return {-2, 0, 0, 0};
    case 'a': return {0, 2, 0, 0};
    case 'd': return {0, -2, 0, 0};
    case 'r': return {0, 0, 2, 0};
    case 'f': return {0, 0, -2, 0};
    case 'q': return {0, 0, 0, turn_rate};
    case 'e': return {0, 0, 0, -turn_rate};
    default: return {};
  }
}

class KeyState {
  enum class Escape { None, Prefix, Sequence };
  Escape escape_ = Escape::None;  // 여러 읽기에 걸친 방향키·기능키의 끝 문자를 걸러낸다.
  char last_ = 0;               // 시동 키도 기록해 연속 P 요청을 억제한다.
  Clock::time_point expiry_{};  // 마지막 유효 입력을 유지하는 단조 시계 기한이다.

 public:
  // bytes를 도착 순서대로 적용하고 now가 기한에 도달하면 중립을 반환한다.
  Input apply(std::string_view bytes, Clock::time_point now) {
    using namespace std::chrono_literals;
    if (now >= expiry_) last_ = 0;
    Input result;  // 시동 요청은 새 P가 들어온 주기에만 전달한다.
    for (char key : bytes) {  // 영문 대문자와 소문자를 같은 명령으로 처리한다.
      // 방향키의 ESC [ A 또는 F1의 ESC O P를 이동이나 시동으로 해석하지 않는다.
      if (key == '\x1b') {
        escape_ = Escape::Prefix;
        continue;
      }
      if (escape_ == Escape::Prefix) {
        escape_ = (key == '[' || key == 'O') ? Escape::Sequence : Escape::None;
        continue;
      }
      if (escape_ == Escape::Sequence) {
        if (key >= '@' && key <= '~') escape_ = Escape::None;
        continue;
      }
      if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
      if (key != 'p' && velocity_for_key(key) == Command{}) continue;
      // 첫 반복 대기 시간과 이후 반복 사이의 지터를 각각 허용한다.
      expiry_ = now + (key == last_ ? 200ms : 750ms);
      if (key == 'p' && last_ != 'p') result.arm = true;
      last_ = key;
    }
    result.key = last_ == 'p' ? 0 : last_;
    return result;
  }
};

// key를 기수 기준 메시지로 바꾸고 시각은 발행 노드에서 채운다.
inline Twist make_command(char key) {
  Twist msg;  // 사용하지 않는 각속도 두 축은 기본값 0이다.
  msg.header.frame_id = "base_footprint";
  // 각 성분을 ROS의 선속도 세 축과 각속도 z에 차례로 복사한다.
  const auto [forward, left, up, ccw] = velocity_for_key(key);
  msg.twist.linear.x = forward;
  msg.twist.linear.y = left;
  msg.twist.linear.z = up;
  msg.twist.angular.z = ccw;
  return msg;
}
}  // namespace flight
