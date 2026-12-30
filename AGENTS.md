# 코드 작성 지침
- 모든 함수, 변수에는 무엇을 하는지, 어떻게 작동하는지 설명하는 주석이 추가되어 있어야 합니다.
- 모든 스크립트, 코드파일 맨위는 무엇을 하는 스크립트,파일인지 설명하는 주석이 추가되어야 합니다.

# 요청 처리 지침

- 오타 수정, 단순 조회, 지시가 명확한 작업은 질문 없이 바로 수행한다.
- 요청에 상위 목표(Why), 대상(Who), 완료 기준(Success), 제약 조건(Constraint) 중 하나라도 빠져 있어서 방향이 달라질 수 있다면, 계획·코드 작성 전에 반드시 `interview-me` 스킬을 먼저 실행한다.
- 인터뷰로 의도가 확정되면 목표(Why)와 하지 않을 것(Out of scope)을 파일로 저장하고, 새 세션에서 구현할 수 있도록 그 자리에서 턴을 멈춘다.

# Dockerfile 코드 스타일 지침
- 현재 디렉터리의 Dockerfile은 해당 코드 스타일을 따라야 합니다.
1. 큰 작업 단위마다 ######################################################################## 구분선 사용
2. 구분선 사이 짧은 섹션 제목사용
3. 패키지는 한 줄에 하나씩 배치
4. 긴 shell command는 \로 줄바꿈
5. WORKDIR, COPY, RUN 순서를 논리적으로 정리




- 예시
```
########################################################################
# base image and basic tools
########################################################################
# This stage contains tools that every DroneSimEnv container needs.
FROM ${CUDA_IMAGE} AS base_amd64

# Do not ask questions while packages are being installed.
ENV DEBIAN_FRONTEND=noninteractive
SHELL ["/bin/bash", "-c"]

# Install shared command-line tools only once.
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    curl \
    git \
    gnupg2 \
    locales \
    lsb-release \
    python3-pip \
    software-properties-common \
    sudo \
    tmux \
    tzdata \
    wget \
    && rm -rf /var/lib/apt/lists/*


########################################################################
# Install ROS 2 Humble
########################################################################
# This stage adds ROS 2 Humble to the shared base image.
FROM base_amd64 AS ros2_humble

# Use UTF-8 text so ROS 2 tools and terminals can handle normal characters.
RUN locale-gen en_US.UTF-8 \
    && update-locale LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8
ENV LANG=en_US.UTF-8
ENV LC_ALL=en_US.UTF-8

# Add the official ROS 2 package source, then install ROS 2 and build tools.
RUN curl -fsSL https://raw.githubusercontent.com/ros/rosdistro/master/ros.key \
        -o /usr/share/keyrings/ros-archive-keyring.gpg \
    && echo "deb [arch=$(dpkg --print-architecture) signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] http://packages.ros.org/ros2/ubuntu $(. /etc/os-release && echo $UBUNTU_CODENAME) main" \
        > /etc/apt/sources.list.d/ros2.list \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
        ros-dev-tools \
        ros-humble-ament-cmake-clang-format \
        ros-humble-bondcpp \
        ros-humble-desktop \
        ros-humble-vision-msgs \
    && rm -rf /var/lib/apt/lists/* \
    && rosdep init \
    && rosdep update \
    && echo "source /opt/ros/humble/setup.bash" >> /root/.bashrc
```