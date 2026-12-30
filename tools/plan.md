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