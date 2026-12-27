#!/bin/sh
# Emulator-Tests: sh tests/test.sh [Zahl der Spiele]
# (wie build.sh, dazu die Python-Pakete unicorn und pillow)
set -eu
cd "$(dirname "$0")/.."
CDEFS=-dTEST sh build.sh
mkdir -p out/test; cp out/wuehl.com out/wuehl.map out/test/
sh build.sh                             # wieder das richtige Programm
python3 tests/run_tests.py out/test/wuehl.com out/test/wuehl.map out/test "$@"
