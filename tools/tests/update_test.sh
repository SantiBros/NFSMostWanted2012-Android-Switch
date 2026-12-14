#!/usr/bin/env bash
# update_test.sh [the .nro]: tests the in-game updater's own parts (src/game/update_core.cpp) on a computer. Builds
# tools/tests/update_test.cpp, serves a made-up file with tools/tests/update_test_server.py, checks a built .nro
# (build-switch/NFSMostWanted2012.nro by default) and reads GitHub's real list of releases (with the gh tool, when
# it is there and logged in).
set -euo pipefail
R=$(cd "$(dirname "$0")/../.." && pwd)
NRO=${1:-$R/build-switch/NFSMostWanted2012.nro}
[ -f "$NRO" ] || { echo "no .nro at $NRO: build the Switch version first, or name one"; exit 1; }
T=$(mktemp -d)
trap 'kill $SERVER 2>/dev/null || true; rm -rf "$T"' EXIT
g++ -std=c++20 -O2 -Wall -I"$R/src" "$R/tools/tests/update_test.cpp" "$R/src/game/update_core.cpp" -o "$T/update_test"
head -c 3000017 /dev/urandom > "$T/served.bin"  # an odd size: the last chunk is a part
EXTRA=()
if command -v gh > /dev/null && gh api "repos/SantiBros/NFSMostWanted2012-Android-Switch/releases?per_page=30" > "$T/releases.json" 2> /dev/null; then
    EXTRA=("$T/releases.json")
fi
PORT=$((20000 + RANDOM % 20000))
python3 "$R/tools/tests/update_test_server.py" "$T/served.bin" "$PORT" &
SERVER=$!
for _ in $(seq 50); do (exec 3<> /dev/tcp/127.0.0.1/$PORT) 2> /dev/null && break; sleep 0.1; done
"$T/update_test" "$PORT" "$T/served.bin" "$NRO" "${EXTRA[@]}"
