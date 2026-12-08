# 컨테이너 기반 이미지와 ROS 2 전환

## 목표

DroneSimEnv 사용자가 Ubuntu 24.04 기반 CUDA 13.5.0과 ROS 2 Jazzy에서 기존 시뮬레이션을 빌드하고 실행할 수 있도록 컨테이너 환경을 전환한다. Drone·Simulation·Ground는 `nvcr.io/nvidia/cuda:13.5.0-devel-ubuntu24.04`를 공통 베이스로 사용한다. Ground의 QGroundControl은 공식 v5.1.5 x86_64 AppImage를 사용한다. [요청 원본](../../tools/docker/plan.md)

## 완료 기준

- Ubuntu 호스트에서 `./tools/sim_build.sh`로 세 서비스 이미지를 빌드하고 `./tools/sim_run.sh`로 실행한다.
- PX4 SITL, Gazebo, RViz2가 구동되고 QGroundControl이 SITL에 연결된다.
- Drone에서 PX4 DDS 토픽과 Gazebo 브리지의 ROS 2 토픽을 수신한다.
- 재빌드 방법과 새 버전을 README 및 관련 문서에 반영한다.

## 범위 밖

- WSL2/WSLg 실행 검증은 사용자가 별도로 진행한다.
- 키보드 조종 동작 검증은 Ubuntu를 포함해 사용자가 직접 진행한다.
