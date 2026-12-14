#!/usr/bin/env bash
# PercForge engine tests: plain g++, no JUCE needed. Run from anywhere:  PercForge/tests/run.sh  (--full adds ASan)
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p bin
CXX="${CXX:-g++}"
"$CXX" -std=c++17 -O2 -Wall -Wextra -I../Source perctest.cpp -o bin/perctest
./bin/perctest
if [[ "${1:-}" == "--full" ]]; then
    "$CXX" -std=c++17 -O1 -g -fsanitize=address,undefined -I../Source perctest.cpp -o bin/perctest_asan
    ./bin/perctest_asan >/dev/null && echo "perctest (ASan) ok"
fi
