드론 통신을 담당하는 communication 컨테이너를 만들겁니다.

우분투 버전은 24.04

들어가는 프로그램은 mavlink_router, uXRCE-DDS Agent v2.4.3

https://github.com/chan1945/drone_communication 를 참고하십시오 해당 저장소는 실제 드론에서 사용하기 위해 제가 별도로 만든 컨테이너 입니다.

현재 환경이 시뮬레이션 일 경우 mavlink_router 는 사용하지 않으며 dds agent 만 사용합니다.

환경이 실제 드론일 경우 mavlink_router를 사용하며 https://github.com/chan1945/drone_communication 에 있는 usb to uart 보드 별칭, 지상국 주소 등의 값들을 그대로 사용합니다.

해당 컨테이너는 xterm이 필요하지 않으며 백그라운드에서 실행하되 필요하면 제가 별도로 docker compose exec 명령을 이용해 접속할겁니다.

drone 컨테이너에 있는 uXRCE-DDS Agent 는 더이상 사용하지 않을 것이므로 삭제해도 될 것 입니다.



# 시뮬레이션 환경의 드론 통신 분리

## 목표와 사용자

실기체용 빌드를 별도로 진행하기에 앞서 PX4와 ROS 2 사이의 통신을
`drone`에서 `communication` 컨테이너로 옮긴다. 시뮬레이터를 사용하는
개발자는 `drone`의 작업 셸에서 기체를 조종하고, 필요할 때
`communication`에 접속해 통신 상태를 점검할 수 있어야 한다.

## 실행 조건

- Ubuntu 24.04 기반 `communication` 이미지에 `mavlink_router`와 uXRCE-DDS Agent v2.4.3을 모두 설치한다.
- 시뮬레이션에서는 `MicroXRCEAgent udp4 -p 8888`만 자동 실행한다. `mavlink_router`는 실행하지 않는다.
- `communication`은 xterm 없이 백그라운드에서 실행하며 `docker compose exec`로 접속할 수 있어야 한다.
- `drone`에서 Agent 설치와 자동 실행 설정을 제거한다. 왼쪽 로그 영역을 없애 작업 셸이 tmux의 `main` 창 전체를 사용하게 한다. RViz2는 기존처럼 별도 창에서 실행한다.

## 완료 기준

- 저장소 루트에서 `./tools/sim_run.sh`를 실행하면 `communication`에서 Agent가 UDP 8888 포트로 기동한다.
- `docker compose exec communication bash`로 접속해 Agent의 실행 상태를 확인할 수 있다.
- `drone`의 작업 셸에서 `ros2 launch drone_keyboard_control keyboard_control.launch.xml`을 실행하면 기존 키보드 조종 명령에 PX4가 응답하고 시뮬레이션 기체가 움직인다.

## 이번 작업에서 제외할 사항

실기체용 이미지 빌드와 실행, USB–UART 장치 별칭 및 지상국 주소 적용,
실기체 통신 검증은 후속 작업으로 둔다. 실기체 설정은 사용자의
[drone_communication 저장소](https://github.com/chan1945/drone_communication)를 참고한다.
