#!/bin/bash
# Smoke test: load Windows-trained d8_ss_tp_w05.pt on Linux, run a few steps,
# verify metrics output. Must run from the project root (config path is
# relative: configs/default.toml).
set -e
ROOT=/data/zht/neural_eco
DP=$ROOT/deep_protagonist
cd "$DP"
mkdir -p metrics logs checkpoints

export LD_LIBRARY_PATH="$DP/third_party/libtorch/lib:${LD_LIBRARY_PATH}"
export CUDA_VISIBLE_DEVICES=0

echo "[smoke] ldd check (missing libs):"
ldd build_xiao/bin/deep_protagonist_train 2>/dev/null | grep -i 'not found' | head -10 || echo "  (none missing)"

echo "[smoke] starting: ppo --no-update --load checkpoints/d8_ss_tp_w05.pt"
timeout 300 ./build_xiao/bin/deep_protagonist_train \
  --policy ppo \
  --no-update \
  --load checkpoints/d8_ss_tp_w05.pt \
  --steps 2000 \
  --episodes 2 \
  --n-envs 2 \
  --seed 42 \
  --metrics metrics/xiao_smoke.jsonl \
  > logs/xiao_smoke.log 2>&1
rc=$?
echo "[smoke] exit code: $rc"
echo "[smoke] ---- log tail ----"
tail -30 logs/xiao_smoke.log
echo "[smoke] ---- metrics head ----"
head -3 metrics/xiao_smoke.jsonl 2>/dev/null || echo "NO METRICS FILE"
echo "[smoke] metrics lines: $(wc -l < metrics/xiao_smoke.jsonl 2>/dev/null || echo 0)"
