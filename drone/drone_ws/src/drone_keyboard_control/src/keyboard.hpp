// X11에서 받은 물리 키의 반복·포커스를 처리하고 ROS 속도 메시지를 만든다.
#ifndef DRONE_KEYBOARD_CONTROL_SRC_KEYBOARD_HPP_
#define DRONE_KEYBOARD_CONTROL_SRC_KEYBOARD_HPP_

#include "control.hpp"
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <functional>
#include <map>
#include <set>
#include <vector>

namespace flight {
enum class Key { W, S, A, D, Q, E, P, ShiftL, ShiftR, CtrlL, CtrlR };
using Keys = std::set<Key>;
using Twist = geometry_msgs::msg::TwistStamped;

struct Input {
  Keys pressed;      // 이번 표본에서 계속 눌려 있는 키를 중복 없이 담는다.
  bool arm = false;  // P가 새로 눌린 주기에만 참이다.
};

struct Event {
  bool down;           // 누름은 참, 해제는 거짓으로 기록한다.
  unsigned code;       // 수식 키에 관계없이 같은 물리 키를 가리킨다.
  unsigned long time;  // 같은 시각의 해제·누름 쌍으로 자동 반복을 찾는다.
};

class KeyState {
  bool active_ = false;         // 창과 pane이 모두 활성인 연속 구간을 표시한다.
  std::set<unsigned> blocked_;  // 활성화 전부터 누른 키는 실제 해제까지 차단한다.
  std::set<unsigned> held_;     // 서로 다른 키코드를 따로 추적해 해제를 처리한다.

 public:
  std::map<unsigned, Key> codes;  // 기본 기호가 조종 키인 코드만 등록한다.

  // 포커스를 잃으면 직전 창에서 시작한 입력을 모두 폐기한다.
  void deactivate() {
    active_ = false;
    held_.clear();
  }

  // 첫 활성 주기에는 현재 키맵 bitmap을 읽어 기존 누름을 차단한다.
  bool activate_if_needed(const std::function<std::set<unsigned>()> &snapshot) {
    if (active_) return false;
    blocked_ = snapshot();
    active_ = true;
    return true;
  }

  // events를 시간순으로 읽어 실제 눌림 상태와 한 주기 안의 짧은 P 입력까지 반환한다.
  Input apply(const std::vector<Event> &events) {
    Input result;  // 매 표본마다 시동 에지를 초기화한다.
    // i로 다음 이벤트를 미리 보아 자동 반복이 실제 해제로 처리되는 것을 막는다.
    for (size_t i = 0; i < events.size(); ++i) {
      const auto &event = events[i];  // 현재 물리 키의 누름 또는 해제다.
      const auto code = event.code;   // 차단 집합과 눌림 집합을 같은 번호로 조회한다.
      if (!codes.count(code)) continue;
      if (!event.down) {
        if (i + 1 < events.size()) {
          const auto &next = events[i + 1];  // 서버가 연달아 보낸 반복 누름 후보이다.
          if (next.down && next.code == code && next.time == event.time) continue;
        }
        blocked_.erase(code);
        held_.erase(code);
      } else if (!blocked_.count(code) && held_.insert(code).second && codes.at(code) == Key::P) {
        result.arm = true;
      }
    }
    // code별 기본 기호를 모아 같은 역할의 중복 키를 한 번만 반영한다.
    for (auto code : held_) result.pressed.insert(codes.at(code));
    return result;
  }
};

// keys의 반대 방향은 상쇄하고 세 이동 축의 합성 속력을 2 m/s로 맞춘다.
inline Command velocity_for_keys(const Keys &keys) {
  // key가 집합에 있으면 정수 1로 바꿔 부호 있는 뺄셈에 쓴다.
  const auto down = [&](Key key) { return keys.count(key) != 0; };
  const int forward = down(Key::W) - down(Key::S);  // 기수 방향을 양수로 둔다.
  const int left = down(Key::A) - down(Key::D);     // 왼쪽 이동을 양수로 둔다.
  // 양쪽 수식 키는 OR로 묶어 한 방향을 두 번 더하지 않는다.
  const int up = (down(Key::ShiftL) || down(Key::ShiftR)) - (down(Key::CtrlL) || down(Key::CtrlR));
  const double length = std::hypot(forward, left, up);  // 대각선의 길이를 계산한다.
  const double scale = length ? 2 / length : 0;         // 중립일 때 0으로 나누지 않는다.
  return {forward * scale, left * scale, up * scale, (down(Key::Q) - down(Key::E)) * turn_rate};
}

// keys를 기수 기준 메시지로 바꾸고 시각은 발행 노드에서 채운다.
inline Twist make_command(const Keys &keys) {
  Twist msg;  // 사용하지 않는 각속도 두 축은 기본값 0이다.
  msg.header.frame_id = "base_footprint";
  // 각 성분을 ROS의 선속도 세 축과 각속도 z에 차례로 복사한다.
  const auto [forward, left, up, ccw] = velocity_for_keys(keys);
  msg.twist.linear.x = forward;
  msg.twist.linear.y = left;
  msg.twist.linear.z = up;
  msg.twist.angular.z = ccw;
  return msg;
}
}  // namespace flight

#endif  // DRONE_KEYBOARD_CONTROL_SRC_KEYBOARD_HPP_
