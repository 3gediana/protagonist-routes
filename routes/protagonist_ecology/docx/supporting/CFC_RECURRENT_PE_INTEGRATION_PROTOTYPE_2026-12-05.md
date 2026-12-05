# PE bottleneck-CfC 循环记忆脑：最小集成原型（2026-12-05）

## 这次做了什么

在 PR #4 的 benchmark/design 之上，本次把胜出的 **bottleneck-CfC** 做成了 PE 里的最小真实集成原型：

- `ProtagonistGenome` 新增可选架构 `BottleneckCfc`，权重仍然是**每个个体一份**，可以交叉、变异、复制和 checkpoint 保存/读取。
- `ProtagonistBrain` 新增 CfC 前向路径：输入先压缩到 64 维 backbone，再产生 4 组 CfC gate，用原生隐藏状态 `h` 记忆上一 tick。
- 现有 uniform/line crossover、固定 sigma mutation、self-adaptive mutation 都会处理 CfC 权重。
- 默认路径完全不变：只有打开配置开关才会使用 CfC。
- 外部记忆系统（DNC/spatial/episodic/social/goal）仍保留在 `ProtagonistBrain` 里，避免这次原型破坏 runtime 的记忆写入、trace 和 survival 逻辑；但 CfC 主干的原生输入不再依赖 DNC read vector。

这还不是“替换所有记忆系统”的完整版本，只是一个可运行、可进化、可验证的最小接入层。

## 开关

TOML 配置：

```toml
[compute]
protagonist_recurrent_cfc_enabled = true
protagonist_recurrent_cfc_hidden_dim = 128
protagonist_recurrent_cfc_backbone_dim = 64
```

不设置时：

```toml
protagonist_recurrent_cfc_enabled = false
```

所以默认 runtime 仍走原来的 dense+DNC 路径。CfC 模式下旧的 dense batched hook 会自动不可用；CfC brain 明确拒绝 `IBatchableBrain` dense slot，避免把空 dense 权重误送进旧 runner。

## 计算结构

每个个体的 CfC 权重：

| 部分 | 形状含义 |
|---|---|
| backbone | `(input_dim + hidden_dim) x backbone_dim` |
| CfC gates | `backbone_dim x (4 x hidden_dim)` |
| action head | `hidden_dim x action_dim` |

隐藏状态更新：

```text
z = silu(W_backbone [x, h] + b_backbone)
[ff1, ff2, ta, tb] = W_gates z + b_gates
ti = sigmoid(ta * dt + tb)
h' = (1 - ti) * tanh(ff1) + ti * tanh(ff2)
```

这里 `h` 是真正留在 brain 内部的循环状态，不是系统塞进输入槽位的外部记忆。

## checkpoint 兼容

- 旧 dense genome 仍按 version 3 写出，行为不变。
- CfC genome 按 version 4 写出，额外记录 architecture/backbone_dim 和 CfC 权重。
- version 1/2/3 的 dense checkpoint 读取路径保留。

## 验证结果

新增 focused binary：

```bash
neural-eco-recurrent-cfc-prototype
```

本 VM 上使用手工最小编译链路验证通过：

```text
validation=ok
dense_params=109637
cfc_params=51792
dense_agent_ticks_per_sec=5565.64
cfc_agent_ticks_per_sec=13483.7
cfc_speedup_vs_dense=2.42266
```

验证覆盖了：

- CfC genome 参数数量
- checkpoint save/load roundtrip
- brain 输入/输出维度
- 前向输出 finite
- reset 后首步输出确定性
- evolution reproduction 后 CfC 架构和权重形状不丢失
- 同尺寸输入下 CPU dense vs CfC smoke throughput

注意：这台 VM 只有 2 核 CPU，上述 CPU 数字只用于相对比较，不代表用户本机 16C/32T。

## T4 GPU batching 证据

PR #4 的 PyTorch harness 这次补上了 bottleneck-CfC 的 Triton kernel 路径。parity：

```text
cfc_backbone max_hidden_abs_diff  = 2.98e-07
cfc_backbone max_action_abs_diff  = 1.49e-07
```

T4、population=512、device-resident 输入：

| 模型 | 实现 | agent·tick/s | us/agent/tick | 参数/个体 |
|---|---:|---:|---:|---:|
| current dense | eager | 179,464 | 5.572 | 355,188 |
| bottleneck-CfC | eager batched | 1,035,029 | 0.966 | 51,405 |
| bottleneck-CfC | Triton fused gates | 1,172,762 | 0.853 | 51,405 |

解释：Triton 版本把 backbone projection 和 CfC gate/state update 合成两个自定义 kernel，比 eager PyTorch 少很多小算子 launch；在 512 个个体时约再快 13%。真正生产级 C++/CUDA runner 仍应沿用这个分工：backbone GEMV、gate/state fused kernel、action GEMV，权重按 cohort 常驻 GPU。

## 当前限制

- 这次只实现 CPU reference runtime path；GPU/Triton 证据在 benchmark harness，不是生产 runtime runner。
- CfC brain 仍携带外部 memory banks，因为这是最小兼容集成；还没有移除或替代 DNC/memory 系统。
- CfC 模式禁用旧 dense batching slot；后续需要单独的 `BatchedCfc` slot/runner。
- 本 VM 没有 `nvcc`，所以无法本地编译新的 `.cu` production kernel；Triton parity/throughput 用来证明算子拆分和 batching 方向可行。
- Linux 全量 CMake build 仍被仓库已有 GCC 11 nested default-argument 问题挡住（如 `ResourceLayer::PlantSpawnWeights plant_weights = {}`），这不是本次改动引入的；本次用最小手工编译链路验证了改动文件和 focused binary。

## 建议下一步

1. 做小规模行为 smoke：确认 CfC agent 在真实 PE 世界里能移动、进食、存活，不只是数学上能跑。
2. 如果行为信号成立，再实现 cohort-resident `BatchedCfcGpu` runner。
3. 之后再决定是否逐步去掉 DNC 输入/输出，而不是在这次原型里一次性替换所有记忆系统。
