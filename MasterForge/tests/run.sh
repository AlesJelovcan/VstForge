#!/usr/bin/env bash
# MasterForge engine tests: plain g++, no JUCE needed. Run from anywhere:
#   MasterForge/tests/run.sh          engine tests (~30 s)
#   MasterForge/tests/run.sh --full   + AddressSanitizer / UndefinedBehaviorSanitizer run
#   MasterForge/tests/run.sh --render [mix.wav]   presets rendered to tests/renders, click and aliasing measurements
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p bin
CXX="${CXX:-g++}"
if [[ "${1:-}" == "--render" ]]; then
    mkdir -p renders
    "$CXX" -std=c++17 -O2 -Wall -Wextra render.cpp -o bin/render
    mix="${2:-}"; [[ -n "$mix" ]] && mix="$(cd "$OLDPWD" && realpath "$mix")"
    exec ./bin/render $mix
fi
"$CXX" -std=c++17 -O2 -Wall -Wextra enginetest.cpp -o bin/enginetest
./bin/enginetest
if [[ "${1:-}" == "--full" ]]; then
    "$CXX" -std=c++17 -O1 -g -fsanitize=address,undefined enginetest.cpp -o bin/enginetest_asan
    echo "== with sanitizers"
    ./bin/enginetest_asan > /dev/null && echo "sanitizers: ALL OK"
fi
