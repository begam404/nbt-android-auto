#!/bin/sh
# Host tests for REQ-091 (A4 cluster_hud, A2 rvc_return). Runs on any PC, nothing from the head unit is needed.
#   sh tests/host/run.sh            g++ (clang++, or zig c++ when neither is installed), C++98 like the QNX toolchain
# Exit 0 = all checks passed. Exit 1 = a check failed. Exit 2 = no C++ compiler.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-}
if test -z "$CXX"; then
  if command -v g++ >/dev/null 2>&1; then CXX=g++
  elif command -v clang++ >/dev/null 2>&1; then CXX=clang++
  elif command -v zig >/dev/null 2>&1; then CXX="zig c++"
  else echo "no C++ compiler (g++/clang++/zig) found"; exit 2; fi
fi
OUT=${TMPDIR:-/tmp}/req091-test.$$
trap 'rm -rf "$OUT"' EXIT INT TERM
mkdir -p "$OUT"
# C++98 + the same warning set as scripts/build-qnx.sh, so a warning here is a warning in the VM build
if test -f tests/host/a4_cluster_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a4_cluster_test.cpp \
    src/android_auto/knob/cluster_hud.cpp -o "$OUT/a4"
  "$OUT/a4"
fi
if test -f tests/host/a2_rvc_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a2_rvc_test.cpp -o "$OUT/a2"
  "$OUT/a2"
fi
