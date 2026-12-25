#!/usr/bin/env bash
set -euo pipefail
name=${1:?Pip or Lark or Tilda}
c=${name,,}
export MOCAP_CREATURE=assets/$c
: "${BLENDER:=blender}" "${PY:=.venv/bin/python}"
"$BLENDER" -b -t 5 --factory-startup --python-exit-code 1 -P motion/bind.py -- "$name"
"$BLENDER" -b -t 5 --factory-startup --python-exit-code 1 -P blender/render_ref.py -- "$MOCAP_CREATURE/rigged/rigged.blend" "runs/$c/ref" 64
"$PY" tools/compose_ref.py "runs/$c/ref"
