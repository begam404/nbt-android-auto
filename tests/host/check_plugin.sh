#!/bin/sh
# Syntax/type check of the HMI plugin (src/idrive/aa_entry_plugin.cpp) on a PC. The car's HMI libraries are not needed
# and are not used: only the compiler looks at the file, no HMI function is called.
#
#   sh tests/host/check_plugin.sh          (CXX from the environment, else zig c++/g++/clang++)
#
# The include paths of the QNX build are kept (src/android_auto holds autostart.h). Two things are adjusted for the PC,
# and nothing else: the QNX <spawn.h> is replaced by tests/host/qnx-stub/spawn.h,
# and the two ABI size assertions (which check 32-bit pointers) are given the host pointer size. The rest of the file,
# including everything a change adds, is compiled as it is. A warning here is a warning in the QNX build too, but the
# check fails only on errors: one warning (kEvHold) was there before REQ-091.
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
    echo "check_plugin: no C++ compiler (zig/g++/clang++)"; exit 2
  fi
fi
OUT=${TMPDIR:-/tmp}/req091-plugin.$$
trap 'rm -rf "$OUT"' EXIT INT TERM
mkdir -p "$OUT"
cp src/idrive/aa_entry_plugin.cpp src/idrive/nbt_image_abi.hpp "$OUT/"
for h in src/idrive/*.hpp; do cp "$h" "$OUT/"; done
# 64-bit host: Image = 8(ptr) + 24 + 1 -> 40 bytes; PluginAppInfo = 4 + 4 + 4*8 -> 40
sed -i.bak -e 's/sizeof(bmw::Image)==32/sizeof(bmw::Image)==40/' \
           -e 's/(sizeof(PluginAppInfo)==20)/(sizeof(PluginAppInfo)==40)/' "$OUT/nbt_image_abi.hpp" "$OUT/aa_entry_plugin.cpp"
rm -f "$OUT"/*.bak
$CXX -c -std=gnu++0x -Wall -Wextra -D_QNX_SOURCE -Itests/host/qnx-stub -Isrc/android_auto "$OUT/aa_entry_plugin.cpp" -o "$OUT/plugin.o"
echo "HMI plugin syntax: OK"
