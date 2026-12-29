// 키 상태를 ROS 속도 토픽과 비동기 시동 서비스로 연결하는 노드다.
#ifndef DRONE_KEYBOARD_CONTROL_SRC_KEYBOARD_TELEOP_HPP_
#define DRONE_KEYBOARD_CONTROL_SRC_KEYBOARD_TELEOP_HPP_

#include "keyboard.hpp"
#include <functional>
#include <rclcpp/rclcpp.hpp>
#include <std_srvs/srv/trigger.hpp>
#include <chrono>

namespace flight {
using namespace std::chrono_literals;
using Trigger = std_srvs::srv::Trigger;
using Clock = std::chrono::steady_clock;

class KeyboardTeleop : public rclcpp::Node {
  rclcpp::Publisher<Twist>::SharedPtr commands_;  // 큐에 최신 속도 한 건만 남긴다.
  rclcpp::Client<Trigger>::SharedPtr client_;     // 빈 요청을 보내 PX4의 확인 결과를 받는다.
  std::optional<int64_t> pending_;  // 미완료 요청 번호로 중복 호출을 막고 시간 초과 시 제거한다.
  Clock::time_point deadline_{};      // 시동 응답을 기다릴 마지막 단조 시각이다.
  Keys pressed_;                      // 마지막 발행 키와 새 표본을 비교해 변화를 찾는다.
  Clock::time_point next_publish_{};  // 키를 유지해도 50 ms마다 발행한다.

  // 서비스가 준비되면 요청만 등록하고 입력 루프에 즉시 실행권을 돌려준다.
  void request_arm() {
    if (pending_) return;
    if (!client_->service_is_ready()) {
      RCLCPP_WARN(get_logger(), "Arm service unavailable. Check px4_offboard, then press P again.");
      return;
    }
    // this는 요청한 노드의 주소다. 같은 스레드의 spin_some이 응답을 받을 때
    // 이 람다를 호출하므로 입력 루프에서 쓰는 pending_을 직접 비울 수 있다.
    // future는 이미 도착한 서비스 응답을 꺼내는 핸들이다.
    const auto request = client_->async_send_request(
        std::make_shared<Trigger::Request>(), [this](rclcpp::Client<Trigger>::SharedFuture future) {
          pending_.reset();
          try {
            const auto result = future.get();  // 실제 시동 성공 여부와 사유를 읽는다.
            RCLCPP_INFO(get_logger(), "%s: %s", result->success ? "Armed" : "Arm failed",
                        result->message.c_str());
          } catch (const std::exception &error) {  // error의 통신 실패 사유를 표시해 재시도를 안내한다.
            RCLCPP_ERROR(get_logger(), "Arm service error: %s", error.what());
          }
        });
    pending_ = request.request_id;
    deadline_ = Clock::now() + 15s;
    RCLCPP_INFO(get_logger(), "Waiting for PX4 to confirm arming...");
  }

 public:
  // 노드 이름과 상대 경로를 유지해 기존 네임스페이스와 재매핑을 적용한다.
  KeyboardTeleop() : Node("keyboard_teleop") {
    commands_ = create_publisher<Twist>("teleop/cmd_vel", 1);
    client_ = create_client<Trigger>("teleop/arm");
  }

  // input의 변화는 즉시 발행하며 종료할 때는 force로 중립 발행을 보장한다.
  void update(const Input &input, bool force = false) {
    const auto time = Clock::now();  // 서비스와 발행 제한 시간을 단조 시계로 비교한다.
    if (force || input.pressed != pressed_ || time >= next_publish_) {
      pressed_ = input.pressed;
      auto msg = make_command(pressed_);  // 현재 키 상태를 메시지 한 건으로 변환한다.
      msg.header.stamp = now();
      commands_->publish(msg);
      next_publish_ = time + 50ms;
    }
    if (input.arm) request_arm();
    if (pending_ && time >= deadline_) {
      client_->remove_pending_request(*pending_);
      pending_.reset();
      RCLCPP_WARN(get_logger(), "Arm response timed out. Check PX4 status.");
    }
  }
};

}  // namespace flight

#endif  // DRONE_KEYBOARD_CONTROL_SRC_KEYBOARD_TELEOP_HPP_
