// 격리한 ROS 문맥에서 키보드 노드의 실제 발행과 비동기 시동 요청 횟수를 검증한다.
#include "keyboard_teleop.hpp"
#include <gtest/gtest.h>

namespace flight {
// 실행기가 응답을 처리하기 전의 중복 요청과 키 자동 반복을 각각 구별한다.
TEST(Keyboard, PublishAndArm) {
  // 실행 중인 조종 노드와 토픽 및 시동 서비스를 공유하지 않도록 테스트 전용 이름 공간을 쓴다.
  const char *args[] = {"test_control", "--ros-args", "-r", "__ns:=/keyboard_input_test"};
  rclcpp::init(4, args);
  // 테스트 범위가 끝나면 검증 실패 시에도 ROS 문맥을 닫는다.
  struct Shutdown {
    // 실행기와 노드가 파괴된 뒤 전역 ROS 자원을 반환한다.
    ~Shutdown() { rclcpp::shutdown(); }
  } shutdown_guard;                                    // 먼저 생성해 가장 마지막에 정리한다.
  auto keyboard = std::make_shared<KeyboardTeleop>();  // 실제 발행자와 서비스 클라이언트를 사용한다.
  auto peer = std::make_shared<rclcpp::Node>("keyboard_input_test");  // 조종 명령을 받고 시동에 응답한다.
  Twist latest;   // 콜백에서 복사한 최신 메시지를 검사한다.
  int calls = 0;  // 서비스가 실제로 받은 요청만 센다.
  // msg의 속도와 좌표계를 검증할 때까지 구독 sub를 유지한다.
  auto sub = peer->create_subscription<Twist>("teleop/cmd_vel", 1, [&](const Twist &msg) { latest = msg; });
  // 실제 시동 대신 응답 response의 성공 플래그를 설정하고 service로 수신 대기를 유지한다.
  auto service = peer->create_service<Trigger>(
      "teleop/arm", [&](Trigger::Request::SharedPtr, Trigger::Response::SharedPtr response) {
        ++calls;
        response->success = true;
      });
  rclcpp::executors::SingleThreadedExecutor executor;  // 한 스레드에서 두 노드의 응답을 진행한다.
  executor.add_node(peer);
  executor.add_node(keyboard);
  // condition을 만족하거나 통신 제한 시간이 될 때까지 준비된 콜백을 실행한다.
  const auto wait_for = [&](const std::function<bool()> &condition) {
    const auto limit = Clock::now() + 3s;  // 미발견 상태에서 테스트가 무한 대기하지 않도록 한다.
    while (!condition() && Clock::now() < limit) executor.spin_once(10ms);
    return condition();
  };
  // 같은 프로세스의 두 엔드포인트가 서로를 발견한 뒤에만 입력을 시작한다.
  ASSERT_TRUE(wait_for([&] { return sub->get_publisher_count() && peer->count_clients("teleop/arm"); }));
  keyboard->update({'w', false});
  // 구독자가 첫 전진 명령을 실제로 받을 때까지 기다린다.
  ASSERT_TRUE(wait_for([&] { return latest.twist.linear.x == 2; }));
  EXPECT_EQ(latest.header.frame_id, "base_footprint");
  KeyState state;  // 연속 P를 하나의 요청으로 묶는다.
  const Clock::time_point start{};  // 실제 서비스 대기 시간과 분리한 입력 시각이다.
  keyboard->update(state.apply("P", start));
  keyboard->update({0, true});
  // 미응답 중의 중복 요청을 무시한다.
  ASSERT_TRUE(wait_for([&] { return calls == 1; }));
  executor.spin_all(100ms);
  keyboard->update(state.apply("p", start + 500ms));
  executor.spin_all(100ms);
  EXPECT_EQ(calls, 1);
  keyboard->update(state.apply("p", start + 750ms));
  // 입력이 만료된 뒤에는 다시 요청할 수 있다.
  EXPECT_TRUE(wait_for([&] { return calls == 2; }));
  EXPECT_EQ(latest.twist, Twist{}.twist);
}
}  // namespace flight
