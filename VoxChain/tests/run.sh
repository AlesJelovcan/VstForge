#!/usr/bin/env bash
# VoxChain engine tests: plain g++, no JUCE needed. Run from anywhere:  VoxChain/tests/run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p bin
CXX="${CXX:-g++}"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I../Source -I../../PedalForge/Source voxtest.cpp -o bin/voxtest
./bin/voxtest
if [[ "${1:-}" == "--full" ]]; then
    "$CXX" -std=c++17 -O1 -g -fsanitize=address,undefined -I../Source -I../../PedalForge/Source voxtest.cpp -o bin/voxtest_asan
    ./bin/voxtest_asan >/dev/null && echo "voxtest (ASan) ok"
fi
