# PE 原生循环记忆脑与 GPU 批处理原型 benchmark

日期：2026-12-05
范围：`routes/protagonist_ecology`；这只是 opt-in 原型，不改变现有生产 runtime。

## 一句话结论

**最值得先做行为验证的不是完整 CTM，而是“瓶颈版 CfC”：输入 128、循环状态 128、backbone 宽度 64。** 它每个体约 5.1 万参数，在 T4 上、512 个体时达到约 **103 万 agent·tick/s**，接近最简单 CTRNN 的 166 万，但保留了 CfC 的连续时间门控；完整 CTM 代理模型只有约 25 万 agent·tick/s，而且实现和基因组都更复杂。

> 这只是吞吐 benchmark，不证明行为一定更好。下一步必须把 MLP、CTRNN、瓶颈 CfC 放进同一个 PE 任务里比较适应度/生存表现。

## 1. 为什么做这个原型

当前 `ProtagonistBrain` 的主体是：

1. dense feed-forward trunk；
2. leaky `MotorCore`；
3. DNC、spatial/episodic/social/goal 等外部记忆系统；
4. 记忆读写由系统逻辑控制。

这符合用户指出的问题：生物不是天然通过网络循环状态“长记性”，而是靠外部系统把记忆槽位塞回输入。这个原型测试的是另一条路：**把循环状态 `h` 直接留在网络里，并让每个体进化自己的循环权重。**

## 2. benchmark 文件与公平性

原型文件：

- `routes/protagonist_ecology/benchmarks/cfc_recurrent_benchmark.py`

原始结果：

- `routes/protagonist_ecology/benchmarks/results/cfc_recurrent_t4_device.csv`
- `routes/protagonist_ecology/benchmarks/results/cfc_recurrent_t4_interactive.csv`
- `routes/protagonist_ecology/benchmarks/results/cfc_recurrent_t4_largepop.csv`
- `routes/protagonist_ecology/benchmarks/results/cfc_recurrent_cpu2_device.csv`

关键公平性设置：

- 每个体都有独立权重，shape 大体是 `[population, input_dim, output_dim]`，不是一批个体共享一份训练权重。
- 使用 agent-major 连续布局，思路和现有 `BatchedDenseGpu` 的逐个体权重上传一致。
- `current_dense` 只算 dense 数学，不包含 CPU 侧 DNC/memory bank 工作，所以它是现有系统的**下界成本**，真实生产路径只会更慢。
- CPU 数字来自这台 VM 的 **2 核 CPU**，不代表用户的 16C/32T 机器；它主要用于和同一台机器上的 T4 对比。

环境：Tesla T4，driver 580.196.07，PyTorch 2.9.1+cu128。

## 3. 测试的模型

### 3.1 `current_dense`

近似当前 PE dense brain：

- input 320 = 约 128 sensory + 192 DNC read；
- hidden 512；
- action 13；
- DNC interface 359；
- 每个体约 355k 参数。

### 3.2 CTRNN

最简单的原生循环对照：

\[
z=\tanh(W[x;h]+b),\qquad \alpha=\operatorname{clamp}(dt/\tau,0,1),\qquad h' = h+\alpha(z-h)
\]

其中 \(\tau\) 是每个神经单元可进化的时间常数，\(\alpha\) 会随 world `dt` 改变。它可长短期记忆，但没有 CfC 的双候选时间插值结构。

### 3.3 CfC-lite

参考 CfC 的核心形式，但去掉 backbone：

\[
g=W[x;h]+b
\]

\[
f_1=\tanh(g_1),\quad f_2=\tanh(g_2),\quad t=\sigma(g_a\,dt+g_b)
\]

\[
h'=f_1(1-t)+t f_2
\]

\(t\) 可以理解成“这一步更像记住旧状态，还是更像接受新状态”的可学习连续时间门。

### 3.4 瓶颈版 CfC（推荐候选）

更接近官方 CfC：先让 `[input,h]` 经过一个小 backbone，再接四组门控投影。

本 benchmark 使用：

- input 128；
- hidden/state 128；
- backbone 64；
- action 13；
- 每个体约 51k 参数。

它的关键点是：**循环状态仍是 128 维，但大部分矩阵乘法被压缩到 64 维 bottleneck 后面，所以比 CfC-lite-H128 便宜很多。**

### 3.5 CTM proxy

按 DP 中 faithful CTM 的形状做成本代理：D=256、M=8、P=8、K=32，包含：

- activation trace / z trace；
- 每个神经元自己的 temporal filter；
- 固定随机 synchronization pairs；
- 每个体独立权重。

它不是 PE 的最终实现，只是用来回答：“如果按 faithful CTM 做，多个体进化场景大概多贵？”

## 4. 核心结果

### 4.1 T4 device-resident，population = 512

device-resident 表示输入、权重、循环状态都已经在 GPU 上；它测的是脑计算本身的上限。

| 模型 | 参数/个体 | 持久状态 floats/个体 | T4 agent·tick/s | 2 核 CPU agent·tick/s | T4/CPU |
|---|---:|---:|---:|---:|---:|
| `current_dense` | 355k | 525 | 180k | 14.0k | 12.9× |
| `ctrnn_h128` | 34.7k | 141 | 1.661M | 153k | 10.8× |
| `cfc_backbone_h128` | 51.4k | 141 | **1.032M** | 86.3k | 12.0× |
| `cfc_lite_h128` eager | 133k | 141 | 475k | 39.8k | 11.9× |
| `cfc_lite_h128` Triton | 133k | 269 allocated / 141 logical | 482k | — | — |
| `ctm_proxy_d256` | 189k | 4365 | 252k | 18.9k | 13.4× |

解释成大白话：

- 现在的 dense+大 interface 头其实很重。
- 只要循环脑别做得太大，**原生循环记忆不一定更慢，甚至可能比当前 dense 设计快很多**。
- 瓶颈版 CfC 是目前最好的成本/能力折中。
- CTM 不只是慢一些，还带了 4365 个持久状态 floats/个体；checkpoint、迁徙、复制、显存都会更麻烦。

### 4.2 population scaling

T4 device-resident：

| 模型 | N=32 | N=512 | N=2048 |
|---|---:|---:|---:|
| `current_dense` | 135k | 180k | 179k |
| `ctrnn_h128` | 185k | 1.661M | 1.799M |
| `cfc_backbone_h128` | 106k | 1.032M | 1.126M |
| `cfc_lite_h128` Triton | 165k | 482k | 490k |
| `ctm_proxy_d256` | 74k | 252k | 254k |

规律很清楚：population 小的时候 kernel launch/调度开销明显；population 到几百后吞吐饱和。饱和后主要瓶颈不是 FLOPs，而是**逐个体权重带来的显存读取流量**。

### 4.3 为什么 GPU 不能无限快

普通 RL batch 常常是一批环境共享同一份权重；PE 进化场景是每个体一份不同权重。GPU 每算一步，都要读很多不同的 weight matrix。

实测饱和时，多个模型的有效权重读取流量大约达到 **230–260 GB/s**，已经接近 T4 的显存带宽量级。因此：

- 继续堆 hidden size 会很快变贵；
- 单纯“再融合几个 elementwise kernel”不能让大 population 无限加速；
- 减小参数量、减少 interface 头、使用 bottleneck 结构，比微调 kernel 更重要。

### 4.4 Triton fused kernel 结果

原型里实现了一个 CfC-lite fused Triton kernel：

- 不在 PyTorch 里先 `cat(input,h)`；
- kernel 内分别读取 input 和 recurrent state；
- 一次 kernel 算完 `ff1/ff2/ta/tb`、时间插值和新 `h`；
- 用 ping-pong state buffer 避免读写竞争。

正确性检查：

```text
8 steps
max hidden abs diff  = 3.41e-07
max action abs diff  = 1.19e-07
```

性能结论：

- population 小（32/64）时，Triton 比 eager 快约 1.3×，因为少了拼接和多个小 kernel；
- population 大（512+）时，Triton 和 eager 几乎一样，因为已经被显存带宽卡住。

所以 operator fusion 有用，但不是最大头；**最大头是逐个体权重流量。**

### 4.5 模拟交互模式

`interactive` 模式每 tick 上传 input 并同步下载 action，更接近“CPU 世界每步等 GPU 结果”的最坏情况。population = 512：

| 模型 | device-resident | interactive | 保留比例 |
|---|---:|---:|---:|
| `current_dense` | 180k | 163k | 90% |
| `ctrnn_h128` | 1.661M | 1.105M | 67% |
| `cfc_backbone_h128` | 1.032M | **779k** | 75% |
| `cfc_lite_h128` eager | 475k | 414k | 87% |

瓶颈版 CfC 即使用最保守的每 tick 同步方式，仍有约 78 万 agent·tick/s。真正集成时还可以用 pinned memory、双缓冲和 stream 降低这部分损耗。

## 5. 推荐架构

第一优先候选：**`cfc_backbone_h128`**

```text
input 128 + recurrent h 128
        ↓
backbone: 256 → 64, SiLU
        ↓
CfC gates: 64 → 4×128
        ↓
new recurrent h 128
        ↓
action head: 128 → 13
```

推荐原因：

1. **原生记忆**：`h` 是网络自己的循环状态，不依赖外部记忆槽位喂回输入。
2. **参数量小**：约 51k/个体，只有当前 dense 参考模型的约 1/7。
3. **吞吐足够**：T4、512 个体约 103 万 agent·tick/s。
4. **适合进化**：仍是普通 dense 矩阵数组，可以继续用现有 gaussian mutation、line crossover、self-adaptive sigma 思路。
5. **适合 GPU batching**：所有个体同 shape，可按 agent-major layout 组成 batched GEMV/custom kernel。

同时保留两个对照：

- `ctrnn_h128`：最便宜、最简单的原生循环 baseline；如果它和 CfC 行为差不多，就没必要付 CfC 额外成本。
- `mlp_h128`：无长期原生记忆对照，用来证明循环状态到底有没有行为价值。

## 6. 为什么不先上完整 CTM

CTM 的优势是更细：每个神经元有自己的 temporal filter，还能通过 synchronization 读取多步历史。问题是：

1. 每个体参数约 189k，比瓶颈 CfC 多约 3.7×；
2. 每个体持久状态约 4365 floats，比瓶颈 CfC 多约 31×；
3. trace ring buffer、per-neuron NLM、sync pair 都增加实现复杂度；
4. 很多操作是很小的 batched GEMV，GPU kernel 设计比普通 dense/CfC 更麻烦；
5. 在 PE 这种无梯度进化场景，还没有证据证明这些细粒度时间滤波器能转化为适应度优势。

所以推荐顺序是：**先 CTRNN/瓶颈 CfC 行为对照；确实不够，再裁剪 CTM，而不是直接 faithful CTM。**

## 7. C++/CUDA 集成结构建议

不要第一步就大改 runtime。建议分四步。

### Phase 1：CPU reference prototype

新增文件，不改现有 `ProtagonistBrain` 默认行为：

- `brain/RecurrentCfCBrain.h/.cpp`；
- 可选 `brain/RecurrentCfCGenome.h/.cpp`；
- 单元测试：固定输入跑若干步，检查输出确定、状态会跨 step 保留。

基因组数组建议：

```text
w_backbone [(input_dim + hidden_dim) * backbone_dim]
b_backbone [backbone_dim]
w_gate     [backbone_dim * 4 * hidden_dim]
b_gate     [4 * hidden_dim]
w_action   [hidden_dim * action_dim]
b_action   [action_dim]
```

runtime state 不进基因组：

```text
h [hidden_dim]
y [action_dim]
```

### Phase 2：evolution 接入

现有 `ProtagonistEvolution` 的 mutation/crossover 已经是对 dense float 数组操作，因此新 genome 可以复用同样模式：

- 每个数组独立 gaussian mutation；
- self-adaptive sigma 继续沿用；
- crossover 可按数组 line crossover；
- serialization 需要新 genome version，不能破坏旧 checkpoint。

### Phase 3：GPU cohort runner

新增而不是替换现有 runner，例如：

```text
brain/RecurrentCfCGpu.{h,cpp,cu}
runtime/RecurrentCfCBatchedRunner.{h,cpp}
```

关键原则：

1. **weights 只在 cohort 变化时上传一次**；
2. **`h/y` 常驻 GPU**，不要每 tick 在 CPU/GPU 之间来回搬；
3. 每个 substep 只上传 observation batch、下载 action batch；
4. input/action 使用 pinned memory ring buffer；
5. CPU 仍负责世界、事件、外部记忆、进化、checkpoint；GPU 只负责候选脑的 forward。

CUDA kernel 初版不需要一步到位做到极致，可以先做三个 kernel：

1. backbone GEMV：`[x,h] -> backbone`；
2. fused CfC gate/state kernel：`backbone -> 4H -> new h`；
3. action kernel：`h -> action`。

kernel 里要避免显式 `cat(input,h)`：读取输入时按 index 判断从 input 或 h 读即可。Triton 原型已经验证这个写法可行。

### Phase 4：行为验证

吞吐达标不代表进化有用。必须跑同任务对照：

1. `mlp_h128`；
2. `ctrnn_h128`；
3. `cfc_backbone_h128`；
4. 可选 `cfc_lite_h128`。

观察指标至少包括： survival time、fitness、food/energy 效率、危险规避、checkpoint 成本、每代 wall-clock。只有瓶颈 CfC 在行为上明显超过 CTRNN，才值得把它作为默认路线。

## 8. 复现命令

CUDA PyTorch 环境只是 benchmark 依赖，不是生产 runtime 依赖：

```bash
python3 -m venv ~/venvs/pe-cfc-cu128
~/venvs/pe-cfc-cu128/bin/pip install torch==2.9.1 --index-url https://download.pytorch.org/whl/cu128
~/venvs/pe-cfc-cu128/bin/pip install numpy
```

Triton parity check：

```bash
~/venvs/pe-cfc-cu128/bin/python routes/protagonist_ecology/benchmarks/cfc_recurrent_benchmark.py \
  --device cuda --verify-triton
```

T4 device-resident benchmark：

```bash
~/venvs/pe-cfc-cu128/bin/python routes/protagonist_ecology/benchmarks/cfc_recurrent_benchmark.py \
  --device cuda --mode device --impl both \
  --variants current_dense mlp_h128 ctrnn_h128 cfc_lite_h64 cfc_lite_h128 cfc_lite_h256 cfc_backbone_h128 ctm_proxy_d256 \
  --populations 32 64 128 256 512 --ticks 200 --warmup 20
```

CPU 对照：

```bash
~/venvs/pe-cfc-cu128/bin/python routes/protagonist_ecology/benchmarks/cfc_recurrent_benchmark.py \
  --device cpu --mode device --impl eager --cpu-threads 2 \
  --variants current_dense mlp_h128 ctrnn_h128 cfc_lite_h64 cfc_lite_h128 cfc_lite_h256 cfc_backbone_h128 ctm_proxy_d256 \
  --populations 32 64 128 256 512 --ticks 50 --warmup 5
```

## 9. 限制

- benchmark 输入是随机向量，不是真实 PE observation 编码管线。
- 没有测真实世界事件、DNC、perception、evolution/checkpoint 的端到端成本。
- 没有测行为/适应度，所以不能声称“CfC 一定更会生存”。
- CPU 只有 2 核；用户本机 CPU 数字会更高，但 GPU/CPU 的架构结论仍成立。
- `interactive` 是阻塞下载 action 的保守模式；真实集成可用 pinned memory + 双缓冲优化。
- fp32 是默认选择。fp16/bf16 能减半权重流量，但进化 mutation 的小扰动可能被低精度吞掉，必须先单独验证。
