# DroneSimEnv 아키텍처

이 저장소는 한 호스트에서 X500의 물리 환경과 비행 제어기(PX4 SITL)를 실행한다. 개발자가 보는 기체 상태에는 세 가지 출처가 있다. QGroundControl(QGC)의 텔레메트리는 PX4의 MAVLink에서, ROS 2의 비행 상태는 PX4의 uXRCE-DDS 클라이언트에서, RViz2의 깊이 영상과 시계는 Gazebo에서 온다. 기능을 바꾸거나 장애를 좁힐 때는 먼저 다루는 데이터의 출처를 고른다.

## 실행 구조와 데이터 방향

사각 경계 하나가 Compose 서비스 하나다. 화살표는 데이터의 송신자에서 수신자로 향한다. 그림은 기본 모델에서 키보드 launch를 실행하고 RViz2에서 카메라 토픽을 구독한 경우다. 포트 번호는 해당 데이터를 **받는 쪽**의 포트다.

```mermaid
flowchart TB
    subgraph simulation["simulation · 가상 기체와 환경"]
        GZ["Gazebo Harmonic · X500 깊이 카메라 모델"]
        PX["PX4 SITL · 비행 제어 / gz_bridge / uXRCE-DDS 클라이언트"]
        BR["gazebo_bridge · ros_gz_bridge의 parameter_bridge"]
    end
    subgraph ground["ground · 지상국"]
        QGC["QGroundControl"]
    end
    subgraph communication["communication · PX4와 DDS 연결"]
        AG["MicroXRCEAgent"]
    end
    subgraph drone["drone · 기체 측 ROS 2 앱"]
        RV["RViz2"]
        KEY["keyboard_teleop · xterm 키 입력"]
        OFF["px4_offboard · 제어 루프"]
    end

    GZ -->|"가상 IMU·기압 측정값"| PX
    PX -->|"모터 속도 명령"| GZ
    PX -->|"MAVLink 상태·위치 / QGC 수신 UDP 14550"| QGC
    QGC -->|"MAVLink 명령·파라미터 요청"| PX

    PX -->|"XRCE 상태·위치·착륙 판정·명령 응답 / Agent 수신 UDP 8888"| AG
    AG -->|"DDS /fmu/out/* 상태·위치·착륙 판정·명령 응답"| OFF
    OFF -->|"DDS /fmu/in/* 제어 모드·목표값·기체 명령"| AG
    AG -->|"XRCE 제어 모드·목표값·기체 명령 / 클라이언트 세션"| PX
    KEY -->|"teleop/cmd_vel 속도 · teleop/arm 시동 요청"| OFF
    OFF -->|"teleop/arm 결과와 사유"| KEY

    GZ -->|"Gazebo Transport 시계·깊이 영상·보정 정보·점군"| BR
    BR -->|"ROS 2 /clock 및 구독한 /camera/depth/* 데이터"| RV
```

구조도를 다시 그릴 때는 먼저 `simulation` 안에서 **Gazebo 측정 → PX4 제어 → Gazebo 모터**의 고리를 닫는다. 여기서 PX4는 지상국으로 직접 연결하고, ROS 2 제어 노드로는 Agent를 사이에 두고 연결한다. 마지막으로 Gazebo에서 별도로 선을 빼서 ROS–Gazebo 브리지와 RViz2를 잇는다. PX4 내부의 `gz_bridge`가 비행에 사용하는 센서와 구동 출력을 맡고, 별도 프로세스인 `gazebo_bridge`가 아래 네 항목을 ROS로 발행한다. [시뮬레이션 빌드](../tools/docker/Dockerfile.simulation) · [기동 설정](../simulation/simulation.yml) · [브리지 매핑](../simulation/ros_gz_bridge.yaml)

| Gazebo 발행 토픽 | ROS 2 발행 토픽 | ROS 메시지 타입 | 발행 조건 |
| --- | --- | --- | --- |
| `/clock` | `/clock` | `rosgraph_msgs/msg/Clock` | 시뮬레이션 시계를 상시 변환 |
| `/depth_camera` | `/camera/depth/image_raw` | `sensor_msgs/msg/Image` | ROS 구독자가 있을 때 |
| `/camera_info` | `/camera/depth/camera_info` | `sensor_msgs/msg/CameraInfo` | ROS 구독자가 있을 때 |
| `/depth_camera/points` | `/camera/depth/points` | `sensor_msgs/msg/PointCloud2` | ROS 구독자가 있을 때 |

네 매핑 모두 `GZ_TO_ROS`다. 카메라 세 항목은 각각 `lazy: true`, 발행 큐 크기 1이다. RViz2는 `use_sim_time:=true`로 시작해 `/clock`을 사용하고, 영상과 점군은 사용자가 해당 표시를 선택하면 구독한다. 같은 ROS 도메인의 다른 노드도 구독할 수 있다. [매핑 원본](../simulation/ros_gz_bridge.yaml) · [RViz2 시작 설정](../drone/drone.yml)

## 컨테이너별 책임과 시작점

| 서비스 | 맡은 일과 연결 | 변경할 때 먼저 열 파일 |
| --- | --- | --- |
| `simulation` | `px4` tmux 창에서 월드 파일을 확인하고 PX4 SITL을 실행한다. 기본값은 `PX4_SIM_MODEL=gz_x500_depth`, `PX4_GZ_WORLD=walls`, `GZ_IP=127.0.0.1`이다. 같은 세션의 `bridge` 창은 센서·시각 변환을 담당한다. 모델 선택과 ROS에 노출할 센서 목록을 개별적으로 바꿀 수 있다. | [세션과 모델 선택](../simulation/simulation.yml) · [ROS 토픽 매핑](../simulation/ros_gz_bridge.yaml) · [작업공간과 설정 마운트](../simulation/compose.yaml) |
| `drone` | 기체 측 애플리케이션을 개발하는 ROS 2 Jazzy 작업공간이다. 기본 세션은 `main` 셸과 GUI 환경에서 여는 RViz2다. Drone xterm에서 `ros2 launch drone_keyboard_control keyboard_control.launch.xml`을 실행하면 키 입력 노드와 PX4 제어 노드가 별도 프로세스로 뜬다. 입력 노드는 기수 기준 속도(`TwistStamped`)와 시동 서비스 요청(`Trigger`)을 보내고, 제어 노드는 위치·방위각을 사용해 NED(북·동·하) 목표값을 계산한다. | [기본 세션](../drone/drone.yml) · [launch](../drone/drone_ws/src/drone_keyboard_control/launch/keyboard_control.launch.xml) · [목표값 계산](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/flight_control.py) · [PX4 송수신](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/px4_offboard.py) |
| `communication` | PX4의 UDP 클라이언트 세션과 ROS 측 DDS 발행·구독을 연결한다. Compose의 실행 명령은 `MicroXRCEAgent udp4 -p 8888` 하나다. 이미지에는 `mavlink-routerd`도 설치하지만 시뮬레이션에서 이를 시작하는 설정은 없다. xterm 없이 백그라운드에서 동작한다. | [프로세스·네트워크 설정](../communication/compose.yaml) · [Agent와 Router 빌드](../communication/Dockerfile.communication) |
| `ground` | QGC가 기체를 발견하고 상태·위치를 표시하며 운용자의 요청을 MAVLink로 돌려보낸다. `qgc` 창은 기동할 때마다 기본 INI를 사용자 홈으로 복사한 뒤 GUI 환경에서 QGC를 실행한다. UDP 자동 연결과 수신 포트 14550의 지속적인 변경은 저장소의 기본 INI에 반영한다. | [QGC 기본 INI](../ground/QGroundControl.ini) · [초기화·실행](../ground/ground.yml.erb) · [INI 마운트](../ground/compose.yaml) |

[루트 Compose](../compose.yaml)가 네 서비스를 포함한다. 세 GUI 서비스는 [공통 런타임](../tools/docker/runtime.yaml)에서 호스트 네트워크·IPC, GPU·화면 환경, `ROS_DOMAIN_ID`(기본 0)를 상속한다. `communication`은 네트워크·IPC 공유를 직접 선언한다. 이 배치 덕분에 PX4의 기본 루프백 목적지에서 별도 컨테이너의 Agent에 도달하고 Fast DDS도 호스트의 공유 메모리를 쓸 수 있다. 컨테이너가 떠 있는지와 같은 도메인에서 토픽 데이터가 오가는지는 따로 확인한다.

[빌드 스크립트](../tools/sim_build.sh)는 PX4 `v1.16.2`, `px4_msgs release/1.16`, Agent `v2.4.3` 소스를 준비하고 [공통 이미지](../tools/docker/compose.yaml)와 서비스 이미지를 차례로 빌드한다. [실행 스크립트](../tools/sim_run.sh)는 이미지를 재빌드하지 않고 컨테이너를 재생성하며, 터미널 라벨이 있는 세 서비스에만 xterm을 붙인다. 원래 실행 터미널에서 종료하면 프로젝트 컨테이너가 함께 내려간다. 수정 반영 방식도 경계에 따라 다르다. 시뮬레이션 YAML 두 개와 QGC 기본 INI는 읽기 전용 바인드 마운트이므로 재기동 때 다시 읽는다. `drone.yml`과 지상국의 tmux 템플릿은 이미지에 복사하므로 변경하면 이미지를 다시 빌드한다. [Drone 이미지](../tools/docker/Dockerfile.drone) · [Ground 이미지](../tools/docker/Dockerfile.ground)

## 기능 배치와 변경 영향

변경하려는 값의 **생산자 → 경계를 넘는 인터페이스 → 소비자** 순서로 추적한다. 토픽은 이름만 같아도 타입, 좌표계, 시각 또는 QoS가 달라지면 기존 구독자에서 사용할 수 없다.

| 예시 | 기능을 둘 곳과 이유 | 함께 확인할 영향 |
| --- | --- | --- |
| 가상 카메라를 바꾸고 깊이 영상 표시를 유지 | 센서의 원본을 만드는 `simulation`에서 모델을 선택하고, 새 모델이 내보내는 Gazebo 토픽과 타입을 브리지 YAML에 맞춘다. | ROS 쪽 `/camera/depth/image_raw`와 타입을 유지하면 RViz2의 토픽 선택을 재사용할 수 있다. 프레임·보정 정보도 확인한다. ROS 토픽까지 바꾸면 RViz2 표시와 영상 처리 노드 구독을 함께 바꾼다. [모델 선택](../simulation/simulation.yml) · [브리지 YAML](../simulation/ros_gz_bridge.yaml) |
| 깊이 영상에서 유효한 픽셀 비율을 계산 | 실기체에서도 쓸 처리 노드는 [drone 작업공간](../drone/drone_ws/src)에 둔다. 입력은 ROS `Image`이므로 Gazebo 구현에 의존할 필요가 없다. | 새 노드가 영상을 구독하면 lazy 브리지가 변환을 시작한다. 드라이버 교체 시 토픽·타입과 깊이 인코딩·단위가 소비자 기대와 맞는지 점검한다. |
| 조종 키를 바꾸거나 속도 상한을 변경 | 키와 방향의 대응은 [keyboard_teleop.py](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/keyboard_teleop.py)가 소유한다. 같은 속도 메시지를 보내는 키 변경은 입력 노드에서 끝난다. | 상한 변경은 입력 노드의 정규화 값과 [px4_offboard.py](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/px4_offboard.py)의 수신 검사를 함께 추적한다. 현재 수신자는 선속력 2 m/s 초과 입력을 허용 오차 밖에서 중립 처리한다. [입력 테스트](../drone/drone_ws/src/drone_keyboard_control/test/test_keyboard_teleop.py) · [제어 계산 테스트](../drone/drone_ws/src/drone_keyboard_control/test/test_flight_control.py) |
| 지상국의 기본 표시 단위 또는 통신 포트를 변경 | 운용자 표시 단위는 [ground 기본 INI](../ground/QGroundControl.ini)에 둔다. QGC 수신 포트를 바꾸면 PX4의 MAVLink 송신 목적지도 맞춰야 한다. | Agent 포트를 바꿀 때는 반대로 [communication의 수신 명령](../communication/compose.yaml)과 SITL 클라이언트 목적지(`PX4_UXRCE_DDS_PORT`)를 짝지어 확인한다. 이 변경이 끊을 수 있는 경로는 `/fmu/in/*`와 `/fmu/out/*` 양쪽이다. |

PX4 버전을 바꿀 때는 [빌드 스크립트의 소스 참조](../tools/sim_build.sh)에서 시작해 [drone이 빌드하는 메시지 패키지](../tools/docker/Dockerfile.drone), [제어 노드의 발행·구독 목록](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/px4_offboard.py)까지 따라간다. 예를 들어 현재 상태 구독 이름은 `/fmu/out/vehicle_status_v1`이고 위치는 `/fmu/out/vehicle_local_position`이다. 상태 토픽의 버전 접미사나 타입이 맞지 않으면 Agent가 접속해도 제어 노드는 상태를 기다리게 된다.

## 증상에서 시작하는 장애 진단

아래의 `docker compose` 명령은 저장소 루트에서, `ros2` 명령은 Drone 작업 셸에서, `gz` 명령은 Simulation 작업 셸에서 실행한다. 컨테이너 전체가 보이지 않으면 먼저 `docker compose ps -a`와 실행 터미널을 확인한다. 개별 GUI나 노드는 컨테이너가 실행 중이어도 종료될 수 있다. 예를 들어 `docker compose exec -T simulation tmux capture-pane -p -S -100 -t simulation:bridge`로 브리지의 시작 오류를 읽을 수 있다. [서비스 수명과 터미널 연결](../tools/sim_run.sh)

| 증상 | 첫 확인과 이유 | 결과에 따라 다음에 볼 곳 |
| --- | --- | --- |
| Gazebo 월드나 기체가 뜨지 않는다 | `simulation:px4` 창을 본다. 시작 스크립트가 모델·월드 변수와 월드 SDF 존재 여부를 검사한 뒤 PX4를 실행한다. | SDF 오류면 월드 이름을 맞춘다. PX4가 시작했으면 같은 창의 Gazebo·모델 로딩 로그와 `gz topic -l`을 본다. 토픽이 흐르고 화면만 없으면 GUI 환경을 본다. [시작 분기](../simulation/simulation.yml) |
| QGC가 열리지 않거나 기체가 목록에 없다 | `ground:qgc` 창부터 본다. INI 복사 실패나 GUI 환경 부재는 기체 발견보다 앞에서 발생한다. | GUI가 열렸으면 적용된 INI의 `autoConnectUDP`와 `udpListenPort`를 본다. 14550 수신 설정이 맞으면 `simulation:px4`의 `mavlink status`로 GCS 링크와 송신 상태를 확인한다. [QGC 초기화](../ground/ground.yml.erb) · [UDP 기본값](../ground/QGroundControl.ini) |
| QGC에서는 위치가 보이지만 Drone에서 PX4 상태를 못 받는다 | `docker compose logs communication`에서 Agent 기동과 클라이언트 세션 생성을 구분한다. QGC의 정상 수신은 MAVLink 경로만 확인해 준다. | 세션이 없으면 `simulation:px4`에서 `uxrce_dds_client status`와 Agent의 UDP 8888을 대조한다. 세션이 있으면 ROS 도메인·호스트 IPC, `ros2 topic info -v /fmu/out/vehicle_status_v1`의 타입·QoS를 확인한다. 실제 샘플은 `ros2 topic echo /fmu/out/vehicle_status_v1 --qos-reliability best_effort --once`로 구분한다. [Agent 설정](../communication/compose.yaml) · [제어 노드의 구독](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/px4_offboard.py) |
| RViz2에서 시간이 멈추거나 점군이 비어 있다 | `ros2 topic echo /clock --once`로 시계 샘플을 확인한다. RViz2는 시뮬레이션 시각을 쓰고, 시계와 점군은 같은 브리지를 통과한다. | 시계가 진행하지 않으면 Gazebo 일시정지·원본 시계와 `simulation:bridge` 로그를 본다. 시계가 진행하면 RViz2에서 `/camera/depth/points`를 구독한 채 `gz topic -l`의 `/depth_camera/points` 및 브리지 매핑을 대조한다. ROS 샘플까지 오면 RViz2의 표시 상태, QoS, Fixed Frame과 점군 frame 사이의 변환을 확인한다. [네 토픽의 방향·구독 조건](../simulation/ros_gz_bridge.yaml) · [RViz2 시계](../drone/drone.yml) |
| 키 입력이 반영되지 않거나 시동 요청이 거절된다 | Drone에서 launch 출력과 `ros2 node list`로 두 노드가 모두 있는지 본다. 키 입력에는 launch를 연 xterm과 활성 tmux pane이 필요하다. | 다른 셸에서 `ros2 topic echo /teleop/cmd_vel`로 관찰하고 조종 창에 포커스를 돌려 입력한다. 값이 계속 중립이면 창·pane을 확인한다. 값이 변하면 `/teleop/arm`의 서비스 결과를 읽는다. 상태 대기면 `/fmu/out` 상태·위치·지상 판정을, PX4 명령 거부면 `/fmu/out/vehicle_command_ack`와 PX4 로그를 본다. [입력 창 판정](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/xterm_input.py) · [시동 판정과 응답](../drone/drone_ws/src/drone_keyboard_control/drone_keyboard_control/px4_offboard.py) |

## 실기체 전환 시의 경계

목표 배치는 **X500의 비행 제어는 Pixhawk 6C, 기체 측 ROS 처리와 통신은 Jetson Orin Nano 8GB, 운용자 화면은 지상 PC**다. 아래 표의 실기체 배치는 전환 시 판단 기준이다. 구현 여부는 이 저장소가 제공하는 이미지 빌드, Compose, launch, 토픽 매핑을 기준으로 했다. [대상 하드웨어와 완료 기준](intent/architecture.md) · [현재 서비스 구성](../compose.yaml)

| 대상과 현재 구성 | 전환 판단과 이유 | 저장소에서 확인한 상태 |
| --- | --- | --- |
| **X500 프레임** · Gazebo 모델과 `walls` 월드 | **교체.** 실제 프레임과 물리 환경이 모델의 역할을 맡는다. 가상 IMU·모터 인터페이스와 월드는 시뮬레이션 시험에 둔다. | [실행 설정](../simulation/simulation.yml)은 Gazebo용 기체를 선택한다. 실제 X500의 구동계 구성과 기체별 교정값은 여기서 확정할 수 없다. |
| **Pixhawk 6C** · PX4 SITL | **비행 제어 역할 유지, 실행 대상 교체.** FC에서 실행하는 PX4가 실제 센서와 구동계를 다룬다. Jetson 앱이 쓸 PX4 메시지 정의는 탑재 펌웨어 버전에 맞춘다. | [PX4 이미지 빌드](../tools/docker/Dockerfile.simulation)의 타깃은 `px4_sitl`이다. 이 프로젝트의 Pixhawk 6C용 펌웨어 배포·기체 설정이나 실제 FC와의 통신 검증은 확인되지 않는다. |
| **Jetson Orin Nano 8GB** · `drone` | **ROS 앱의 책임 유지, 실행 환경 재설정.** 메시지 인터페이스와 제어 로직은 재사용 후보이며 Jetson용 ARM64 이미지와 GPU 런타임을 맞춰야 한다. RViz2와 xterm 입력은 지상 화면에서 사용할지 별도로 결정한다. | [공통 이미지 빌드](../tools/docker/compose.yaml)와 [Drone 이미지](../tools/docker/Dockerfile.drone)는 현재 데스크톱 시뮬레이션용이다. Jetson 전용 빌드·배포 설정이나 8GB에서의 실행 검증은 없다. |
| **Pixhawk ↔ Jetson ↔ 지상국** · `communication`과 `ground` | **Agent와 QGC의 역할 유지, 링크 재설정.** FC의 XRCE 클라이언트와 Jetson의 Agent가 같은 전송 방식을 사용해야 한다. MAVLink는 실기체에서 Router가 FC와 지상 QGC 사이를 중계하도록 계획돼 있다. 지상 QGC의 수신 링크와 Router 목적지를 함께 맞춘다. | [통신 이미지](../communication/Dockerfile.communication)에는 두 실행 파일이 있지만 [Compose](../communication/compose.yaml)에는 시뮬레이션용 UDP Agent만 있다. USB–UART 장치 별칭·접근 설정, Router 기동·지상국 주소, 실제 FC의 XRCE 전송 설정은 이 저장소에 통합되지 않았다. [통신 요구사항](intent/communication.md)은 별도 실기체 저장소를 후속 작업의 참조로 둔다. [QGC 이미지](../tools/docker/Dockerfile.ground)는 x86_64 지상 PC용이다. |
| **Intel RealSense D455** · Gazebo 깊이 카메라와 ROS 브리지 | **센서 생산자 교체.** Jetson의 실제 카메라 드라이버가 깊이 영상·카메라 정보를 제공해야 한다. 기존 점군 소비자도 유지하려면 점군 출력, 토픽명·타입, 인코딩·단위, 광학 프레임과 타임스탬프를 맞춘다. | 현재 [매핑](../simulation/ros_gz_bridge.yaml)에는 가상 카메라만 있다. 프로젝트가 D455 드라이버를 설치·기동하거나 장치를 노출하고 기체 좌표계에 연결하는 설정은 확인되지 않는다. |
| **Livox Mid-360** · 추가 LiDAR | **센서 경로 신설.** 현재 `/camera/depth/points`의 원천은 깊이 카메라다. LiDAR는 별도 원천으로 두고 드라이버 출력 타입·토픽, 센서 프레임·시각을 소비자와 맞춘다. | [브리지 목록](../simulation/ros_gz_bridge.yaml)에 LiDAR 매핑이 없다. [Drone 빌드](../tools/docker/Dockerfile.drone)와 [기동 설정](../drone/drone.yml)에서도 Mid-360 드라이버, 센서 네트워크 설정, 점군 발행을 구성하지 않는다. |
| **시계와 시각화** · `/clock`, RViz2 | **재설정.** 실제 센서와 FC 데이터의 시각 기준을 맞추고, RViz2는 실제 시각을 쓰도록 `use_sim_time`을 전환한다. 각 센서 프레임에서 표시 기준 프레임까지 변환이 있어야 점군을 함께 표시할 수 있다. | 현재 [RViz2 기동](../drone/drone.yml)은 Gazebo 시계를 전제한다. 실기체 시각 동기화나 D455·Mid-360의 장착 위치에 따른 좌표 변환은 프로젝트 설정에서 확인되지 않는다. |
