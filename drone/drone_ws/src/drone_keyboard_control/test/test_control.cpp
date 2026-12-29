// 실제 비행 없이 조합 키, 포커스 복귀, NED 변환과 축별 정지 목표를 검증한다.
#include "keyboard.hpp"
#include <gtest/gtest.h>

namespace flight {
const Vector origin{};    // 원점 위치와 세 축 정지 속도를 공통으로 나타낸다.
const Command neutral{};  // 이동과 회전이 모두 없는 표본이다.

// 반대 키 상쇄, 양쪽 수식 키, 대각선 속력과 회전 부호를 확인한다.
TEST(Keyboard, Chords) {
  const double diagonal = 2 / std::sqrt(2);  // 대각선에서 각 축이 담당할 속력이다.
  EXPECT_EQ(velocity_for_keys({Key::S, Key::A}), (Command{-diagonal, diagonal, 0, 0}));
  EXPECT_EQ(velocity_for_keys({Key::W, Key::D, Key::Q}), (Command{diagonal, -diagonal, 0, M_PI / 4}));
  EXPECT_EQ(velocity_for_keys({Key::W, Key::ShiftR, Key::E}), (Command{diagonal, 0, diagonal, -M_PI / 4}));
  EXPECT_EQ(velocity_for_keys({Key::ShiftL, Key::ShiftR}), (Command{0, 0, 2, 0}));
  EXPECT_EQ(velocity_for_keys({Key::CtrlR}), (Command{0, 0, -2, 0}));
  EXPECT_EQ(velocity_for_keys({Key::W, Key::S, Key::A, Key::D, Key::ShiftL, Key::CtrlL, Key::Q, Key::E}),
            neutral);
}

// 키코드 표본으로 발행 직전 메시지를 검사하고 포커스 복귀 시 반복 입력을 차단한다.
TEST(Keyboard, FocusAndRepeat) {
  KeyState state;  // 실제 X 서버 대신 세 물리 키만 등록해 같은 상태 전이를 실행한다.
  state.codes = {{25, Key::W}, {33, Key::P}, {50, Key::ShiftL}};
  // 최초 활성화 시 누른 키가 없는 서버 스냅샷을 반환한다.
  ASSERT_TRUE(state.activate_if_needed([] { return std::set<unsigned>{}; }));
  const auto moving =
      make_command(state.apply({{true, 25, 10}, {true, 50, 11}}).pressed);  // W+Shift 메시지다.
  EXPECT_EQ(moving.header.frame_id, "base_footprint");
  EXPECT_NEAR(moving.twist.linear.x, std::sqrt(2), 1e-9);
  EXPECT_NEAR(moving.twist.linear.z, std::sqrt(2), 1e-9);
  const auto forward = make_command(state.apply({{false, 50, 20}}).pressed);  // Shift만 해제한다.
  EXPECT_EQ(forward.twist.linear.x, 2);
  EXPECT_EQ(forward.twist.linear.y, 0);
  EXPECT_EQ(forward.twist.linear.z, 0);
  state.deactivate();
  EXPECT_EQ(make_command(state.apply({}).pressed).twist, Twist{}.twist);
  // 복귀할 때 이미 누른 W를 서버 키맵으로 재현한다.
  ASSERT_TRUE(state.activate_if_needed([] { return std::set<unsigned>{25}; }));
  EXPECT_EQ(make_command(state.apply({{false, 25, 30}, {true, 25, 30}}).pressed).twist, Twist{}.twist);
  EXPECT_EQ(make_command(state.apply({{false, 25, 40}, {true, 25, 41}}).pressed).twist.linear.x, 2);
  EXPECT_TRUE(state.apply({{true, 33, 50}}).arm);
  EXPECT_FALSE(state.apply({{false, 33, 60}, {true, 33, 60}}).arm);
  EXPECT_TRUE(state.apply({{false, 33, 70}, {true, 33, 71}, {false, 33, 72}}).arm);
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
