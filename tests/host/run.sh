#!/bin/sh
# Host tests for REQ-091 (A4 cluster_hud, A2 rvc_return, A1 audio_source). Runs on any PC, nothing from the head unit
# is needed.
#   sh tests/host/run.sh      g++/gcc, clang++/clang, or zig c++/zig cc when neither is installed
# The C++98 warning set is the one of scripts/build-qnx.sh (a warning here is a warning in the VM build); the C file is
# built the way the QNX toolchain builds it (gcc 4.4.2, C with GNU extensions).
# Exit 0 = all checks passed. Exit 1 = a check failed. Exit 2 = no C or C++ compiler.
set -e
cd "$(dirname "$0")/../.."
CXX=${CXX:-}
CC=${CC:-}
if test -z "$CXX"; then
  if command -v g++ >/dev/null 2>&1; then CXX=g++
  elif command -v clang++ >/dev/null 2>&1; then CXX=clang++
  elif command -v zig >/dev/null 2>&1; then CXX="zig c++"
  else echo "no C++ compiler (g++/clang++/zig) found"; exit 2; fi
fi
# the C file is built by the matching C compiler; a CXX set by the caller (".../zig c++") gives it without a second one
if test -z "$CC"; then
  case "$CXX" in
    *zig\ c++) CC="${CXX%c++}cc" ;;
    *clang++) CC="${CXX%clang++}clang" ;;
    *g++) CC="${CXX%g++}gcc" ;;
  esac
fi
if test -z "$CC"; then
  if command -v gcc >/dev/null 2>&1; then CC=gcc
  elif command -v clang >/dev/null 2>&1; then CC=clang
  elif command -v zig >/dev/null 2>&1; then CC="zig cc"
  else echo "no C compiler (gcc/clang/zig) found"; exit 2; fi
fi
OUT=${TMPDIR:-/tmp}/req091-test.$$
trap 'rm -rf "$OUT"' EXIT INT TERM
mkdir -p "$OUT"

# A4: the cluster/HUD profile, the text encodings and the 0x210 text packet
if test -f tests/host/a4_cluster_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a4_cluster_test.cpp \
    src/android_auto/knob/cluster_hud.cpp -o "$OUT/a4"
  "$OUT/a4"
fi
# A2: the key-frame ask after the reversing camera
if test -f tests/host/a2_rvc_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a2_rvc_test.cpp -o "$OUT/a2"
  "$OUT/a2"
fi
# A3: the phone's call as the cluster shows it (phone.state, display name, duration, cut)
if test -f tests/host/a3_call_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a3_call_test.cpp -o "$OUT/a3"
  "$OUT/a3"
fi
# A5: autostart (the service's request, the page's boot hold, its delay and cap)
if test -f tests/host/a5_autostart_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a5_autostart_test.cpp -o "$OUT/a5"
  "$OUT/a5"
fi
# B6: the volume popup above the picture (osd.state, flap guard, osd.map rules)
if test -f tests/host/b6_osd_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/b6_osd_test.cpp -o "$OUT/b6"
  "$OUT/b6"
fi
# B7: hold re-entry and the safety net when iDrive leaves the Android Auto page
if test -f tests/host/b7_hold_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/b7_hold_test.cpp -o "$OUT/b7"
  "$OUT/b7"
fi
# A1: which sound source is live (audio_source.c is also compiled into the programs of the head unit)
if test -f tests/host/a1_audio_test.cpp; then
  $CC -std=gnu89 -O2 -Wall -Wextra -Werror -c src/android_auto/audio_source.c -o "$OUT/audio_source.o"
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/a1_audio_test.cpp "$OUT/audio_source.o" -o "$OUT/a1"
  "$OUT/a1"
fi
# B8: the entry name follows the phone kind, and the page package (XML ids, references, text zips incl. Korean)
if test -f tests/host/b8_label_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/b8_label_test.cpp -o "$OUT/b8"
  "$OUT/b8"
fi
if test -f tests/host/check_hmi_resources.py; then
  python3 tests/host/check_hmi_resources.py
fi
# the service writes the phone kind into nbt-aa-state (compiled as the QNX C compiler builds it: C, GNU extensions)
if test -f tests/host/b8_label_test.cpp; then
  $CC -std=gnu89 -O2 -Wall -Wextra -Werror -c src/android_auto/nbt_native_service.c -o "$OUT/native_service.o"
fi
# the HMI plugin file (the car's HMI libraries are not needed to compile it, only to link it)
# B10: the dpi button (cycle, file value, label) and its page part
if test -f tests/host/b10_dpi_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/b10_dpi_test.cpp -o "$OUT/b10"
  "$OUT/b10"
fi
if test -f tests/host/check_dpi_page.py; then
  python3 tests/host/check_dpi_page.py
fi
if test -f tests/host/check_plugin.sh; then
  CXX="$CXX" sh tests/host/check_plugin.sh
fi
# B9: the car microphone's conversion (rate, channels, gain, silence) and the capture file's syntax
if test -f tests/host/b9_mic_test.cpp; then
  $CXX -std=c++98 -O1 -Wall -Wextra -Werror tests/host/b9_mic_test.cpp -o "$OUT/b9"
  "$OUT/b9"
fi
if test -f tests/host/check_capture.sh; then
  CXX="$CXX" sh tests/host/check_capture.sh
fi
