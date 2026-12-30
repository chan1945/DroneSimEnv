#!/usr/bin/env bash

# 외부 Git 소스를 준비하고 공통 이미지와 루트 Compose에 등록된 모든 서비스 이미지를 빌드합니다.
# 기존 소스 캐시의 원격 주소·변경 여부를 검사하고 지정된 Git 참조로 맞춘 뒤 의존 순서대로 Docker를 호출합니다.
# 명령 실패, 미정의 변수 사용, 파이프라인 실패를 감지하면 이후 빌드를 중단합니다.
set -euo pipefail

# SCRIPT_DIR: BASH_SOURCE[0]의 부모를 절대 경로로 계산해 실행 위치와 무관하게 tools 디렉터리를 찾습니다.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# PROJECT_ROOT: SCRIPT_DIR의 상위 절대 경로로, Docker 빌드 컨텍스트와 저장소 내 경로의 기준입니다.
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
# GIT_CLONE_DIR: tools/_git_clones에 외부 저장소를 캐시해 서비스 workspace와 분리하고 다음 빌드에서 재사용합니다.
GIT_CLONE_DIR="${SCRIPT_DIR}/_git_clones"

# REPOS: 외부 소스별 Git URL·요청 참조·캐시 폴더명을 세미콜론으로 연결한 문자열 배열입니다.
# prepare_git_sources가 각 항목을 세 필드로 나누고 prepare_repo에 전달합니다.
REPOS=(
    # simulation: PX4 v1.16.2와 해당 커밋에 고정된 하위 모듈을 준비합니다.
    "https://github.com/PX4/PX4-Autopilot.git;v1.16.2;PX4-Autopilot"

    # ground: QGC AppImage를 Dockerfile에서 받으므로 여기서 준비할 Git 저장소는 없습니다.

    # drone: PX4 1.16 계열 메시지 정의를 준비합니다.
    "https://github.com/PX4/px4_msgs.git;release/1.16;px4_msgs"

    # communication: 시뮬레이션용 DDS Agent 버전을 고정합니다.
    "https://github.com/eProsima/Micro-XRCE-DDS-Agent.git;v2.4.3;Micro-XRCE-DDS-Agent"
)

# usage: 인자 없이 호출하며 사용법, 이미지 빌드 순서, 외부 소스 캐시 경로를 표준 출력에 표시합니다.
usage() {
    cat <<EOF
Usage:
  $0
  $0 --help

Builds the shared ROS 2 image and all registered Compose services.
Before building, this script prepares Git sources in:
  ${GIT_CLONE_DIR}
EOF
}

# require_docker: PATH의 Docker 명령과 docker info를 검사하고 데몬 접근이 불가능하면 종료 코드 1로 끝냅니다.
require_docker() {
    # 실행 파일 존재 여부를 먼저 확인하고 현재 사용자의 Docker 데몬 접근 가능 여부를 검사합니다.
    command -v docker >/dev/null 2>&1 || {
        echo "ERROR: Docker is not installed or is not on PATH." >&2
        exit 1
    }

    docker info >/dev/null 2>&1 || {
        echo "ERROR: Docker is not ready for the current user." >&2
        exit 1
    }
}

# require_git: 외부 소스 준비에 사용할 호스트 Git을 PATH에서 찾고 없으면 오류 메시지와 함께 종료합니다.
require_git() {
    # 캐시 검증·복제는 Docker 빌드 전에 호스트에서 수행하므로 컨테이너의 Git으로 대체되지 않습니다.
    command -v git >/dev/null 2>&1 || {
        echo "ERROR: Git is not installed or is not on PATH." >&2
        exit 1
    }
}

# normalise_git_url: $1 URL 끝의 슬래시와 .git을 차례로 제거하고 비교용 문자열을 표준 출력에 반환합니다.
normalise_git_url() {
    # url: 입력 URL을 지역 변수로 복사해 접미사를 제거하되 원래 호출부의 값은 바꾸지 않습니다.
    local url="$1"

    url="${url%/}"
    url="${url%.git}"
    printf '%s\n' "${url}"
}

# validate_existing_repo: $1 캐시 경로의 Git 루트와 origin을 $2 예상 URL과 비교해 관리 대상 저장소인지 확인합니다.
# 심볼릭 링크·다른 저장소 내부 경로·잘못된 origin은 오류로 종료해 알 수 없는 디렉터리를 변경하지 않습니다.
validate_existing_repo() {
    # repo_path: $1에서 받은 캐시 경로로, 디렉터리 유형과 Git 루트·origin 조회의 작업 위치로 사용합니다.
    local repo_path="$1"
    # expected_url: $2의 예상 Git URL을 보관하고 정규화한 뒤 실제 origin과 비교합니다.
    local expected_url="$2"
    # actual_root: git rev-parse로 조회한 저장소 최상위 경로를 저장해 repo_path 자체가 루트인지 확인합니다.
    local actual_root
    # actual_url: git config로 읽은 origin 주소를 저장해 비어 있지 않은지와 예상 저장소 일치 여부를 검사합니다.
    local actual_url

    [[ -d "${repo_path}" && ! -L "${repo_path}" ]] || {
        echo "ERROR: cached repository is not a normal directory: ${repo_path}" >&2
        exit 1
    }

    git -C "${repo_path}" rev-parse --is-inside-work-tree >/dev/null 2>&1 || {
        echo "ERROR: cached folder is not a Git repository: ${repo_path}" >&2
        exit 1
    }

    actual_root="$(git -C "${repo_path}" rev-parse --show-toplevel)"
    [[ "${actual_root}" == "$(cd "${repo_path}" && pwd -P)" ]] || {
        echo "ERROR: cached repository has an unexpected Git root: ${repo_path}" >&2
        exit 1
    }

    actual_url="$(git -C "${repo_path}" config --get remote.origin.url || true)"
    [[ -n "${actual_url}" ]] || {
        echo "ERROR: cached repository has no origin remote: ${repo_path}" >&2
        exit 1
    }

    [[ "$(normalise_git_url "${actual_url}")" == "$(normalise_git_url "${expected_url}")" ]] || {
        echo "ERROR: cached repository origin does not match: ${repo_path}" >&2
        exit 1
    }
}

# checkout_requested_ref: $1 저장소에서 $2 참조를 찾고 없으면 원격 참조·태그를 받아 커밋을 확정합니다.
# 로컬 변경이 있으면 종료하고, 변경이 없는 저장소만 요청 커밋으로 detached checkout합니다.
checkout_requested_ref() {
    # repo_path: $1의 저장소 경로를 Git 참조 조회·변경 검사·checkout의 작업 위치로 사용합니다.
    local repo_path="$1"
    # ref: $2의 태그·브랜치·커밋 표현식을 보관해 ^{commit}으로 해석 가능한지 검사합니다.
    local ref="$2"
    # requested_commit: ref를 실제 커밋 해시로 해석한 결과를 저장해 checkout 대상을 고정합니다.
    local requested_commit
    # repo_status: git status --porcelain 출력으로 추적·미추적 변경을 확인하고 덮어쓰기 가능성을 차단합니다.
    local repo_status

    if ! git -C "${repo_path}" rev-parse --verify --quiet "${ref}^{commit}" >/dev/null; then
        echo "Downloading ${ref} for $(basename "${repo_path}")..."
        git -C "${repo_path}" fetch --quiet --tags origin
    fi

    repo_status="$(git -C "${repo_path}" status --porcelain --untracked-files=normal)"
    [[ -z "${repo_status}" ]] || {
        echo "ERROR: cached repository has local changes: ${repo_path}" >&2
        exit 1
    }

    # 브랜치를 이동시키지 않는 detached checkout으로 빌드 소스를 확인된 커밋에 맞춥니다.
    requested_commit="$(git -C "${repo_path}" rev-parse --verify "${ref}^{commit}")"
    git -C "${repo_path}" checkout --quiet --detach "${requested_commit}"
}

# prepare_repo: $1 URL, $2 참조, $3 캐시 폴더명으로 외부 저장소를 재사용하거나 새로 복제합니다.
# 저장소를 요청 커밋으로 맞추고 PX4에 대해서는 해당 커밋의 하위 모듈까지 재귀적으로 초기화합니다.
prepare_repo() {
    # repo_url: $1의 원격 URL을 기존 캐시 검증 또는 새 git clone의 원본으로 사용합니다.
    local repo_url="$1"
    # repo_ref: $2의 요청 참조를 clone과 checkout에 전달해 원하는 버전의 소스를 준비합니다.
    local repo_ref="$2"
    # repo_name: $3의 캐시 폴더명을 보관하며 PX4 전용 하위 모듈 처리 여부도 이 값으로 구분합니다.
    local repo_name="$3"
    # repo_path: GIT_CLONE_DIR와 repo_name을 연결해 검사·복제·checkout에 사용할 절대 경로를 구성합니다.
    local repo_path="${GIT_CLONE_DIR}/${repo_name}"

    if [[ -e "${repo_path}" || -L "${repo_path}" ]]; then
        validate_existing_repo "${repo_path}" "${repo_url}"
        echo "Using cached ${repo_name} source."
    else
        echo "Cloning ${repo_name} source..."
        if [[ "${repo_name}" == "PX4-Autopilot" ]]; then
            # PX4는 하위 모듈 소스가 필요하므로 최초 복제부터 --recursive를 사용합니다.
            git clone --recursive --branch "${repo_ref}" "${repo_url}" "${repo_path}"
        else
            git clone --branch "${repo_ref}" "${repo_url}" "${repo_path}"
        fi
    fi

    checkout_requested_ref "${repo_path}" "${repo_ref}"

    if [[ "${repo_name}" == "PX4-Autopilot" ]]; then
        # 하위 모듈 URL을 동기화하고 상위 커밋이 지정한 버전으로 누락된 하위 모듈을 준비합니다.
        git -C "${repo_path}" submodule sync --recursive
        git -C "${repo_path}" submodule update --init --recursive
    fi
}

# prepare_git_sources: 캐시 루트를 만든 뒤 REPOS를 순회하며 각 항목을 파싱하고 prepare_repo로 준비합니다.
# 필수 세 필드가 비어 있으면 Dockerfile이 소스를 복사하기 전에 설정 오류로 종료합니다.
prepare_git_sources() {
    # repo: REPOS에서 읽은 세미콜론 구분 문자열 한 개를 보관해 read에 전달합니다.
    local repo
    # repo_url: IFS=';' read가 분리한 첫 번째 필드이며 외부 저장소의 원격 URL입니다.
    local repo_url
    # repo_ref: read가 분리한 두 번째 필드이며 준비할 Git 태그·브랜치·커밋 참조입니다.
    local repo_ref
    # repo_name: read가 분리한 세 번째 필드이며 GIT_CLONE_DIR 아래 캐시 폴더 이름입니다.
    local repo_name

    mkdir -p "${GIT_CLONE_DIR}"

    for repo in "${REPOS[@]}"; do
        # IFS: 이 read 명령에서만 구분자를 세미콜론으로 설정해 URL·참조·폴더명을 세 지역 변수에 나눠 저장합니다.
        IFS=';' read -r repo_url repo_ref repo_name <<< "${repo}"
        [[ -n "${repo_url}" && -n "${repo_ref}" && -n "${repo_name}" ]] || {
            echo "ERROR: invalid Git repository setting: ${repo}" >&2
            exit 1
        }
        prepare_repo "${repo_url}" "${repo_ref}" "${repo_name}"
    done
}

# main: 캐시를 준비하고 공통 이미지가 완성되면 등록된 서비스 전체를 빌드합니다.
main() {
    # 기본 동작은 전체 빌드이며 첫 인자가 도움말 옵션이면 준비 작업 없이 사용법만 출력합니다.
    case "${1:-}" in
        "") ;;
        -h|--help|help)
            usage
            return
            ;;
        *)
            echo "ERROR: unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
    esac

    require_docker
    require_git
    cd "${PROJECT_ROOT}"
    docker compose -f compose.yaml config --quiet
    prepare_git_sources
    docker build -f tools/docker/Dockerfile.ros2_jazzy \
        -t dronesimenv/ros2_jazzy:ubuntu24.04 .
    docker compose -f compose.yaml build
    echo "All DroneSimEnv images are ready."
}

main "$@"
