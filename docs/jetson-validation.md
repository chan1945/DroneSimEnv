# Jetson Orin Nano 8GB 실기체 검증

Jetson 전용 시험 환경에서 저장소 루트 기준으로 진행한다. 비행 제어기와 UART를 분리하고,
서비스 중단 시험은 다른 워크로드가 없는 정비 시간에 진행한다. 재부팅 후에도 저장소 루트에서
명령을 실행한다. 아래 상태 조회 명령을 각 시험 전후에 반복해 결과를 비교한다.

```bash
# 서비스별 컨테이너 ID, 시작 시각, 실행 이미지, 재시작 횟수와 정책을 확인한다.
docker compose -f compose.real.yaml ps -a
docker compose -f compose.real.yaml ps -aq | xargs -r docker inspect \
    --format '{{.Name}} {{.Id}} {{.State.StartedAt}} {{.Image}} {{.RestartCount}} {{.HostConfig.RestartPolicy.Name}}'
# 로컬 태그가 가리키는 이미지 ID와 아키텍처를 확인한다.
docker image inspect dronesimenv/drone:real dronesimenv/communication:real \
    --format '{{.RepoTags}} {{.Id}} {{.Architecture}}'
```

## 설치 및 업데이트

- [ ] 깨끗한 Jetson에서 Docker 자동 시작과 ARM64를 확인한다. 첫 실행은 이미지 누락으로
  종료하며 서비스 컨테이너가 생성되지 않아야 한다. 잘못된 대상도 빌드 전에 거부해야 한다.

```bash
systemctl is-enabled docker
docker info --format '{{.Architecture}}'
docker compose -f compose.real.yaml config --services
./tools/real_run.sh
./tools/real_build.sh ground
./tools/real_build.sh
docker compose -f compose.real.yaml ps -a
```

- [ ] 전체 빌드 후 ARM64 이미지 두 개만 준비되고 서비스 컨테이너는 없어야 한다.
  최초 실행 후 SSH를 종료하고 다시 접속해 두 서비스가 실행 중인지 확인한다.

```bash
./tools/real_run.sh
docker compose -f compose.real.yaml logs --tail 50 communication
docker compose -f compose.real.yaml exec drone bash
# 컨테이너 안에서 패키지를 확인하고 두 노드의 시작 로그를 확인한 뒤 Ctrl+C로 종료한다.
ros2 pkg prefix px4_msgs
ros2 pkg prefix drone_keyboard_control
ros2 launch drone_keyboard_control keyboard_control.launch.xml
exit
```

- [ ] 한 번에 한 서비스의 소스만 변경하고 아래 개별 빌드를 각각 시험한다.
  별도 SSH 세션에서 메모리와 스왑을 기록한다. 빌드 중 두 컨테이너의 ID, 시작 시각,
  실행 이미지가 유지되고 대상 태그의 이미지 ID만 바뀌어야 한다.
  매번 적용 후 해당 컨테이너만 교체되고 새 이미지 ID와 일치해야 한다.

```bash
# 별도 터미널에서 빌드 중 관찰하고 Ctrl+C로 종료한다.
vmstat 2
# 첫 번째 변경을 빌드하고 상태 비교 후 적용한다.
./tools/real_build.sh drone
./tools/real_run.sh
# 두 번째 변경을 빌드하고 상태 비교 후 적용한다.
./tools/real_build.sh communication
./tools/real_run.sh
sudo journalctl -k -b | grep -Ei 'out of memory|oom-kill'
```

## 복구 및 수동 중지

- [ ] 두 서비스가 10초 이상 실행된 뒤 아래 명령을 한 번에 하나씩 실행한다.
  매번 복구를 확인한 후 다음 시험을 진행한다. 대상의 재시작 횟수가 증가하고
  다른 컨테이너의 시작 시각은 유지되어야 한다.

```bash
# service에 시험할 서비스 이름을 지정한다. 두 번째 시험에서는 communication으로 바꾼다.
service=drone
# container는 선택한 서비스의 실행 중인 컨테이너 ID다.
container=$(docker compose -f compose.real.yaml ps -q "$service")
# pid는 호스트에서 확인한 해당 컨테이너의 주 프로세스 번호다.
pid=$(docker inspect --format '{{.State.Pid}}' "$container")
[[ $pid =~ ^[0-9]+$ && $pid -gt 1 ]] && sudo kill -KILL "$pid"
```

- [ ] 두 서비스 가동 상태에서 Docker 재시작과 Jetson 재부팅을 각각 시험한다.
  매번 SSH 재접속 후 실행 스크립트 호출 없이 두 서비스가 가동되는지 확인한다.
  정상 종료 후 전원을 다시 공급하는 경우에도 같은 결과를 확인한다.

```bash
sudo systemctl restart docker
# 상태 확인 후 별도로 진행한다.
sudo reboot
```

- [ ] 아래에서 한 서비스만 중지한 뒤 위의 Docker 재시작 및 재부팅 시험을 반복한다.
  중지한 서비스만 Exited 상태여야 한다. start로 재개한 뒤 다음 서비스를 시험한다.
  마지막에는 한 서비스를 중지하고 real_run.sh로 두 서비스가 모두 시작되는지 확인한다.

```bash
docker compose -f compose.real.yaml stop drone
# 재시작 및 재부팅 후 상태 확인
docker compose -f compose.real.yaml start drone
docker compose -f compose.real.yaml stop communication
# 재시작 및 재부팅 후 상태 확인
docker compose -f compose.real.yaml start communication
docker compose -f compose.real.yaml stop drone
./tools/real_run.sh
```
