컨테이너 빌드시 사용하는 공통 이미지 구성을 변경합니다.

```text
ubuntu:24.04 ---> ros2_jazzy ---> drone, ground, simulation
ㄴ---> communication
```

또한 각 컨테이너 docker file은 각 컨테이너 디렉터리에 위치시킵니다.
tools/docker 에는 공통 이미지 dockerfile 만 있게 합니다.

```text
DroneSimEnv/
├── tools/docker/
│   └──  Dockerfile.ros2_jazzy
│   
├── drone/
│   └── Dockerfile.drone
├── communication/
│   └── Dockerfile.communication
├── ground/
│   └── Dockerfile.ground
├── simulation/
│   └── Dockerfile.simulation

```

# Docker 공통 이미지와 서비스별 Dockerfile 구성

## 목표와 대상

DroneSimEnv를 빌드하고 실행하는 개발자가 이미지 의존 관계를 쉽게 파악하고 각 서비스 디렉터리에서 빌드 설정을 관리할 수 있도록 한다.

## 확정한 구성

- ubuntu:24.04에서 ros2_jazzy 공통 이미지를 빌드한다. drone, ground, simulation은 이 이미지를 기반으로 한다.
- communication은 ubuntu:24.04를 직접 기반으로 한다.
- tools/docker/에는 Dockerfile.ros2_jazzy만 둔다.
- 서비스별 Dockerfile은 drone/Dockerfile.drone, ground/Dockerfile.ground, simulation/Dockerfile.simulation, communication/Dockerfile.communication에 둔다.
- 기존 WSL2 실행 지원을 유지한다.

## 완료 기준

Ubuntu에서 tools/sim_build.sh와 tools/sim_run.sh로 네 서비스를 빌드하고 구동한다. Gazebo, RViz2, QGroundControl 각각에서 실제 NVIDIA GPU 가속이 동작하는지 확인한다.

## 범위 제외

WSL2 환경 검증은 사용자가 별도로 수행한다.
