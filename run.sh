#!/usr/bin/env bash
# Mac·Linux: rogu.cpp 를 빌드하고 바로 실행한다. 소스가 그대로면 빌드는 건너뛴다.
# 인자는 게임에 그대로 넘긴다: ./run.sh 42 = 메뉴 없이 시드 42 로 바로 한 판
set -euo pipefail
cd "$(dirname "$0")"

if [ ! -x rogu ] || [ rogu.cpp -nt rogu ]; then
    echo "빌드 중..."
    c++ -std=c++14 -O2 -Wall -Wextra -pedantic -o rogu rogu.cpp
fi
exec ./rogu "$@"
