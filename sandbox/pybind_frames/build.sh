#!/bin/sh
# Збирає модуль frames у build/py і запускає тести. Потрібне середовище ~/venv-pitracker (pybind11, numpy)
set -e
cd "$(dirname "$0")"
PY="$HOME/venv-pitracker/bin/python"
OUT=../../build/py
SUFFIX=$("$PY" -c "import sysconfig; print(sysconfig.get_config_var('EXT_SUFFIX'))")
# На macOS символи Python з'являться лише під час import, тому лінкер не має їх шукати
[ "$(uname)" = Darwin ] && LINK="-undefined dynamic_lookup" || LINK=""

mkdir -p "$OUT"
c++ -std=c++20 -O2 -g -Wall -Wextra -fPIC -fvisibility=hidden -shared $LINK \
    $("$PY" -m pybind11 --includes) to_numpy.cpp bindings.cpp -o "$OUT/frames$SUFFIX"
"$PY" test_frames.py
