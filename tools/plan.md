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
