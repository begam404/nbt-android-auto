#!/bin/sh
# Host tests for REQ-091. Runs on any PC, nothing from the head unit is needed.
#   sh tests/host/run.sh      g++/gcc, clang++/clang, or zig c++/zig cc when neither is installed
# The C++98 warning set is the one of scripts/build-qnx.sh (a warning here is a warning in the VM build); the C file is
# built the way the QNX toolchain builds it (gcc 4.4.2, C with GNU extensions).
# Exit 0 = all checks passed. Exit 1 = a check failed. Exit 2 = no C or C++ compiler.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-}
CC=${CC:-}
if test -z "$CXX" -o -z "$CC"; then
  if command -v g++ >/dev/null 2>&1 && command -v gcc >/dev/null 2>&1; then
    CXX=${CXX:-g++}; CC=${CC:-gcc}
  elif command -v clang++ >/dev/null 2>&1 && command -v clang >/dev/null 2>&1; then
    CXX=${CXX:-clang++}; CC=${CC:-clang}
  elif command -v zig >/dev/null 2>&1; then
    CXX=${CXX:-"zig c++"}; CC=${CC:-"zig cc"}
  else
    echo "no C/C++ compiler (g++/gcc, clang++/clang or zig) found"; exit 2
  fi
fi
OUT=${TMPDIR:-/tmp}/req091-test.$$
trap 'rm -rf "$OUT"' EXIT INT TERM
mkdir -p "$OUT"

# A1: which sound source is live (audio_source.c is also compiled into the programs of the head unit)
if test -f tests/host/a1_audio_test.cpp; then
  $CC -std=gnu89 -O2 -Wall -Wextra -Werror -c src/android_auto/audio_source.c -o "$OUT/audio_source.o"
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a1_audio_test.cpp "$OUT/audio_source.o" -o "$OUT/a1"
  "$OUT/a1"
fi
