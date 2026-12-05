#!/bin/bash
# Build deep_protagonist_train on xiao (headless, no raylib/X11, bundled cudart).
set -e
ROOT=/data/zht/neural_eco
DP=$ROOT/deep_protagonist
DL=$ROOT/downloads
CMAKE=$ROOT/tools/cmake-3.31.0-linux-x86_64/bin/cmake

cd "$DP"

if [ ! -d third_party/libtorch ]; then
  mkdir -p third_party
  echo "[build] unpacking libtorch.zip ..."
  unzip -q -o "$DL/libtorch.zip" -d third_party
  echo "[build] libtorch unpacked"
else
  echo "[build] libtorch already present"
fi
[ -f third_party/libtorch/share/cmake/Torch/TorchConfig.cmake ] || { echo "[build] FATAL: TorchConfig missing" >&2; exit 1; }

mkdir -p "$DL/deps"
[ -d "$DL/deps/tomlplusplus-3.4.0" ] || tar -xzf "$DL/tomlpp.tgz" -C "$DL/deps"
[ -d "$DL/deps/spdlog-1.14.1" ] || tar -xzf "$DL/spdlog.tgz" -C "$DL/deps"
echo "[build] deps ready"

echo "[build] configuring ..."
"$CMAKE" -S . -B build_xiao \
  -DCMAKE_BUILD_TYPE=Release \
  -DDP_BUILD_VIEWER=OFF \
  -DDP_USE_BUNDLED_CUDART=ON \
  -DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS="$DL/deps/tomlplusplus-3.4.0" \
  -DFETCHCONTENT_SOURCE_DIR_SPDLOG="$DL/deps/spdlog-1.14.1"

echo "[build] compiling (-j32) ..."
"$CMAKE" --build build_xiao --target deep_protagonist_train -j 32

echo "[build] DONE"
ls -la build_xiao/bin/ 2>/dev/null
