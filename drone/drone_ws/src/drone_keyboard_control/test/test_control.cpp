// 단일 키 입력, 반복 만료, NED 변환과 축별 정지 목표를 검증한다.
#include "keyboard.hpp"
#include <gtest/gtest.h>

namespace flight {
const Vector origin{};    // 원점 위치와 세 축 정지 속도를 공통으로 나타낸다.
const Command neutral{};  // 이동과 회전이 모두 없는 표본이다.

// 모든 키의 축과 방향, 한 번에 여러 문자가 도착할 때 마지막 명령을 확인한다.
TEST(Keyboard, SingleAxis) {
  EXPECT_EQ(velocity_for_key('w'), (Command{2, 0, 0, 0}));
  EXPECT_EQ(velocity_for_key('s'), (Command{-2, 0, 0, 0}));
  EXPECT_EQ(velocity_for_key('a'), (Command{0, 2, 0, 0}));
  EXPECT_EQ(velocity_for_key('d'), (Command{0, -2, 0, 0}));
  EXPECT_EQ(velocity_for_key('r'), (Command{0, 0, 2, 0}));
  EXPECT_EQ(velocity_for_key('f'), (Command{0, 0, -2, 0}));
  EXPECT_EQ(velocity_for_key('q'), (Command{0, 0, 0, M_PI / 4}));
  EXPECT_EQ(velocity_for_key('e'), (Command{0, 0, 0, -M_PI / 4}));
  KeyState state;  // 같은 읽기에 포함된 마지막 유효 키를 확인한다.
  EXPECT_EQ(state.apply("WdrQ?", {}).key, 'q');
}

// 두 번으로 나뉜 방향키와 기능키가 이동 또는 시동을 유발하지 않게 한다.
TEST(Keyboard, EscapeSequences) {
  KeyState state;  // 잘린 제어 시퀀스를 다음 표본까지 기억한다.
  EXPECT_EQ(state.apply("\x1b[", {}).key, 0);
  EXPECT_EQ(state.apply("A", {}).key, 0);
  EXPECT_FALSE(state.apply("\x1bOP", {}).arm);
  EXPECT_EQ(state.apply("\x1b[1;2Dw", {}).key, 'w');
}

// 최초 반복 전과 반복 중 만료 경계를 실제 대기 없이 검사한다.
TEST(Keyboard, RepeatDelay) {
  using namespace std::chrono_literals;
  KeyState state;  // 시간 경과에 따른 마지막 키를 추적한다.
  const Clock::time_point start{};  // 단조 시계의 기준점이다.
  EXPECT_EQ(state.apply("w", start).key, 'w');
  EXPECT_EQ(state.apply("", start + 500ms).key, 'w');
  EXPECT_EQ(state.apply("W", start + 600ms).key, 'w');
  EXPECT_EQ(state.apply("", start + 799ms).key, 'w');
  EXPECT_EQ(state.apply("", start + 800ms).key, 0);
  EXPECT_EQ(state.apply("a", start + 900ms).key, 'a');
  EXPECT_EQ(state.apply("?", start + 1650ms).key, 0);
  EXPECT_EQ(state.apply("rr", start + 1700ms).key, 'r');
  EXPECT_EQ(state.apply("E", start + 1800ms).key, 'e');
  EXPECT_EQ(state.apply("", start + 2300ms).key, 'e');
  EXPECT_EQ(state.apply("", start + 2550ms).key, 0);
}

// 지상 위치를 유지하고 회전 해제 순간의 실측 기수를 고정한다.
TEST(Flight, PositionAndYaw) {
  FlightController control;  // 회전 시작과 끝을 연속 표본으로 관찰한다.
  control.reset(origin, 0);
  const auto hold = control.step(1, {1, 2, 0}, origin, 0, neutral);  // 원점에서 밀린 상태다.
  EXPECT_EQ(hold.position, origin);
  EXPECT_TRUE(hold.position_control);
  for (double speed : hold.velocity) EXPECT_TRUE(std::isnan(speed));  // 각 speed가 비활성인지 본다.
  const auto turning = control.step(1.05, origin, origin, 0, {0, 0, 0, M_PI / 4});  // 50 ms 좌회전한다.
  EXPECT_EQ(turning.position, origin);
  EXPECT_DOUBLE_EQ(turning.yawspeed, -M_PI / 4);
  EXPECT_NEAR(turning.yaw, -M_PI / 4 * 0.05, 1e-9);
  const auto released = control.step(1.1, origin, origin, -0.03, neutral);  // 이 표본의 기수를 고정한다.
  EXPECT_EQ(released.yaw, -0.03);
  EXPECT_EQ(released.yawspeed, 0);
  EXPECT_EQ(control.step(1.2, origin, origin, -0.06, neutral).yaw, released.yaw);
}

// 기수가 동쪽에서 남쪽으로 바뀌어도 3축 합성 속력과 회전 부호를 유지한다.
TEST(Flight, HeadingTransform) {
  FlightController control;                   // 같은 키를 유지한 두 방위각을 비교한다.
  const double component = 2 / std::sqrt(3);  // 세 방향에 같은 속력을 배분한다.
  const Command input{component, component, component, -M_PI / 4};  // 전진·좌측·상승과 우회전을 합친다.
  const auto east = control.step(0, origin, origin, M_PI / 2, input);  // 동쪽을 기준으로 이동한다.
  const auto south = control.step(0.1, origin, origin, M_PI, input);  // 남쪽을 기준으로 다시 계산한다.
  EXPECT_NEAR(east.velocity[0], component, 1e-9);
  EXPECT_NEAR(east.velocity[1], component, 1e-9);
  EXPECT_EQ(east.velocity[2], -component);
  EXPECT_NEAR(std::hypot(east.velocity[0], east.velocity[1], east.velocity[2]), 2, 1e-9);
  EXPECT_NEAR(south.velocity[0], -component, 1e-9);
  EXPECT_NEAR(south.velocity[1], component, 1e-9);
  EXPECT_EQ(south.yawspeed, M_PI / 4);
  EXPECT_FALSE(south.position_control);
  for (double axis : south.position) EXPECT_TRUE(std::isnan(axis));  // 이동 중 각 axis 위치는 비운다.
}

// 상승을 놓아도 전진은 유지하고 도중에 속력이 커지면 정지 시간을 다시 잰다.
TEST(Flight, VerticalBrake) {
  FlightController control;           // 시간 순서대로 수직 제동 이력을 누적한다.
  const Command forward{2, 0, 0, 0};  // 상승을 해제한 뒤 전진만 지속한다.
  control.step(0, origin, origin, 0, {std::sqrt(2), 0, std::sqrt(2), 0});
  const auto braking = control.step(1, {1, 0, -1}, {2, 0, -0.3}, 0, forward);  // 고도 고정 전 감속한다.
  EXPECT_EQ(braking.velocity, (Vector{2, 0, 0}));
  EXPECT_TRUE(std::isnan(braking.position[2]));
  control.step(1.1, {1.2, 0, -1.1}, {2, 0, -0.05}, 0, forward);
  control.step(1.25, {1.5, 0, -1.2}, {2, 0, -0.11}, 0, forward);
  control.step(1.4, {1.8, 0, -1.3}, {2, 0, -0.05}, 0, forward);
  EXPECT_TRUE(std::isnan(control.step(1.55, {2.1, 0, -1.31}, {2, 0, -0.05}, 0, forward).position[2]));
  const auto held = control.step(1.65, {2.3, 0, -1.32}, {2, 0, 0}, 0, forward);  // 연속 0.2초 뒤 고정한다.
  EXPECT_EQ(held.position[2], -1.32);
  EXPECT_TRUE(std::isnan(held.velocity[2]));
  EXPECT_EQ(held.velocity[0], 2);
  EXPECT_TRUE(held.position_control);
  EXPECT_EQ(control.step(1.75, {2.5, 0, -1.5}, {2, 0, -0.2}, 0, forward).position[2], -1.32);
}

// 하강을 유지하면서 수평 합성 속력이 낮아져야만 XY 위치를 고정한다.
TEST(Flight, HorizontalBrake) {
  FlightController control;             // 수평 정지 판정 전후의 목표를 추적한다.
  const Command descend{0, 0, -2, 0};   // 하강은 NED에서 양의 속도가 된다.
  const Vector rolling{0.09, 0.09, 2};  // 개별 성분은 작아도 수평 합은 임계값을 넘는다.
  control.step(0, origin, origin, 0, {2, 0, 0, 0});
  control.step(1, origin, rolling, 0, descend);
  control.step(1.25, {1, 2, 1}, rolling, 0, descend);
  EXPECT_EQ(control.step(1.4, {1.1, 2.1, 1.3}, {0.01, 0.01, 2}, 0, descend).velocity, (Vector{0, 0, 2}));
  const auto held = control.step(1.65, {1.2, 2.2, 1.8}, {0, 0, 2}, 0, descend);  // 이때 XY를 저장한다.
  const auto later =
      control.step(1.75, {1.5, 2.5, 2}, {0, 0, 2}, 0, descend);  // 이후 밀려도 고정점을 유지한다.
  EXPECT_EQ(held.position[0], 1.2);
  EXPECT_EQ(held.position[1], 2.2);
  EXPECT_EQ(later.position[0], held.position[0]);
  EXPECT_EQ(later.position[1], held.position[1]);
  EXPECT_TRUE(std::isnan(held.velocity[0]));
  EXPECT_TRUE(std::isnan(held.velocity[1]));
  EXPECT_EQ(held.velocity[2], 2);
}

// 초기화가 과거 목표를 버리고 비정상 측정치를 거부하는지 확인한다.
TEST(Flight, Reset) {
  FlightController control;  // 원점에서 시작해 다른 좌표계로 바꾼다.
  control.reset(origin, 0);
  const Vector home{12, 32, -3};  // 재시동할 때의 새 추정 위치다.
  control.reset(home, 1.2);
  const auto held = control.step(100, home, origin, 1.2, neutral);  // 새 목표를 중립으로 유지한다.
  EXPECT_EQ(held.position, home);
  EXPECT_EQ(held.yaw, 1.2);
  EXPECT_THROW(control.step(101, home, origin, NAN, neutral), std::invalid_argument);
}
}  // namespace flight
