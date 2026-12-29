#!/usr/bin/env bash
# Compose 프로젝트를 실행하고 라벨이 지정된 컨테이너의 tmux를 xterm에 연결합니다.
set -euo pipefail

# PROJECT_ROOT: 어느 디렉터리에서 호출해도 같은 Compose 프로젝트를 사용합니다.
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# cleanup: 정상 종료와 오류 및 신호 처리 시 원래 종료 코드를 보존하며 프로젝트를 정리합니다.
cleanup() {
    # status: 정리 실패 시에도 호출자가 실패를 감지하도록 종료 코드를 관리합니다.
    local status=$?
    trap - EXIT
    trap '' INT TERM
    echo "Stopping and removing DroneSimEnv containers..."
    docker compose down --remove-orphans || status=1
    exit "${status}"
}

# configure_x11_access: 호스트 xhost로 로컬 Docker의 X11 접근을 허용하고 실패 시 GUI 관련 경고를 출력합니다.
configure_x11_access() {
    # xhost가 없거나 권한 설정에 실패해도 실행을 중단하지 않고 사용자가 원인을 볼 수 있게 알립니다.
    if command -v xhost >/dev/null 2>&1; then
        if ! xhost +local:docker >/dev/null 2>&1; then
            echo "WARNING: X11 access was not granted. GUI windows may not open." >&2
        fi
    else
        echo "WARNING: xhost is unavailable. GUI windows may not open." >&2
    fi
}

# open_terminal: 실제 컨테이너 라벨을 읽고 명시적으로 요청한 경우에만 tmux에 접속합니다.
open_terminal() {
    # id: Compose가 돌려준 컨테이너 ID로 복제본마다 정확한 대상에 접속합니다.
    local id="$1"
    # metadata: 같은 컨테이너의 터미널 설정과 Compose 서비스 이름을 한 번에 조회합니다.
    local metadata
    metadata="$(docker inspect --format '{{with .Config.Labels}}{{index . "dronesimenv.terminal"}}
{{index . "com.docker.compose.service"}}
{{index . "dronesimenv.title"}}
{{index . "dronesimenv.workdir"}}{{end}}' "${id}")"
    # fields: 줄 단위로 분리해 라벨 값의 공백과 빈 필드를 유지합니다.
    local -a fields
    mapfile -t fields <<< "${metadata}"
    [[ "${fields[0]}" == true ]] || return 0
    # service: tmux 세션 이름과 기본 창 제목에는 Compose 서비스 이름을 사용합니다.
    local service="${fields[1]}"
    # title과 workdir: 선택 라벨이 없으면 서비스 이름과 루트 경로를 사용합니다.
    local title="${fields[2]:-${service}}"
    local workdir="${fields[3]:-/}"
    command -v xterm >/dev/null || {
        echo "ERROR: Install xterm to open ${service}." >&2
        return 1
    }
    # WINDOWID: 새 xterm 안에서 확장해 키보드 제어 노드가 입력 창을 구별하게 합니다.
    # shellcheck disable=SC2016
    xterm -bg black -fg white -T "${title}" -e bash -c '
        exec docker exec -it --env "WINDOWID=${WINDOWID:?}" "$1" \
            tmux new-session -A -s "$2" -c "$3"
    ' bash "${id}" "${service}" "${workdir}" &
}

# main: 프로젝트 전체를 시작하고 원래 터미널에서 키 입력이나 종료 신호를 기다립니다.
main() {
    if [[ $# == 1 && ( $1 == --help || $1 == -h ) ]]; then
        echo "Usage: $0 [--help]"
        echo "Start Compose services. Press any key or Ctrl+C here to remove them."
        return
    fi
    if [[ $# != 0 ]]; then
        echo "ERROR: unexpected argument: $1" >&2
        return 1
    fi
    cd "${PROJECT_ROOT}"
    # COMPOSE_FILE: 호스트의 다른 프로젝트 설정과 관계없이 루트 등록 목록을 사용합니다.
    export COMPOSE_FILE="${PROJECT_ROOT}/compose.yaml"
    if grep -qi microsoft /proc/version; then
        # DRONESIMENV_RUNTIME: WSL 커널에서 WSLg 소켓과 장치 설정을 상속합니다.
        export DRONESIMENV_RUNTIME=wsl
    fi
    docker compose config --quiet
    docker info >/dev/null
    configure_x11_access
    trap cleanup EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    docker compose up -d --no-build --force-recreate --remove-orphans
    # ids와 id: 실행 중인 프로젝트 컨테이너 목록을 한 번 받아 각각의 라벨을 확인합니다.
    local ids id
    # tmuxinator가 기존 세션과 창을 생성할 시간을 확보합니다.
    sleep 3
    ids="$(docker compose ps -q --status running)"
    for id in ${ids}; do
        open_terminal "${id}"
    done

    echo "DroneSimEnv is running. Press any key in this window to stop it."
    IFS= read -r -n 1 -s || echo "Input closed. Stopping containers."
}

main "$@"
