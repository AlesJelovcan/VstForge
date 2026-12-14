#!/usr/bin/env bash
# MasterForge engine tests: plain g++, no JUCE needed. Run from anywhere:
#   MasterForge/tests/run.sh          engine tests (~30 s)
#   MasterForge/tests/run.sh --full   + AddressSanitizer / UndefinedBehaviorSanitizer run
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p bin
CXX="${CXX:-g++}"
"$CXX" -std=c++17 -O2 -Wall -Wextra enginetest.cpp -o bin/enginetest
./bin/enginetest
if [[ "${1:-}" == "--full" ]]; then
    "$CXX" -std=c++17 -O1 -g -fsanitize=address,undefined enginetest.cpp -o bin/enginetest_asan
    echo "== with sanitizers"
    ./bin/enginetest_asan > /dev/null && echo "sanitizers: ALL OK"
fi
