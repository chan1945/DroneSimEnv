// 조종 명령을 검증하고 PX4의 실제 모드·시동 상태에 따라 Offboard 목표를 발행한다.
#include "control.hpp"
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <px4_msgs/msg/offboard_control_mode.hpp>
#include <px4_msgs/msg/trajectory_setpoint.hpp>
#include <px4_msgs/msg/vehicle_command.hpp>
#include <px4_msgs/msg/vehicle_command_ack.hpp>
#include <px4_msgs/msg/vehicle_land_detected.hpp>
#include <px4_msgs/msg/vehicle_local_position.hpp>
#include <px4_msgs/msg/vehicle_status.hpp>
#include <rclcpp/rclcpp.hpp>
#include <std_srvs/srv/trigger.hpp>

namespace flight {
using namespace px4_msgs::msg;
using namespace std::chrono_literals;
using Trigger = std_srvs::srv::Trigger;
using Twist = geometry_msgs::msg::TwistStamped;
constexpr uint8_t source_component = 191;  // 온보드 컴퓨터 번호로 이 노드에 대한 ACK를 구분한다.
constexpr double input_timeout = 0.25;  // 수신 후 이 초 수를 넘긴 속도는 중립으로 바꾼다.

// 단조 시계의 초 단위 값을 반환해 시스템 시각 보정과 무관하게 타임아웃을 잰다.
double monotonic() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 추정 메시지 m에서 동일 표본의 NED 위치를 꺼낸다.
Vector position(const VehicleLocalPosition &m) { return {m.x, m.y, m.z}; }

// 추정 메시지 m에서 수평·수직 제동에 쓸 NED 속도를 꺼낸다.
Vector velocity(const VehicleLocalPosition &m) { return {m.vx, m.vy, m.vz}; }

class Px4Offboard : public rclcpp::Node {
  // 구독 핸들을 멤버에 보관해야 생성자가 끝나도 실행기가 콜백을 계속 호출한다.
  rclcpp::Subscription<VehicleStatus>::SharedPtr status_sub_;        // 모드·시동 상태를 구독한다.
  rclcpp::Subscription<VehicleLocalPosition>::SharedPtr local_sub_;  // 제어 좌표와 속도를 받는다.
  rclcpp::Subscription<VehicleLandDetected>::SharedPtr land_sub_;    // 지상 판정을 받는다.
  rclcpp::Subscription<VehicleCommandAck>::SharedPtr ack_sub_;       // 명령 거부 응답을 받는다.
  rclcpp::Subscription<Twist>::SharedPtr input_sub_;                 // 최신 조종 명령만 읽는다.
  rclcpp::Publisher<OffboardControlMode>::SharedPtr mode_pub_;       // 연속 제어 신호를 보낸다.
  rclcpp::Publisher<TrajectorySetpoint>::SharedPtr trajectory_pub_;  // 축별 목표를 보낸다.
  rclcpp::Publisher<VehicleCommand>::SharedPtr vehicle_pub_;  // 모드 전환과 시동 명령을 보낸다.
  rclcpp::Service<Trigger>::SharedPtr service_;  // 지연 응답을 보낼 서비스 객체를 유지한다.
  rclcpp::TimerBase::SharedPtr timer_;           // 50 ms마다 제어를 갱신한다.

  VehicleStatus::SharedPtr status_;        // 마지막 상태 메시지로 기체와 모드를 식별한다.
  VehicleLocalPosition::SharedPtr local_;  // 검증된 위치만 저장해 추정 실패 시 비운다.
  bool landed_ = false;                    // 지상 판정이 참일 때만 시동을 허용한다.
  Command command_{};                      // 마지막 유효 명령이며 처음에는 전 축 중립이다.
  double input_at_ = -INFINITY;            // 입력이 없으면 처음부터 만료로 판단한다.
  double status_at_ = -INFINITY;           // 상태 수신 후 2초까지 허용한다.
  double local_at_ = -INFINITY;            // 위치 수신 후 0.5초까지 허용한다.
  double landed_at_ = -INFINITY;           // 지상 판정 수신 후 2.5초까지 허용한다.
  double stream_since_ = -INFINITY;        // 끊김 없는 사전 송신 시작 시각이다.
  double last_heartbeat_ = -INFINITY;      // 직전 송신과의 간격으로 중단을 감지한다.
  std::shared_ptr<rmw_request_id_t> pending_;  // 응답을 나중에 보낼 서비스 요청의 식별자다.
  uint32_t waiting_ = 0;       // 0은 사전 송신, 그 뒤에는 확인 중인 PX4 명령 번호다.
  double deadline_ = 0;        // 각 단계마다 5초씩 확인을 기다린다.
  bool active_ = false;        // 이 서비스가 실제 시동을 확인해야 조종을 허용한다.
  bool await_liftoff_ = true;  // 첫 상승 전에는 수직 위치 대신 속도 0을 쓴다.
  FlightController control_;   // 축별 정지 위치와 기수 목표를 주기 사이에 기억한다.

  // 최근 기체 상태에서 실제 시동 완료 여부를 읽는다.
  bool armed() const { return status_ && status_->arming_state == VehicleStatus::ARMING_STATE_ARMED; }

  // 모드 명령의 수락과 별개로 실제 항법 상태를 확인한다.
  bool offboard() const { return status_ && status_->nav_state == VehicleStatus::NAVIGATION_STATE_OFFBOARD; }

  // 보관한 요청에 success와 사유 message를 보내고 다음 요청을 허용한다.
  void finish(bool success, const std::string &message) {
    if (!pending_) return;
    Trigger::Response response;  // Trigger 규격에 맞춰 결과와 설명을 함께 전달한다.
    response.success = success;
    response.message = message;
    service_->send_response(*pending_, response);
    pending_.reset();
    waiting_ = 0;
  }

  // reason을 대기자에게 알리고 이전 세션의 조종권과 연속 송신 기록을 지운다.
  void relinquish(const std::string &reason) {
    if (active_) RCLCPP_WARN(get_logger(), "%s", reason.c_str());
    active_ = false;
    await_liftoff_ = true;
    command_ = {};
    input_at_ = stream_since_ = last_heartbeat_ = -INFINITY;
    finish(false, reason);
  }

  // 상태 msg의 실제 모드나 시동이 바뀌면 즉시 기존 조종권을 해제한다.
  void on_status(VehicleStatus::SharedPtr msg) {
    status_ = msg;
    status_at_ = monotonic();
    if (msg->failsafe || (active_ && !(armed() && offboard()))) relinquish("PX4 비행 상태가 변경되었습니다.");
  }

  // 표본 msg의 유효 플래그와 수치를 확인하고 좌표계가 바뀌면 목표를 재설정한다.
  void on_local(VehicleLocalPosition::SharedPtr msg) {
    if (!msg->xy_valid || !msg->z_valid || !msg->v_xy_valid || !msg->v_z_valid ||
        !finite_values(position(*msg)) || !finite_values(velocity(*msg)) || !std::isfinite(msg->heading)) {
      local_.reset();
      relinquish("PX4 위치 또는 방위각 추정이 유효하지 않습니다.");
      return;
    }
    if (!local_ || msg->xy_reset_counter != local_->xy_reset_counter ||
        msg->z_reset_counter != local_->z_reset_counter ||
        msg->heading_reset_counter != local_->heading_reset_counter)
      control_.reset(position(*msg), msg->heading);
    local_ = msg;
    local_at_ = monotonic();
  }

  // msg가 다른 컴포넌트나 이전 단계의 응답이면 무시한다. 수락 후에도 실제 상태를 기다린다.
  void on_ack(const VehicleCommandAck &msg) {
    if (!pending_ || !waiting_ || msg.command != waiting_ || msg.target_component != source_component ||
        msg.target_system != status_->system_id)
      return;
    if (msg.result != VehicleCommandAck::VEHICLE_CMD_RESULT_ACCEPTED &&
        msg.result != VehicleCommandAck::VEHICLE_CMD_RESULT_IN_PROGRESS)
      finish(false, "PX4 명령 " + std::to_string(msg.command) + " 거부 (결과 " + std::to_string(msg.result) +
                        ", 사유 " + std::to_string(msg.result_param1) + ").");
  }

  // msg의 발생 시각은 ROS 시계와 비교하고 수신 이후 경과 시간은 단조 시계로 잰다.
  void on_input(const Twist &msg) {
    const auto &linear = msg.twist.linear;    // 기수 기준 이동 속도 세 축이다.
    const auto &angular = msg.twist.angular;  // 회전은 z축만 허용한다.
    const Command values{linear.x, linear.y, linear.z, angular.z};  // 계산기와 같은 순서로 묶는다.
    const auto &stamp = msg.header.stamp;  // 음수 초도 직접 계산해 잘못된 시각을 입력 검사에서 거른다.
    const double age =
        now().nanoseconds() * 1e-9 - (stamp.sec + stamp.nanosec * 1e-9);  // 큐 지연을 초로 구한다.
    if (msg.header.frame_id != "base_footprint" || !finite_values(values) || age < -0.05 ||
        age > input_timeout || angular.x != 0 || angular.y != 0 ||
        std::hypot(linear.x, linear.y, linear.z) > 2.000001 || std::abs(angular.z) > turn_rate + 1e-6) {
      command_ = {};
      input_at_ = -INFINITY;
      return;
    }
    command_ = values;
    input_at_ = monotonic();
  }

  // 시각 time을 기준으로 최초 요청과 진행 중 요청에 동일한 지상·중립 조건을 적용한다.
  std::string refusal(double time) const {
    if (!status_ || !local_ || status_->failsafe || time - status_at_ > 2 || time - local_at_ > 0.5)
      return "PX4 상태 및 유효한 위치 추정을 기다리십시오.";
    if (time - landed_at_ > 2.5 || !landed_) return "PX4의 지상 판정이 필요합니다.";
    if (time - input_at_ > input_timeout || command_ != Command{})
      return "조종 창에서 이동 키를 모두 놓은 뒤 P를 누르십시오.";
    return {};
  }

  // id를 저장하면 콜백은 즉시 반환하고 이후 타이머나 ACK 콜백이 같은 요청에 응답한다.
  void on_arm(std::shared_ptr<rmw_request_id_t> id) {
    if (pending_) {
      Trigger::Response busy;  // 새 요청의 ID에만 거절을 보내 기존 요청을 유지한다.
      busy.message = "다른 시동 요청을 처리 중입니다.";
      service_->send_response(*id, busy);
      return;
    }
    pending_ = id;
    const double time = monotonic();    // 사전 송신을 기다리는 첫 단계의 기준 시각이다.
    const auto reason = refusal(time);  // 현재 시동 조건에서 부족한 항목을 찾는다.
    if (armed())
      finish(active_ && offboard(), "이미 시동 중입니다.");
    else if (!reason.empty())
      finish(false, reason);
    else
      deadline_ = time + 5;
  }

  // command 번호와 param2 모드 값을 기체에 한 번 보내고 다음 확인 기한을 시작한다.
  void send_command(uint32_t command, float param2 = 0) {
    VehicleCommand msg;  // 최근 상태에서 대상 ID를 복사하고 외부 명령임을 표시한다.
    msg.timestamp = now().nanoseconds() / 1000;
    msg.command = waiting_ = command;
    msg.param1 = 1;
    msg.param2 = param2;
    msg.target_system = msg.source_system = status_->system_id;
    msg.target_component = status_->component_id;
    msg.source_component = source_component;
    msg.from_external = true;
    deadline_ = monotonic() + 5;
    vehicle_pub_->publish(msg);
  }

  // time마다 사전 송신 → 실제 Offboard 진입 → 실제 시동 확인 순으로 한 단계씩 진행한다.
  void advance_arm(double time) {
    const auto reason = refusal(time);  // 대기 중에도 키 입력이나 지상 판정 변화를 확인한다.
    if (!reason.empty())
      finish(false, reason);
    else if (time >= deadline_)
      finish(false, "PX4 시동 절차 확인 시간이 초과되었습니다.");
    else if (waiting_ == VehicleCommand::VEHICLE_CMD_COMPONENT_ARM_DISARM) {
      if (!offboard())
        finish(false, "시동 확인 중 PX4가 Offboard 모드를 벗어났습니다.");
      else if (armed()) {
        active_ = true;
        await_liftoff_ = true;
        control_.reset(position(*local_), local_->heading);
        finish(true, "Offboard 시동 완료. Shift를 눌러 이륙하십시오.");
      }
    } else if (time - stream_since_ >= 1.1) {
      if (offboard())
        send_command(VehicleCommand::VEHICLE_CMD_COMPONENT_ARM_DISARM);
      else if (!waiting_)
        send_command(VehicleCommand::VEHICLE_CMD_DO_SET_MODE, 6);
    }
  }

  // 제어 주기마다 연결을 검사하고 heartbeat를 먼저 보낸 뒤 조종권이 있을 때만 궤적을 보낸다.
  void tick() {
    const double time = monotonic();  // 한 주기의 신선도와 적분 시간을 동일한 시각으로 계산한다.
    if (!local_ || !status_ || status_->failsafe || time - local_at_ > 0.5 || time - status_at_ > 2) {
      relinquish("PX4 상태 또는 위치 추정 연결이 끊겼습니다.");
      return;
    }
    if (armed() && !active_ && !pending_) return;
    if (time - last_heartbeat_ >= 0.5) stream_since_ = time;
    last_heartbeat_ = time;
    if (pending_) advance_arm(time);

    // 조종권이 있고 입력이 신선한 동안만 마지막 명령을 사용한다.
    Command input = active_ && time - input_at_ <= input_timeout ? command_ : Command{};
    if (input[2] > 0) await_liftoff_ = false;
    const auto p = position(*local_);  // 지상 대기와 계산에 같은 위치 표본을 사용한다.
    if (await_liftoff_) {
      control_.reset(p, local_->heading);
      input = {};
    }
    // 하나라도 정지한 축이 있으면 위치 제어로 진입하고 이동 축은 속도로 지정한다.
    const auto target = control_.step(time, p, velocity(*local_), local_->heading, input);
    OffboardControlMode mode;  // PX4에 제어기가 살아 있음을 20 Hz로 알린다.
    mode.timestamp = now().nanoseconds() / 1000;
    mode.position = target.position_control;
    mode.velocity = !mode.position;
    mode_pub_->publish(mode);
    if (!offboard() || !(active_ || pending_)) return;

    TrajectorySetpoint trajectory;  // 계산기의 double 값을 PX4 메시지의 float 배열에 복사한다.
    trajectory.timestamp = mode.timestamp;
    std::copy(target.position.begin(), target.position.end(), trajectory.position.begin());
    std::copy(target.velocity.begin(), target.velocity.end(), trajectory.velocity.begin());
    if (await_liftoff_) {
      // 지상 추정 고도의 흔들림이 이륙 명령으로 바뀌지 않도록 수직 속도만 고정한다.
      trajectory.position[2] = NAN;
      trajectory.velocity[2] = 0;
    }
    trajectory.acceleration.fill(NAN);
    trajectory.jerk.fill(NAN);
    trajectory.yaw = target.yaw;
    trajectory.yawspeed = target.yawspeed;
    trajectory_pub_->publish(trajectory);
  }

 public:
  // this를 캡처한 람다는 실행기가 메시지를 받을 때 이 객체의 멤버 함수를 호출한다.
  // 단일 스레드에서 구독·서비스·타이머가 차례로 실행되므로 같은 상태를 잠금 없이 공유한다.
  Px4Offboard() : Node("px4_offboard") {
    mode_pub_ = create_publisher<OffboardControlMode>("/fmu/in/offboard_control_mode", 1);
    trajectory_pub_ = create_publisher<TrajectorySetpoint>("/fmu/in/trajectory_setpoint", 1);
    vehicle_pub_ = create_publisher<VehicleCommand>("/fmu/in/vehicle_command", 1);
    const auto qos = rclcpp::SensorDataQoS();  // PX4의 best effort 센서 송신과 호환된다.
    // msg의 공유 포인터를 노드에 저장해 콜백이 끝난 뒤에도 상태를 읽는다.
    status_sub_ = create_subscription<VehicleStatus>(
        "/fmu/out/vehicle_status_v1", qos, [this](VehicleStatus::SharedPtr msg) { on_status(msg); });
    // msg를 검증한 뒤 최신 위치 표본으로 교체한다.
    local_sub_ = create_subscription<VehicleLocalPosition>(
        "/fmu/out/vehicle_local_position", qos,
        [this](VehicleLocalPosition::SharedPtr msg) { on_local(msg); });
    // msg에서 지상 판정만 복사하고 이 노드에서 받은 시각을 붙인다.
    land_sub_ = create_subscription<VehicleLandDetected>("/fmu/out/vehicle_land_detected", qos,
                                                         [this](const VehicleLandDetected &msg) {
                                                           landed_ = msg.landed;
                                                           landed_at_ = monotonic();
                                                         });
    // msg는 콜백 동안만 참조해 현재 명령의 거부 여부를 판독한다.
    ack_sub_ = create_subscription<VehicleCommandAck>("/fmu/out/vehicle_command_ack", qos,
                                                      [this](const VehicleCommandAck &msg) { on_ack(msg); });
    // msg의 속도 값만 복사하므로 콜백 이후 메시지를 보관할 필요가 없다.
    input_sub_ = create_subscription<Twist>("teleop/cmd_vel", 1, [this](const Twist &msg) { on_input(msg); });
    // 응답 인자를 생략한 rclcpp 지연 응답 형식이다. 빈 요청 본문 대신 id로 호출자를 찾는다.
    service_ = create_service<Trigger>("teleop/arm", [this](std::shared_ptr<rmw_request_id_t> id,
                                                            Trigger::Request::SharedPtr) { on_arm(id); });
    // 타이머가 이 객체의 최신 표본과 시동 진행 상태를 읽어 다음 목표를 계산한다.
    timer_ = create_timer(50ms, [this] { tick(); });
  }
};
}  // namespace flight

// argc와 argv를 ROS 초기화에 전달하고 단일 스레드로 콜백을 직렬 실행한다.
int main(int argc, char **argv) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<flight::Px4Offboard>());
  rclcpp::shutdown();
}
