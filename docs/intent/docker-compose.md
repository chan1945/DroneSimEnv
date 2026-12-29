# Docker Compose 기반 컨테이너 관리 전환

구조를 docker compose 를 이용하는것으로 변경합니다.

앞으로 별도의 컨테이너를 생성할 일이 있을거 같아 기존의 shall 스크립트 중심 컨테이너 관리구조를 docker compose  기반의 모듈형 아키텍처로 변경합니다.

대략적인 구조는 다음과 같습니다.
```text
DroneSimEnv/
│
├── compose.yaml
├── .env
│
├── simulation/
│   ├── compose.yaml
│   ├── simulation.yml
│   ├── ros_gz_bridge.yaml
│   └── simulation_ws/
│
│
├── drone/
│   ├── compose.yaml
│   ├── drone.yml
│   └── drone_ws/
│
├── ground/
│   ├── compose.yaml
│   └── ground_ws/
│
│
├── tools/
│   ├── docker/
│   │   ├── Dockerfile.base
│   │   ├── Dockerfile.ros2
│   │   ├── Dockerfile.drone
│   │   ├── Dockerfile.simulation
│   │   └── Dockerfile.ground
│   │
│   ├── sim_build.sh
│   ├── sim_run.sh
│   └── _git_clones/
│
└── docs/
```

새 컨테이너를 추가 할 시에는 shall 스크립트를 수정할 필요 없게 만듭니다.

예를들어 드론의 통신을 담당하는 communication 이라는 별도의 컨테이너를 생성한다고 하면
```text
DroneSimEnv/
│
├── compose.yaml
├── .env
│
├── simulation/
│   ├── compose.yaml
│   ├── simulation.yml
│   ├── ros_gz_bridge.yaml
│   └── simulation_ws/
│
├── communication/
│   ├── compose.yaml
│   ├── Dockerfile
│   └── config/
│
├── drone/
│   ├── compose.yaml
│   ├── drone.yml
│   └── drone_ws/
│
├── ground/
│   ├── compose.yaml
│   └── ground_ws/
│
│
├── tools/
│   ├── docker/
│   │   ├── Dockerfile.base
│   │   ├── Dockerfile.ros2
│   │   ├── Dockerfile.drone
│   │   ├── Dockerfile.simulation
│   │   └── Dockerfile.ground
│   │
│   ├── sim_build.sh
│   ├── sim_run.sh
│   └── _git_clones/
│
└── docs/
```
처럼 디렉터리를 만들고 스크립트 수정은 없고 컨테이너 관리는 compose 가 합니다.

## 목표와 이유

앞으로 개발자가 통신 등 새 기능을 별도 컨테이너로 추가할 때마다 공통 셸 스크립트를 수정하는 부담을 없앤다. 각 서비스는 자체 디렉터리의 `compose.yaml`에서 빌드와 실행 설정을 관리하고, Docker Compose가 컨테이너의 빌드·실행·종료·삭제를 담당한다.

## 완료 기준과 제약

- 새 서비스 디렉터리를 만들고 루트 `compose.yaml`에 직접 등록하면 기존 빌드·실행 스크립트를 수정하지 않고 빌드하고 실행할 수 있다.
- 새 서비스의 외부 소스는 해당 서비스의 Dockerfile이나 Compose 설정에서 가져온다.
- 기존 `sim_build.sh`가 PX4-Autopilot, px4_msgs, Micro-XRCE-DDS-Agent를 호스트의 `tools/_git_clones/`에 내려받아 재사용하는 방식을 유지한다.
- `sim_run.sh`는 각 컨테이너의 Compose 라벨 `dronesimenv.terminal`을 확인해 값이 `"true"`일 때만 xterm을 연다. drone, ground, simulation에는 `"true"`를 지정한다.
- 새 서비스는 기본적으로 라벨을 생략하거나 `"false"`로 설정한다. 필요할 때 사용자가 `docker compose exec`로 접속한다.
- `sim_run.sh`를 실행한 원래 터미널에서 아무 키나 누르거나 Ctrl+C를 보내면 xterm 표시 여부와 관계없이 프로젝트의 모든 컨테이너를 종료하고 삭제한다.

## 이번 작업에서 제외할 사항

- 디렉터리 검색을 통한 새 서비스 자동 등록
- 예시로 든 communication 컨테이너의 실제 구현
