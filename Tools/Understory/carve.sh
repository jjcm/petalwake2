#!/usr/bin/env bash
# Run on Sabin. Reuse Tools/Joinery/sculpt.py with this set of transparent concepts.
# Stage the script beside Concepts, or set SCULPT explicitly.
set -euo pipefail
cd "$(dirname "$0")"
T2=${TRELLIS2:-"$HOME/code/TRELLIS.2"}
export CUDA_HOME=${CUDA_HOME:-/usr/local/cuda-13.1}
export PATH="$CUDA_HOME/bin:$PATH" PYTHONPATH="$T2:${PYTHONPATH:-}"
export ATTN_BACKEND=xformers PYTORCH_CUDA_ALLOC_CONF=expandable_segments:True
export HF_HUB_OFFLINE=${HF_HUB_OFFLINE:-1} OMP_NUM_THREADS=${OMP_NUM_THREADS:-8}
ulimit -n 16384
exec "$T2/.venv/bin/python" -u "${SCULPT:-sculpt.py}" --out Scans "$@"
