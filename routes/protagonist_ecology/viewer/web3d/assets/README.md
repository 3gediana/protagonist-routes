# web3d viewer assets

这些 GLB 来自 Quaternius，通过 Poly Pizza 发布，许可证为 CC0 / Public Domain。许可证参考：`https://creativecommons.org/publicdomain/zero/1.0/`

## 动物

- `animals/human.glb` — https://poly.pizza/m/DLptRuewTn
- `animals/stag.glb` — https://poly.pizza/m/tQdzbZ1Cmw
- `animals/fox.glb` — https://poly.pizza/m/Bc97C66HKi
- `animals/wolf.glb` — https://poly.pizza/m/P1gU3Qkr9r
- `animals/shiba.glb` — https://poly.pizza/m/y4wdQpg767
- `animals/donkey.glb` — https://poly.pizza/m/qmX6nhnvp7
- `animals/cow.glb` — https://poly.pizza/m/26zM1outCr

## 植被

- `nature/Pine_1.glb` — https://poly.pizza/m/gX8WmgkeEm
- `nature/Pine_3.glb` — https://poly.pizza/m/n0X3N2yUFL
- `nature/CommonTree_2.glb` — https://poly.pizza/m/2paAm1ja4w
- `nature/CommonTree_4.glb` — https://poly.pizza/m/9nvGuZlbpE
- `nature/TwistedTree_1.glb` — https://poly.pizza/m/8qABc2Nslz
- `nature/DeadTree_1.glb` — https://poly.pizza/m/4E3IOActVF
- `nature/Bush_2.glb` — https://poly.pizza/m/5EfsdpXCiD

## 本地处理

只保留静态查看器需要的 rest-pose 网格和材质颜色，移除动画、骨骼与蒙皮数据，并用 gltf-transform 优化文件体积。当前全部资产约 1.7 MB；没有搬入完整资产包。运行时动物模型会被 bake 成每个物种一个 `InstancedMesh`，不会在每帧播放骨骼动画。
