# 실기체 이미지 빌드와 컨테이너 자동 시작

## 목표와 사용자 (Why)

DroneSimEnv 개발자는 시뮬레이션에서 검증한 ROS 2 소스 코드를 그대로 사용해 Jetson Orin Nano 8GB에서 실기체용 이미지를 직접 빌드한다. 빌드와 실행을 분리해 기존 서비스를 유지하면서 새 이미지를 준비하고, 원하는 시점에 변경 사항을 적용한다.

운용자는 최초 실행을 마친 뒤 Jetson에 전원을 공급하면 터미널 조작 없이 기체 측 서비스를 사용할 수 있어야 한다. 점검 등을 위해 직접 중지한 컨테이너는 재부팅 후에도 중지 상태를 유지한다.

## 대상과 제약 조건

- 기존 DroneSimEnv 저장소에서 시뮬레이션과 실기체가 ROS 2 소스를 공유한다. 빌드 및 실행 설정은 환경별로 분리한다.
- Jetson Orin Nano 8GB(ARM64)에서 Docker Compose로 `drone`과 `communication` 이미지를 빌드한다. 실기체 빌드와 실행에서 `simulation`과 `ground`는 제외한다.
- `tools/real_build.sh`를 전체 및 개별 빌드의 공통 진입점으로 사용한다. 서비스별 빌드 설정은 Compose에서 관리해 향후 대상을 추가하기 쉽게 한다.
- 두 서비스 모두 `restart: unless-stopped`를 사용한다. 부팅 시 Jetson의 Docker 서비스가 자동으로 시작되는 것이 전제다.

## 사용 명령

저장소 루트에서 최초 설치 시 전체 빌드 후 실행한다. 이후에는 필요한 이미지만 다시 빌드하고, 변경 사항을 적용할 때 실행 스크립트를 호출한다.

| 명령 | 기대 동작 |
|---|---|
| `./tools/real_build.sh` | 두 이미지를 모두 빌드한다. |
| `./tools/real_build.sh drone` | `drone` 이미지만 빌드한다. |
| `./tools/real_build.sh communication` | `communication` 이미지만 빌드한다. |
| `./tools/real_run.sh` | 최초 실행 시 두 컨테이너를 생성하고 백그라운드에서 시작한다. 이후 실행 시 빌드된 이미지의 변경 사항을 적용한다. |

## 완료 기준 (Success)

- Jetson에서 전체 및 개별 빌드 명령이 지정한 대상을 빌드한다. 빌드만으로 컨테이너를 생성하거나 실행 중인 컨테이너를 교체하지 않는다.
- 최초 실행 후 스크립트가 종료되거나 터미널 연결이 끊겨도 두 컨테이너가 계속 실행된다.
- 실행 중이던 두 컨테이너는 Jetson 전원 재공급 또는 Docker 서비스 재시작 후 별도 명령 없이 다시 시작된다.
- 정상 가동 중 컨테이너가 비정상 종료되면 Docker가 자동으로 재시작한다.
- 사용자가 한 컨테이너를 명시적으로 중지하면 Docker 서비스 재시작과 Jetson 재부팅 후에도 해당 컨테이너는 중지 상태를 유지한다. 다른 컨테이너는 자동으로 시작된다.
- 기존 `tools/sim_build.sh`와 `tools/sim_run.sh`의 시뮬레이션 빌드 및 실행 동작을 유지한다.

## 제외 범위 (Out of scope)

- Pixhawk 6C와의 실제 통신 설정 및 검증
- 실물 센서 드라이버 연동
- 비행 제어 알고리즘 변경
- 기체 자동 시동(Arm) 및 자동 이륙
- CI/CD 및 원격 배포 환경 구축
- 별도 Git 저장소 생성

--------------------구현계획-------------------

## 1. 시뮬레이션과 실기체 구성

두 환경 모두 `drone/drone_ws/src/`에서 ROS 2 패키지를 가져와 각 호스트에서 컴파일한다. 빌드 설정, 이미지 태그, 컨테이너 시작 명령은 환경별로 분리한다. Jetson에서는 `drone`과 `communication`만 빌드하고 실행한다.

| 항목 | 시뮬레이션 | 실기체 |
|---|---|---|
| 호스트 | x86_64 개발 PC | Jetson Orin Nano 8GB ARM64 |
| 루트 Compose 파일 | `compose.yaml` | `compose.real.yaml` |
| Compose 프로젝트명 | `dronesimenv` | `dronesimenv-real` |
| 서비스 | `simulation`, `ground`, `drone`, `communication` | `drone`, `communication` |
| Drone 이미지 | `dronesimenv/drone:ubuntu24.04` | `dronesimenv/drone:real` |
| Communication 이미지 | `dronesimenv/communication:ubuntu24.04` | `dronesimenv/communication:real` |
| Drone 실행 환경 | ROS 2 Jazzy Desktop, RViz2, tmuxinator | ROS 2 Jazzy ros-base, SSH로 접속한 사용자를 위한 셸 환경 |
| Drone 소스 적용 | 호스트 소스 바인드 마운트, `colcon build --symlink-install` | 이미지에 소스 복사, `colcon build` 후 이미지 교체 |

## 2. 파일별 작업

| 파일 | 작업 | 책임 |
|---|---|---|
| `compose.real.yaml` | 신규 | 프로젝트명을 `dronesimenv-real`로 지정하고 두 서비스의 실기체 Compose 파일을 `include`로 등록한다. |
| `drone/Dockerfile.drone.real` | 신규 | ARM64 환경에서 ROS 2 Jazzy, `px4_msgs`, 공용 ROS 2 패키지를 설치하고 빌드한다. |
| `drone/compose.real.yaml` | 신규 | Drone 이미지 태그, 빌드 컨텍스트, 네트워크, 시작 명령, 재시작 정책을 설정한다. |
| `tools/real_build.sh` | 신규 | Compose에 등록된 전체 서비스 또는 사용자가 지정한 서비스 하나를 빌드한다. |
| `tools/real_run.sh` | 신규 | 로컬 이미지를 확인하고 컨테이너를 백그라운드에서 시작하거나 변경 사항을 적용한다. |
| `README.md` | 수정 | Jetson 설치 전제 조건, 빌드, 실행, 점검, 수동 중지 및 재개 방법을 추가한다. |

기존 `communication/compose.real.yaml`, `communication/Dockerfile.communication`, `communication/communication_ws/supervisor.py`를 재사용한다. 기존 통신 단독 실행과 통합 실행에서 같은 프로젝트명과 서비스명을 유지해 통신 컨테이너가 중복 생성되지 않도록 한다.

시뮬레이션의 Compose 파일, Dockerfile, `tools/runtime.yaml`, `tools/sim_build.sh`, `tools/sim_run.sh`와 ROS 2 패키지 소스는 그대로 유지한다.

## 3. Jetson 이미지 빌드

### Drone

1. Jetson에서 `ubuntu:24.04` ARM64 이미지를 기반으로 `ros-jazzy-ros-base`와 ROS 2 빌드 도구를 설치한다. RViz2, tmuxinator, X11, WSLg 설정은 제외한다. 현재 패키지에 필요하지 않은 CUDA 및 JetPack 전용 의존성도 추가하지 않는다.
2. Dockerfile에서 시뮬레이션과 같은 `px4_msgs`의 `release/1.16` 계열을 준비한다. 브랜치가 가리키는 커밋은 달라질 수 있으므로 시뮬레이션에서 검증한 커밋을 확인해 실기체 빌드에 고정하는 방식을 권장한다.
3. 저장소의 `drone/drone_ws/src/`를 이미지 내부의 `/DroneSimEnv/drone_ws/src/`로 복사한다. `rosdep`으로 의존성을 설치하고 `px4_msgs`와 함께 `colcon build`로 빌드한다.
4. 컨테이너에서 대화형 Bash 셸을 열면 ROS 2 Jazzy와 작업 공간의 `install/setup.bash`가 자동으로 로드되도록 한다.

실행 시 호스트의 소스 디렉터리를 마운트하지 않는다. 개발자가 소스를 수정하거나 새 이미지를 빌드해도 기존 컨테이너는 이전 이미지의 설치 결과를 계속 사용한다. 새 버전은 `real_run.sh`를 호출할 때 적용한다.

### Communication

기존 Dockerfile의 원격 소스 빌드 경로를 사용해 Micro XRCE-DDS Agent v2.4.3과 MAVLink Router v4를 설치한다. `communication`만 빌드할 때는 ROS 2나 `px4_msgs`를 준비하지 않는다. 두 서비스 모두 시뮬레이션의 `tools/_git_clones/` 캐시와 PX4-Autopilot 소스 없이 빌드할 수 있도록 한다.

### 메모리 사용량

Jetson의 8GB 메모리를 고려해 전체 빌드에서는 두 서비스를 순서대로 빌드한다. Drone은 `colcon`의 패키지 빌드를 순차 실행하고 패키지 내부의 동시 컴파일 수는 기본 2개로 제한한다. Communication은 기존 Agent 빌드의 기본값인 `BUILD_JOBS=2`를 유지한다. 실제 Jetson에서 기존 서비스 가동 중 빌드할 때의 메모리 사용량을 확인한다.

## 4. Compose와 실행 프로세스

서비스별 빌드 설정은 각 디렉터리의 `compose.real.yaml`에서 관리한다. 두 서비스 모두 호스트 네트워크와 `restart: unless-stopped`를 사용한다.

### drone

- 빌드 컨텍스트는 서비스 디렉터리 기준 `..`로 지정하고 `drone/Dockerfile.drone.real`을 사용한다.
- `ROS_DOMAIN_ID` 기본값은 `0`으로 설정한다. GUI용 `tools/runtime.yaml`을 상속하지 않고 `privileged` 권한이나 GPU 장치도 요청하지 않는다.
- `init: true`로 종료 신호와 자식 프로세스를 관리한다. 현재는 `sleep infinity`로 컨테이너를 유지하고 사용자가 SSH 접속 후 셸을 열어 조종 패키지를 실행한다.

[SSH 키보드 조종 의도](ssh-keyboard-control.md)에 따라 부팅 시에는 Drone 컨테이너와 ROS 2 실행 환경까지 준비한다. `keyboard_teleop`은 제어 터미널인 `/dev/tty`가 필요하므로 키보드 조종 launch는 자동 실행하지 않는다. 기체 시동 및 이륙도 자동으로 수행하지 않는다.

이 방식에서 Docker가 자동 복구하는 대상은 컨테이너다. 사용자가 셸에서 실행한 ROS 2 노드만 종료되면 해당 노드는 자동 복구되지 않는다. 추후 상시 실행할 ROS 2 패키지가 정해지면 해당 launch를 컨테이너의 주 프로세스로 지정한다.

### communication

기존 `supervisor.py`를 주 프로세스로 실행한다. 감시기는 MAVLink Router와 Micro XRCE-DDS Agent의 UART 장치를 독립적으로 감시하고 연결 상태에 따라 해당 프로세스를 시작하거나 재시작한다. 장치가 없는 상태에서도 컨테이너가 대기할 수 있도록 기존 장치 마운트와 접근 설정을 유지한다.

## 5. 빌드 및 실행 스크립트

### tools/real_build.sh

1. 스크립트 경로에서 저장소 루트를 구하고 Docker 데몬 접근, Compose 사용 가능 여부, ARM64 빌드 환경을 확인한다.
2. `docker compose -f compose.real.yaml config --quiet`로 구성을 검증하고 `config --services`로 등록된 서비스 목록을 읽는다.
3. 인자가 없으면 등록된 서비스 전체를 순차 빌드한다. 서비스명을 하나 받으면 해당 서비스만 빌드한다. 서비스 목록을 스크립트에 중복 작성하지 않는다.
4. `--help`는 사용법을 출력한다. 등록되지 않은 서비스명이나 잘못된 인자는 빌드 전에 오류로 처리한다.
5. 빌드 중 오류가 발생하면 실패한 대상을 알리고 종료한다. 빌드 스크립트에서는 서비스 컨테이너를 생성, 시작, 중지 또는 교체하지 않는다.

### tools/real_run.sh

1. 실기체 Compose 설정과 두 서비스의 로컬 이미지가 모두 준비됐는지 확인한다. 이미지가 누락됐으면 필요한 빌드 명령을 안내하고 기존 컨테이너를 변경하기 전에 종료한다.
2. `docker compose -f compose.real.yaml up -d --no-build --pull never`로 최초 실행 또는 변경 적용을 수행한다.
3. `--force-recreate`를 사용하지 않는다. 예를 들어 Drone 이미지만 바뀌었다면 Drone 컨테이너를 교체하고 실행 중인 Communication 컨테이너는 유지한다.
4. 실행 결과를 표시하고 스크립트를 종료한다. xterm 실행, 키 입력 대기, 종료 시 `docker compose down` 호출은 생략한다.

## 6. 자동 시작과 수동 중지

Jetson에서 Docker 서비스가 부팅 시 자동으로 시작되는지 확인한다. 최초 실행 이후의 복구는 두 컨테이너의 `unless-stopped` 정책에 맡긴다. 부팅할 때마다 `real_run.sh`를 호출하는 별도 systemd 서비스나 cron 작업은 등록하지 않는다. 매번 전체 서비스를 시작하면 사용자가 점검을 위해 중지한 컨테이너까지 다시 실행될 수 있다.

| 상황 | 기대 동작 |
|---|---|
| 실행 스크립트 종료 또는 SSH 연결 종료 | 두 컨테이너가 계속 실행된다. |
| Jetson 전원 재공급 또는 Docker 서비스 재시작 | 이전에 실행 중이던 컨테이너가 자동으로 시작된다. |
| 정상 가동 중 한 컨테이너 비정상 종료 | Docker가 해당 컨테이너를 재시작하고 다른 컨테이너는 계속 실행된다. |
| 한 컨테이너를 수동 중지한 뒤 재부팅 | 중지한 컨테이너는 중지 상태를 유지하고 다른 컨테이너는 자동으로 시작된다. |
| 사용자가 `real_run.sh`를 다시 호출 | 전체 서비스 시작 요청으로 처리하므로 수동 중지했던 서비스도 시작된다. |

## 7. 운용 절차

저장소 루트에서 작업한다. 최초 설치 이후에는 변경한 서비스만 빌드한 뒤 원하는 시점에 변경 사항을 적용한다.

| 작업 | 명령 |
|---|---|
| 최초 설치 | `./tools/real_build.sh` 실행 후 `./tools/real_run.sh` |
| Drone 변경 준비 | `./tools/real_build.sh drone` |
| Communication 변경 준비 | `./tools/real_build.sh communication` |
| 변경 적용 및 전체 서비스 시작 | `./tools/real_run.sh` |
| 중지된 컨테이너를 포함한 상태 확인 | `docker compose -f compose.real.yaml ps -a` |
| Drone 점검을 위한 수동 중지 | `docker compose -f compose.real.yaml stop drone` |
| 기존 Drone 컨테이너 재개 | `docker compose -f compose.real.yaml start drone` |
| SSH 접속 후 Drone 셸 열기 | `docker compose -f compose.real.yaml exec drone bash` |
| Drone 셸에서 키보드 조종 시작 | `ros2 launch drone_keyboard_control keyboard_control.launch.xml` |

## 8. 검증 계획

| 검증 항목 | 확인 방법과 통과 기준 |
|---|---|
| Compose 서비스 분리 | 실기체 설정에는 `drone`과 `communication`만, 시뮬레이션 설정에는 기존 네 서비스가 등록된다. |
| 최초 전체 빌드 | 외부 소스 캐시가 없는 Jetson에서 ARM64 이미지 두 개가 생성되고 서비스 컨테이너는 생성되지 않는다. |
| 개별 빌드 | 두 서비스에 대해 각각 개별 빌드하고 지정하지 않은 서비스의 이미지 ID가 유지되는지 확인한다. |
| 빌드 중 서비스 유지 | 두 서비스 가동 중 소스를 변경하고 빌드한다. 빌드 전후 두 컨테이너의 ID, 시작 시각, 실행 이미지 ID가 같고 메모리 부족으로 중단되지 않는다. |
| 최초 실행과 SSH 종료 | 최초 실행 후 스크립트가 종료된다. SSH 연결을 종료하고 재접속해 두 컨테이너가 계속 실행 중인지 확인한다. |
| 변경 적용 | 한 이미지의 내용만 변경한 뒤 실행 스크립트를 호출한다. 해당 컨테이너만 새 이미지로 교체되고 다른 컨테이너의 ID와 시작 시각은 유지된다. |
| 오류 처리 | 잘못된 서비스명과 로컬 이미지 누락을 각각 확인한다. 오류 원인을 출력하고 기존 서비스는 유지한다. |
| Docker 재시작 및 전원 재공급 | Jetson에서 두 경우를 각각 시험하고 별도 실행 명령 없이 기존 두 서비스가 복구되는지 확인한다. |
| 비정상 종료 복구 | 정상 가동 중 각 컨테이너의 주 프로세스를 비정상 종료하는 시험을 수행한다. 해당 컨테이너의 재시작 횟수가 증가하고 다른 서비스는 계속 가동된다. |
| 수동 중지 유지 | 두 서비스를 번갈아 하나씩 중지한 상태에서 Docker 재시작과 Jetson 재부팅을 각각 시험한다. 수동 중지한 서비스만 중지 상태로 남는다. |
| ROS 2 환경 | SSH로 Drone 셸에 접속해 `drone_keyboard_control` 패키지를 찾고 Pixhawk 없이 두 조종 노드를 실행할 수 있는지 확인한다. |
| 시뮬레이션 회귀 | 기존 개발 PC에서 `tools/sim_build.sh`와 `tools/sim_run.sh`로 네 서비스의 빌드, 실행 및 종료 동작이 유지되는지 확인한다. |

Docker 동작은 [Compose up](https://docs.docker.com/reference/cli/docker/compose/up/)과 [컨테이너 재시작 정책](https://docs.docker.com/engine/containers/start-containers-automatically/)을 기준으로 확인한다.
