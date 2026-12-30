#!/usr/bin/env bash
# 실기체 로컬 이미지를 모두 확인한 뒤 변경된 서비스를 적용하고 상태를 표시합니다.
set -euo pipefail

if (( $# )); then
    echo "Usage: $0" >&2
    exit 1
fi
# 저장소 루트에서 compose 배열로 동일한 실기체 설정을 선택합니다.
cd "$(dirname "$0")/.."
compose=(docker compose -f compose.real.yaml)
"${compose[@]}" config --quiet
docker info >/dev/null
# services 목록을 먼저 읽어 구성 조회 실패 시 실행을 중단합니다.
services=$("${compose[@]}" config --services)
# missing은 하나라도 로컬 이미지가 없으면 전체 시작을 차단합니다.
missing=false
# service별 image 태그를 Compose에서 조회해 개별 빌드 명령을 안내합니다.
while IFS= read -r service; do
    image=$("${compose[@]}" config --images "$service")
    if ! docker image inspect "$image" >/dev/null; then
        echo "Missing local image $image. Run ./tools/real_build.sh $service" >&2
        missing=true
    fi
done <<< "$services"
if [[ $missing == true ]]; then
    exit 1
fi

"${compose[@]}" up -d --no-build --pull never
"${compose[@]}" ps -a
