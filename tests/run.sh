#!/usr/bin/env bash
# Host test suite. Only platform-free translation units belong here: the
# sources under test must build and run on Linux with no Windows header.
#
#   tests/run.sh
#
# Windows-only behaviour is verified by the MinGW cross-build and a live game
# run, never from this script.

set -euo pipefail
cd "$(dirname "$0")/.."

CXX=${CXX:-g++}
command -v "$CXX" >/dev/null || {
    echo "[!] $CXX not found" >&2
    exit 1
}

FLAGS=(-std=c++20 -O2 -Wall -Wextra -Wshadow -Ishim/src)
OUT=tests/build
mkdir -p "$OUT"

step() { printf '[*] %s\n' "$1"; }

step "anticheat_policy_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/anticheat_policy_test" \
    tests/anticheat_policy_test.cpp shim/src/abi/anticheat_policy.cpp
"$OUT/anticheat_policy_test"

step "anticheat_indicator_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/anticheat_indicator_test" tests/anticheat_indicator_test.cpp
"$OUT/anticheat_indicator_test"

step "anticheat_options_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/anticheat_options_test" tests/anticheat_options_test.cpp
"$OUT/anticheat_options_test"

step "eos_result_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/eos_result_test" \
    tests/eos_result_test.cpp shim/src/abi/eos_result.cpp
"$OUT/eos_result_test"

step "anticheat_notifications_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/anticheat_notifications_test" \
    tests/anticheat_notifications_test.cpp
"$OUT/anticheat_notifications_test"

step "eos_types_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/eos_types_test" tests/eos_types_test.cpp
"$OUT/eos_types_test"

step "worker_state_test"
"$CXX" "${FLAGS[@]}" -o "$OUT/worker_state_test" tests/worker_state_test.cpp
"$OUT/worker_state_test"

printf '\n[ok] host suite passed\n'
