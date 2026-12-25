#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root=Saved/Review/Cloth
"${PYTHON:-$root/.venv/bin/python}" Tools/Cloth/convert.py --test-only
clang++ -O3 -std=c++20 -Wall -Wextra -Werror -ffp-contract=fast -ISource/Petalwake \
    Tools/Cloth/accuracy.cpp Source/Petalwake/NeDO/LearnedStep.cpp \
    -framework Accelerate -o "$root/accuracy"
for swatch in silk felt pleats; do
    "$root/accuracy" "$root/$swatch.bin"
done
