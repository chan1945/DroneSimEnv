#!/usr/bin/env bash
# Jetson에서 실기체 Compose의 전체 이미지 또는 지정한 이미지 하나를 순차 빌드합니다.
set -euo pipefail

if [[ $# == 1 && $1 == --help ]]; then
    echo "Usage: $0 [SERVICE] (default: all real services)"
    exit 0
fi
if (( $# > 1 )); then
    echo "Usage: $0 [SERVICE]" >&2
    exit 1
fi

# 호출 위치와 무관하게 저장소 루트의 실기체 설정을 사용합니다.
cd "$(dirname "$0")/.."
# compose 배열은 모든 명령에 같은 프로젝트 파일을 전달합니다.
compose=(docker compose -f compose.real.yaml)
"${compose[@]}" version
"${compose[@]}" config --quiet
# services는 Compose 출력이 성공한 경우에만 빌드 대상으로 사용합니다.
services=$("${compose[@]}" config --services)
[[ -n $services ]] || { echo "No real services configured" >&2; exit 1; }
if (( $# == 1 )); then
    if [[ $1 == *$'\n'* || $'\n'$services$'\n' != *$'\n'"$1"$'\n'* ]]; then
        echo "Unknown service '$1'. Available services:" >&2
        echo "$services" >&2
        exit 1
    fi
    services=$1
fi

# architecture는 원격 데몬에서 잘못된 아키텍처로 빌드하는 경우도 차단합니다.
architecture=$(docker info --format '{{.Architecture}}')
case "$(uname -m):$architecture" in
    aarch64:aarch64|aarch64:arm64|arm64:arm64|arm64:aarch64) ;;
    *) echo "Native ARM64 host and Docker daemon required" >&2; exit 1 ;;
esac

# service를 한 줄씩 읽고 이전 빌드가 끝나면 다음 이미지를 빌드합니다.
while IFS= read -r service; do
    if ! "${compose[@]}" build "$service"; then
        echo "Build failed: $service" >&2
        exit 1
    fi
done <<< "$services"
