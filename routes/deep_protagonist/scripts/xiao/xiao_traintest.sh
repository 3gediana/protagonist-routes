#!/bin/bash
# Real training validation: short PPO run WITH gradient updates on GPU,
# resumed from the Windows-trained checkpoint. Verifies the full training
# loop (forward+backward+optimizer+checkpoint saving) works on xiao.
set -e
ROOT=/data/zht/neural_eco
DP=$ROOT/deep_protagonist
cd "$DP"
mkdir -p metrics logs checkpoints

export LD_LIBRARY_PATH="$DP/third_party/libtorch/lib:${LD_LIBRARY_PATH}"
export CUDA_VISIBLE_DEVICES=0

echo "[traintest] starting: ppo WITH updates, 20000 steps, n_envs=4"
timeout 900 ./build_xiao/bin/deep_protagonist_train \
  --policy ppo \
  --load checkpoints/d8_ss_tp_w05.pt \
  --steps 20000 \
  --n-envs 4 \
  --seed 42 \
  --save-path checkpoints/xiao_traintest.pt \
  --save-every 20000 \
  --metrics metrics/xiao_traintest.jsonl \
  > logs/xiao_traintest.log 2>&1
rc=$?
echo "[traintest] exit code: $rc"
echo "[traintest] ---- log tail ----"
tail -40 logs/xiao_traintest.log
echo "[traintest] ---- artifacts ----"
ls -la checkpoints/xiao_traintest.pt* 2>/dev/null
echo "[traintest] metrics lines: $(wc -l < metrics/xiao_traintest.jsonl 2>/dev/null || echo 0)"
