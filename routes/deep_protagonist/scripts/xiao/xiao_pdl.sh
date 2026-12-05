#!/bin/bash
# Parallel 6-way range download of libtorch, then stitch.
cd /data/zht/neural_eco/downloads || exit 1
URL='https://download.pytorch.org/libtorch/cu128/libtorch-shared-with-deps-2.11.0%2Bcu128.zip'
rm -f libtorch.zip part*.bin
for i in 0 1 2 3 4 5; do
  start=$((i * 624952608))
  end=$(( (i+1) * 624952608 - 1 ))
  if [ $i -eq 5 ]; then end=3749715645; fi
  curl -fSL --retry 3 -sS -r ${start}-${end} -o part${i}.bin "$URL" &
done
wait
echo "parts done"
ls -la part*.bin
cat part0.bin part1.bin part2.bin part3.bin part4.bin part5.bin > libtorch.zip
sz=$(stat -c %s libtorch.zip)
echo "final size: $sz"
if [ "$sz" = "3749715646" ]; then
  rm -f part*.bin
  echo PDL_OK
else
  echo PDL_SIZE_MISMATCH
fi
