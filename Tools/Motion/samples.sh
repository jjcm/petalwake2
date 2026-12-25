#!/usr/bin/env bash
set -euo pipefail
c=${1:?input rig}
out=${2:?training rig}
base=${3:?first frame}
count=${4:?count}
procs=${5:-1}
export MOCAP_CREATURE=assets/$c
mkdir -p "runs/$out/dataset"
pids=()
for ((k=0; k<procs; ++k)); do
    start=$((base+k*count/procs))
    stop=$((base+(k+1)*count/procs))
    "$BLENDER" -b -t 4 --factory-startup --python-exit-code 1 -P motion/rehearse.py -- \
        "assets/$c/rigged/rigged.blend" "assets/$c/rigged/rig_info.json" "runs/$out/dataset" \
        "$start" "$((stop-start))" 4376 >"logs/samples-$out-$start.log" 2>&1 &
    pids+=($!)
done
rc=0
for pid in "${pids[@]}"; do wait "$pid" || rc=1; done
echo "Frames in runs/$out/dataset"
find "runs/$out/dataset" -name '*_meta.json' | wc -l
exit "$rc"
