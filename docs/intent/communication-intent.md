# 실기체 communication 단독 실행

## 목표와 사용자 (Why)

Jetson 운용자가 기존 실기체 전용 통신 환경을 DroneSimEnv의 communication 컨테이너 하나로 실행할 수 있게 한다. 시뮬레이션 개발자는 기존 DDS 연결을 계속 사용한다.

## 실기체 요구사항

- Jetson에서 communication만 단독으로 빌드하고 실행할 수 있어야 한다.
- /home/gnu01/drone_communication의 지상국 목록과 장치 감시 동작을 따른다.
- MAVLink Router는 /dev/pixhawk_mavlink, Micro XRCE-DDS Agent는 /dev/pixhawk_dds를 사용한다. 두 UART 모두 921600 bps로 설정한다.
- 부팅 시 장치가 없거나 운용 중 분리돼도 다른 쪽 통신을 유지한다. 장치를 연결하거나 다시 꽂으면 해당 프로세스만 자동으로 시작한다.

## 완료 기준

구현 세션에서는 시뮬레이션에서만 검증한다. communication에서 UDP 8888로 DDS Agent만 실행되고 ROS 2에서 PX4 상태 토픽이 수신되는지 확인한다.

## 범위 제외 (Out of scope)

- Jetson 빌드·실행 검증과 실제 UART 및 지상국 통신 확인은 사용자가 직접 수행한다.
- drone 서비스와의 통합 실행 및 실기체 전체 빌드·실행 스크립트 작성은 제외한다.
