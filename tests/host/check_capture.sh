#!/bin/sh
# Syntax/type check of the capture side of REQ-091 B9 (src/android_auto/aa_mic.cpp, aa_video_capture.cpp) on a PC.
# The NBT-AAD core header is replaced by tests/host/qnx-stub/aa_session.hpp and the QNX <spawn.h> is not needed here;
# everything else is compiled as it is. No head unit library is linked (only -c: compile, no link).
#
#   sh tests/host/check_capture.sh        (CXX from the environment, else zig c++/g++/clang++)
set -e
cd "$(dirname "$0")/../.."
if test -z "$CXX"; then
  if command -v zig >/dev/null 2>&1; then
    CXX="zig c++"
  elif command -v g++ >/dev/null 2>&1; then
    CXX=g++
  elif command -v clang++ >/dev/null 2>&1; then
    CXX=clang++
  else
    echo "check_capture: no C++ compiler (zig/g++/clang++)"; exit 2
  fi
fi
OUT=${TMPDIR:-/tmp}/req091-capture.$$
trap 'rm -rf "$OUT"' EXIT INT TERM
mkdir -p "$OUT"
$CXX -c -std=gnu++0x -O1 -Wall -Wextra -Werror -D_QNX_SOURCE \
  -Itests/host/qnx-stub -Isrc/android_auto -Isrc/carplay \
  src/android_auto/aa_mic.cpp -o "$OUT/aa_mic.o"
$CXX -c -std=gnu++0x -O1 -Wall -Wextra -Werror -D_QNX_SOURCE \
  -Itests/host/qnx-stub -Isrc/android_auto -Isrc/carplay \
  src/android_auto/aa_video_capture.cpp -o "$OUT/aa_video_capture.o"
echo "capture (B9) syntax: OK"
