#!/bin/sh
# Builds and runs the host unit tests for the pure C++ feeder core (no ESPHome, no cmake).
set -eu
cd "$(dirname "$0")"
mkdir -p build
CXX="${CXX:-clang++}"
EXTRA=""
# Workaround for a Command Line Tools install whose usr/include/c++/v1 is incomplete and shadows
# the SDK's libc++ headers ("'cstdint' file not found"): use the SDK headers explicitly.
if [ "$(uname)" = "Darwin" ] && ! printf '#include <cstdint>\n' | "$CXX" -std=c++17 -x c++ -fsyntax-only - 2>/dev/null; then
  EXTRA="-nostdinc++ -isystem $(xcrun --show-sdk-path)/usr/include/c++/v1"
fi
# shellcheck disable=SC2086
"$CXX" $EXTRA -std=c++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
  -o build/test_feeder_core test_feeder_core.cpp ../components/feeder/feeder_core.cpp
./build/test_feeder_core
