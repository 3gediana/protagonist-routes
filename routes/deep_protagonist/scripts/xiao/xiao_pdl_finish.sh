#!/bin/bash
# Finish the libtorch parallel download: re-fetch part5 in two half-ranges,
# stitch everything, verify exact size.
cd /data/zht/neural_eco/downloads || exit 1
URL='https://download.pytorch.org/libtorch/cu128/libtorch-shared-with-deps-2.11.0%2Bcu128.zip'
rm -f part5.bin part5a.bin part5b.bin
curl -fSL --retry 3 -sS -r 3124763040-3437239342 -o part5a.bin "$URL" &
p1=$!
curl -fSL --retry 3 -sS -r 3437239343-3749715645 -o part5b.bin "$URL" &
p2=$!
wait $p1 $p2
echo "part5 subparts done"
ls -la part5a.bin part5b.bin
cat part5a.bin part5b.bin > part5.bin
rm -f part5a.bin part5b.bin
s5=$(stat -c %s part5.bin)
echo "part5 size: $s5 (want 624952606)"
cat part0.bin part1.bin part2.bin part3.bin part4.bin part5.bin > libtorch.zip
sz=$(stat -c %s libtorch.zip)
echo "final size: $sz (want 3749715646)"
if [ "$sz" = "3749715646" ]; then
  rm -f part*.bin
  echo PDL_OK
else
  echo PDL_SIZE_MISMATCH
fi
