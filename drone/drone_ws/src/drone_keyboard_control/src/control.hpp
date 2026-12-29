// 기수 기준 명령을 북·동·하향(NED) 목표로 바꾸고 정지한 축의 위치를 기억한다.
#ifndef DRONE_KEYBOARD_CONTROL_SRC_CONTROL_HPP_
#define DRONE_KEYBOARD_CONTROL_SRC_CONTROL_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace flight {
using Vector = std::array<double, 3>;
using Command = std::array<double, 4>;  // 전진·좌측·상승(m/s)과 좌회전(rad/s) 순서다.
constexpr double turn_rate = M_PI / 4;  // 회전 키 한 개에 초당 45도를 적용한다.

// values의 각 성분 value를 검사해 무한대와 NaN을 거른다.
template <size_t N>  // N은 배열에서 추론한 성분 수다.
bool finite_values(const std::array<double, N> &values) {
  for (double value : values) {
    if (!std::isfinite(value)) return false;
  }
  return true;
}

struct Setpoint {
  Vector position;        // 위치를 유지할 축만 좌표를 채운다.
  Vector velocity;        // 이동·제동할 축만 속도를 채운다.
  double yaw;             // 북쪽 기준 시계 방향 목표각이다.
  double yawspeed;        // NED 부호로 변환한 회전율이다.
  bool position_control;  // 하나라도 위치 목표가 있으면 위치 제어를 선택한다.
};

struct Hold {
  std::optional<Vector> target;       // 정지 시 저장한 좌표 중 이 그룹의 축만 사용한다.
  std::optional<double> still_since;  // 연속 저속 구간의 시작을 초로 기록한다.

  // moving 입력이 끝나면 실측 speed가 낮게 유지된 시간을 now로 재고 현 위치 p를 고정한다.
  void update(bool moving, double speed, const Vector &p, double now) {
    if (moving) {
      target.reset();
      still_since.reset();
    } else if (!target) {
      if (speed > 0.1)
        still_since.reset();
      else if (!still_since)
        still_since = now;
      else if (now - *still_since >= 0.2)
        target = p;
    }
  }
};

class FlightController {
  Hold xy_;                         // 수평 두 축은 합성 속력으로 함께 제동한다.
  Hold z_;                          // 고도는 수평 이동과 독립적으로 고정한다.
  std::optional<double> yaw_;       // 마지막 목표각을 저장해 기수 흔들림을 억제한다.
  bool turning_ = false;            // 회전 키를 놓은 첫 순간을 식별한다.
  std::optional<double> previous_;  // 직전 주기의 시각으로 적분 간격을 구한다.

 public:
  // 새 좌표계의 위치 p와 방위각 heading을 고정하고 이전 제동·회전 기록을 지운다.
  void reset(const Vector &p, double heading) {
    if (!finite_values(p) || !std::isfinite(heading))
      throw std::invalid_argument("초기 위치와 방위각은 유한해야 합니다.");
    xy_ = z_ = Hold{p, std::nullopt};
    yaw_ = heading;
    turning_ = false;
    previous_.reset();
  }

  // now(초)의 위치 p, 속도 v, 실측 방위각 heading에 조종 명령 command를 적용한다.
  Setpoint step(double now, const Vector &p, const Vector &v, double heading, const Command &command) {
    if (!std::isfinite(now) || !finite_values(p) || !finite_values(v) || !std::isfinite(heading) ||
        !finite_values(command))
      throw std::invalid_argument("제어 입력과 위치 추정치는 유한해야 합니다.");
    if (!yaw_) reset(p, heading);
    // 기수 기준 앞·왼쪽·위 속도와 반시계 각속도를 각각 꺼낸다.
    const auto [forward, left, up, ccw] = command;
    xy_.update(forward || left, std::hypot(v[0], v[1]), p, now);
    z_.update(up != 0, std::abs(v[2]), p, now);

    // 기수 방향의 북·동 성분으로 전진 벡터와 왼쪽 벡터를 회전한다.
    const double north = std::cos(heading) * forward + std::sin(heading) * left;
    const double east = std::sin(heading) * forward - std::cos(heading) * left;
    // 첫 표본이나 시간 역행 때는 회전량을 더하지 않는다.
    const double elapsed = std::max(0.0, now - previous_.value_or(now));
    previous_ = now;
    if (ccw != 0) {
      if (!turning_) yaw_ = heading;
      yaw_ = std::remainder(*yaw_ - ccw * elapsed, 2 * M_PI);
    } else if (turning_) {
      yaw_ = heading;
    }
    turning_ = ccw != 0;
    // 비활성 목표를 NaN으로 보내 PX4가 같은 축의 위치와 속도를 중복 적용하지 않게 한다.
    return {{xy_.target ? (*xy_.target)[0] : NAN, xy_.target ? (*xy_.target)[1] : NAN,
             z_.target ? (*z_.target)[2] : NAN},
            {xy_.target ? NAN : north, xy_.target ? NAN : east, z_.target ? NAN : -up},
            *yaw_,
            -ccw,
            xy_.target || z_.target};
  }
};
}  // namespace flight

#endif  // DRONE_KEYBOARD_CONTROL_SRC_CONTROL_HPP_
