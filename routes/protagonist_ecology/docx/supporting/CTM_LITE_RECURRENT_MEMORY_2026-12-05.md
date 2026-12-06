# CTM-lite recurrent memory 首轮研究记录（2026-12-05）

## 结论先行

CTM-lite 已经完成“能训练”的工程闭环，但首轮证据**不支持它已经优于 dense 控制组**。因此当前结论不是“记忆涌现成功”，而是：

1. CTM-lite 可以序列化、进化、reset，并进入真实 protagonist ecology 训练。
2. CTM-lite 参数量约 `24k`，明显小于 dense64 `46k`、dense96 `69k`、dense512 `367k`。
3. 在 3 代短训 smoke 中，CTM 变体没有超过 dense64/dense512 的 raw fitness；`ctm_t1_trace8` 在 CTM 内部相对均衡，但优势很小且噪声大。
4. 所有配置都几乎没有 worksite completion 和 craft success，说明当前主要瓶颈仍在世界任务、奖励/成本结构和动作执行，而不是单纯“脑子不够大”。
5. 合成记忆探针显示 recurrent state 确实能保留过去信息，而 feedforward 不能；但 `internal_ticks=1` 的记忆保持反而优于 `3/5`，提示当前 micro-tick 积分方式可能过度混合/衰减信息。
6. 下一步最值得做的是：建立真正需要延迟记忆的生态任务/评估，再用 `ctm_t1_trace8` 与参数相近 dense 控制组长训比较；同时处理 throw/action spam 与 worksite/craft 奖励可达性。

## 代码与实验版本

- 分支：`devin/1796482847-ctm-lite-recurrent-memory`
- 最终记录 commit：`ce9a314`（`pe: share fixtures across CTM memory probes`）
- PR：https://github.com/3gediana/protagonist-routes/pull/11 （按要求未 merge）
- 基础分支：`devin/training-foundation-20261205`
- 新增机制：`ProtagonistBrainArchitecture::CtmLite`
  - input projection
  - recurrent hidden state
  - configurable internal micro-ticks
  - short activation trace
  - fixed-pair synchronization features
- 新增实验脚本：`scripts/ctm_memory_capacity.py`
- 示例配置：
  - `configs/protagonist_ecology_train_ctm_lite_smoke.toml`
  - `configs/protagonist_ecology_train_ctm_lite_30gen.toml`
  - `configs/protagonist_ecology_train_dense_control_ctmsmoke.toml`
  - `configs/protagonist_ecology_train_dense96_control_smoke.toml`
  - `configs/protagonist_ecology_train_ctm_lite_t1_trace8_smoke.toml`

## 构建与验证

构建命令：

```bash
/home/ubuntu/venvs/pe-training/bin/cmake -S . -B build_linux -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DNEURAL_ECO_BUILD_VIZ=OFF \
  -DNEURAL_ECO_ENABLE_PROTAGONIST_CUDA=OFF
ninja -C build_linux neural-eco-ctm-lite-prototype neural-eco-protagonist test_core
```

验证结果：

- `neural-eco-ctm-lite-prototype`：`validation=ok`
- CTM 参数量：`24016`
- CPU reference 原型吞吐：约 `13.7k agent·tick/s`
- persistent state：约 `480 floats/agent`（h96,ticks3,trace4）
- targeted tests：`18/18` 通过
- CfC prototype 回归仍可运行：`validation=ok`

## 训练命令与运行目录

代表性训练命令：

```bash
./build_linux/bin/neural-eco-protagonist --config configs/protagonist_ecology_train_ctm_lite_smoke.toml
./build_linux/bin/neural-eco-protagonist --config configs/protagonist_ecology_train_dense_control_ctmsmoke.toml
./build_linux/bin/neural-eco-protagonist --config configs/protagonist_ecology_train_ctm_lite_30gen.toml
./build_linux/bin/neural-eco-protagonist --config configs/protagonist_ecology_train_dense_control_30gen.toml
```

代表性运行目录：

- CTM smoke seed91：`data/runs/protagonist_ctm_lite/20261205-150848`
- dense512 smoke seed91：`data/runs/protagonist_dense_control_ctmsmoke/20261205-151036`
- CTM capped long run：`data/runs/protagonist_ctm_lite_30gen_capped/20261205-151313`
- dense512 capped long run：`data/runs/protagonist_dense_control_30gen_capped/20261205-151313`
- seed/ablation 批量运行：`data/runs/protagonist_seedctl_*`、`data/runs/protagonist_ablate_*`

注意：长训在 generation 16 后主动停止，因为两侧已经同代可比，继续跑只会放大 population/world cost；这不是训练崩溃。

## 3 代行为 smoke 汇总

每个条目是多个 seed 的末代平均。`avg/best` 是 fitness；`surv` 是存活 protagonists；`dep/chop/hunt/throw/coop` 是行为计数；所有组的 worksite completion 都是 0。

| 配置 | n | avg fitness | best | surv | deposits | chop | hunt | throw | coop |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| dense64 | 4 | 1512.08 | 2558.92 | 14.25 | 1.00 | 5.25 | 8.25 | 413.25 | 252.85 |
| dense96 | 4 | 1257.70 | 2173.17 | 14.25 | 1.00 | 8.75 | 6.00 | 274.75 | 219.15 |
| dense512 | 4 | 1450.37 | 2354.63 | 14.75 | 4.00 | 9.50 | 6.50 | 337.50 | 260.65 |
| ctm_h96_t3 | 4 | 1225.09 | 1816.84 | 15.00 | 2.25 | 7.00 | 4.75 | 337.75 | 199.03 |
| ctm_t1 | 4 | 1159.70 | 2008.57 | 14.75 | 0.50 | 6.25 | 4.50 | 352.50 | 253.75 |
| ctm_t1_trace8 | 4 | 1259.85 | 1837.58 | 15.25 | 0.75 | 9.25 | 5.25 | 158.50 | 202.03 |
| ctm_trace8 | 4 | 1247.01 | 2063.92 | 15.00 | 0.75 | 5.50 | 5.00 | 253.25 | 174.40 |
| ctm_t5 | 2 | 1166.54 | 1799.45 | 15.50 | 1.00 | 7.50 | 3.50 | 138.50 | 180.15 |
| ctm_h128 | 2 | 1102.55 | 1963.46 | 15.50 | 2.50 | 6.00 | 4.00 | 303.50 | 316.40 |

解释：

- dense64 的 raw fitness 最高，但它仍有 `46k` 参数，并且 smoke 只有 3 代，不能据此宣布 dense 最终更强。
- CTM 组存活数不差，`ctm_t1_trace8` 存活最高（15.25），但 deposits/craft/worksite 没有形成可信优势。
- `ctm_t1_trace8` 的 throw spam 较低且 chop 较高，是 CTM 内部最值得继续看的变体。
- 由于行为计数方差很大，2 seed 的 `ctm_t5` / `ctm_h128` 只能当弱证据。

## 17 代 capped 长训观察

前 17 代平均 generation time：

- CTM：`18.71s/generation`
- dense512：`22.34s/generation`

在共同停止的 generation 16：

- CTM：generation `23.97s`，brain `0.31s`（约 `1.3%`），world non-brain `17.8s`（约 `74.3%`）
- dense512：generation `30.71s`，brain `8.63s`（约 `28.1%`），world non-brain `15.64s`（约 `50.9%`）

换算 protagonist-only end-to-end 吞吐（64 agents × 1000 ticks / generation time）：

- CTM 约 `2670 protagonist·tick/s`
- dense512 约 `2084 protagonist·tick/s`

这说明 CTM 的 brain cost 明显更低，但总训练吞吐仍被 world/CPU 主导。GPU 空闲不是主要问题；没有生产级 CUDA CTM runner 也不是当前最大瓶颈。

## 记忆容量合成探针

脚本：`scripts/ctm_memory_capacity.py`。方法是构造随机输入序列，把第 0 维作为二值 cue，再用线性 readout 测试当前 feature 能重建多久之前的 cue。数值是 delay 0/1/2/4/8 的 \(R^2\)。

| 配置 | delay0 | delay1 | delay2 | delay4 | delay8 |
|---|---:|---:|---:|---:|---:|
| ctm_h96_t1 | 0.980 | 0.927 | 0.787 | 0.455 | 0.020 |
| ctm_h96_t3 | 0.986 | 0.770 | 0.357 | 0.099 | -0.000 |
| ctm_h96_t5 | 0.983 | 0.718 | 0.326 | 0.098 | -0.004 |
| ctm_h96_trace8 | 0.986 | 0.770 | 0.357 | 0.100 | -0.000 |
| ctm_h128_t3 | 0.992 | 0.808 | 0.345 | 0.060 | -0.001 |
| feedforward_h96 | 0.994 | -0.002 | -0.001 | -0.002 | -0.001 |

解释：

- feedforward 对 delay1 已经完全失败，证明这个探针确实能区分“有没有状态记忆”。
- CTM recurrent state 能保留短期信息，但默认 `ticks=3` 的信息衰减比 `ticks=1` 快。
- `trace8` 在该探针中几乎没有额外收益，可能因为 readout 已能直接从 hidden state 读取短期信息，sync trace 不是当前瓶颈。
- 这只是合成探针，不等于生态行为提升；它只说明“机制有记忆能力”，不说明“生态任务用上了记忆”。

## 当前瓶颈判断

1. **world/CPU 是主要训练瓶颈**：CTM 长训 brain 只占约 `1.3%`，world non-brain 约 `74.3%`。
2. **动作垃圾/spam 严重**：throw hit 计数很高但没有对应建设结果，说明动作成本、目标选择或奖励 shaping 可能让 noisy action 被过度计入。
3. **worksite/craft 几乎没有成功**：所有架构 worksite completion 都是 0，craft 几乎也是 0；因此不能用这些指标证明任何架构优势。
4. **GPU 不是短期主矛盾**：T4 可用于 torch probe，但 C++ runner 当前 CPU 执行；即使 GPU 化 brain，世界 CPU 仍限制总吞吐。
5. **生态任务可能不强依赖记忆**：如果任务本身没有延迟后果/隐藏状态，recurrent memory 的优势不会显现。

## 下一步建议

按优先级：

1. 做一个最小“记忆必要”生态评估：例如资源/危险信号出现后延迟生效，或 worksite 需要记住先前采集/位置；否则 dense 与 recurrent 的比较不公平。
2. 用 `ctm_t1_trace8` 做下一轮 CTM 候选；它在 smoke 中存活/chop/throw 的综合表现最干净，合成记忆也支持少用 micro-tick。
3. 参数更公平的 dense 控制：dense64 `46k` 仍约为 CTM `24k` 两倍，应增加 dense32/40 或减小 DNC 接口成本。
4. 修正行为指标：分离 protagonist reproduction 与全物种 births/deaths；区分 action attempts、hits、meaningful success；记录 worksite failure reason。
5. 在改 brain 前先处理 throw spam / action cost / worksite 可达性，否则行为信号会被环境噪声淹没。
6. 暂缓生产 CUDA CTM runner；等出现“记忆必要任务中 CTM 胜出”的行为证据后再投入 GPU kernel。

## 后续 15 代 `ctm_t1_trace8` 单次 run

在首轮收尾后，又利用空闲算力完成了一个 seed95、15 代、capped 的 `ctm_t1_trace8` followup：

- run dir：`data/runs/protagonist_ctm_t1trace8_followup/20261205-152710`
- 平均 generation time：`18.82s`
- brain share：约 `1.9%`
- world non-brain share：约 `74.5%`
- 末代 avg/best fitness：`3089.81 / 4313.54`
- last5 avg fitness mean：`3695.18`
- 全程 best fitness max：`7252.24`
- last5 行为合计：deposits `7`、chop `38`、hunt `89`、throw hits `4605`、co-presence `3000.3s`
- craft success：`0`
- worksite completion：`0`
- 末期存活 protagonists：gen13/14 为 `0`

这个结果不能解读为“行为变好了”。fitness 上升同时末期存活归零、throw hit 很高、craft/worksite 仍为 0，更像 reward/动作计数被噪声或非目标行为推高。它进一步支持本文结论：下一轮必须先修行为任务和指标可信度，再判断脑结构优劣。

## GPU 架构扫参与 seed96/h256 追加证据

GPU random-feature memory scan（约 944 条 trial 记录）显示：

- delay8 平均 \(R^2\)：`ticks0=-0.002`、`ticks1=0.117`、`ticks2=0.073`、`ticks3=0.050`、`ticks5=0.051`、`ticks8=0.054`
- 较优组合倾向：`hidden256 + internal_ticks1 + recurrent_scale1.0`
- 最好 delay8 \(R^2\) 约 `0.593`
- 扩大到约 55k annotated trials（149 个 input seed）后趋势更清楚：delay8 平均 \(R^2\) 随宽度增加而提高；h256 下 `ticks1=0.209`、`ticks2=0.102`、`ticks3=0.079`、`ticks5=0.076`、`ticks8=0.076`，feedforward 约 `-0.003`。h256/ticks1 对 `recurrent_scale` 很敏感：`0.3→0.013`、`0.7→0.107`、`1.0→0.417`、`1.4→0.291`；trace length 2/4/8/16 的 delay8 都约 `0.20–0.21`，说明长 trace 不是记忆瓶颈。GPU forward 吞吐从 ticks1 约 `2.66M` 降到 ticks8 约 `0.64M agent·tick/s`（并发扫描环境下的相对值）。
- 这只是合成记忆先验，不是生态行为证据

同 seed96 的 15 代 direct comparison：

| 配置 | last5 avg fitness | best max | survival last5 | deposits | chop | hunt | throw hits |
|---|---:|---:|---|---:|---:|---:|---:|
| ctm_h96_t1trace8 | 2735.08 | 5459.23 | 6/9/13/6/9 | 11 | 46 | 51 | 3678 |
| ctm_h256_t1trace8 | 2686.30 | 7524.31 | 3/12/7/3/8 | 5 | 59 | 24 | 1475 |
| dense64 | 2996.60 | 11505.30 | 3/3/3/2/4 | 1 | 6 | 60 | 975 |

解释：h256 提高了 best fitness、chop，并减少 throw spam，但没有提高 last5 avg；dense64 仍在 raw fitness/best 上更强。另一个 seed97 的 h256 run 看起来更好（last5 avg `3204.93`、deposits `15`、chop `66`、hunt `79`），说明方差很大，不能单凭单 seed 下结论。craft/worksite 仍全为 0。

## Worksite scaffold 诊断

后续实验把 progression 强制简化：`worksite_unlock_deposit_threshold=1`、`worksite_unlock_stone_threshold=0`、`stone_unlock_deposit_threshold=1`、`required_stones=0`，并把 deposit fitness bonus 从 `3` 提高到 `20`。结论：

- 只降低 unlock threshold（seed100）不够：deposits 仍接近 0，worksite 0。
- 加强 deposit shaping（seed101）让 last5 deposits 从 0 升到 4，但仍无 worksite。
- seed102 的 h256 CTM 在 generation 11 出现首个 `worksite_completion_events=1`；这证明机制可跑通，但不能证明自主建设已经涌现。
- 同 seed102 dense64 对照 last5 avg fitness 更高（`4267.2` vs `1709.5`），但 deposits 为 0、worksite 为 0；CTM 组 deposits 为 9、worksite 为 1。这是首个“CTM 可能有行为生态位”的线索，但目前只是单 seed、强 scaffold、且 fitness 更低，不能当成结论。
- seed103 复现推翻了这个线索：dense64 达到 deposits `29`、craft `2`、worksites `2`、last5 avg `4692.2`；CTM 为 deposits `19`、craft `8`、worksites `0`、last5 avg `2615.7`。因此 scaffold 确实能打开建设链，但结果强 seed-dependent，且 dense 在 fitness 上仍明显更强。
- 恢复 `required_stones=1` 后，seed104/105 出现更有意思的线索：CTM 合计 deposits `75`、craft `24`、worksites `5`；dense64 合计 deposits `45`、craft `14`、worksites `1`。seed105 中 CTM 在 gen6/7/10 完成 3 次 worksite，而 dense64 为 0。dense 的 raw fitness 仍经常更高，说明可能存在“fitness 高但建设少”的噪声行为路径。这个线索值得继续复现，但仍不能宣称 CTM 稳定胜出。
- seed106 后三种子合计更能说明趋势：CTM deposits/craft/worksites 为 `143/55/5`，dense64 为 `53/14/2`；但 dense64 mean last5 avg fitness 更高（`3100.2` vs `2651.0`）。因此 CTM 的库存/制作行为优势开始显得可复现，但 worksite completion 不稳定，且 fitness 与目标行为明显错位。

## Worksite proximity reward 强化实验（seed107）

在 `required_stones=1` 的 scaffold 基础上，把 `worksite_proximity_reward` 从 `0.05` 提高到 `1.0`，测试“停留在 active worksite 附近”这一直接 shaping 是否能稳定建设完成。

| 配置 | mean last5 avg fitness | best max | deposits | craft | worksites | 完成 generation |
|---|---:|---:|---:|---:|---:|---|
| CTM h256 t1 trace8 | 2469.0 | 7484.4 | 22 | 16 | 2 | 8, 14 |
| dense64 | 3830.5 | 9350.3 | 37 | 16 | 4 | 11, 12, 13, 14 |

解释：

- proximity reward 确实能稳定建设链：dense64 从 gen11 起连续 4 代都有 worksite completion。
- 但它没有放大 CTM 的库存/制作生态位，反而让 dense64 在 deposits、worksites 和 fitness 上同时领先。
- 因此更强的人为 shaping 可以解决“建设机制跑不通”的工程问题，却不能作为 CTM 行为优势证据；它甚至可能奖励 dense 的局部 reactive 策略。
- seed108 同配置复现改变了结论强度：dense64 没有再现连续建设，只在 gen6 完成 1 次；CTM 在 gen4/5 完成 2 次，并且 deposits/craft/survival 明显高于 dense64（`43/8/135` vs `20/1/55`）。不过 dense64 的 mean last5 fitness 仍更高（`3541.5` vs `2026.7`）。
- 合并 seed107+108：worksite completion 总量接近（CTM `4` vs dense64 `5`），但 CTM 在 deposits `65 vs 57`、craft `24 vs 17`、survival `273 vs 136` 上更强；dense64 的 mean last5 fitness 平均更高（dense `3686.0` vs CTM `2247.8`）。这进一步支持“fitness 奖励了非目标行为，建设/库存行为没有被正确计入”的判断。
- 因此下一步不是继续加 proximity reward，而是在同 seed108 上做 reward ablation：降低 combat/hunt payoff，并给 throw attempt 小惩罚，验证抑制动作垃圾后 CTM 的库存/建设生态位是否会转化为 fitness 优势。

## Reward ablation 与 assembly-phase shaping

同 seed108 的 `builderreward` ablation（`combat_weight 1.0→0.2`、`hunt 10→2`、`throw_attempt=-0.1`）结果：

- CTM mean last5 fitness 从 `2026.7` 升到 `2835.2`，dense64 为 `3402.2`；差距缩小但没有反转。
- CTM：`31 deposits / 7 craft / 0 worksites / 102 survivors`；dense64：`24 / 1 / 1 / 44`。
- throw attempts 仍很高（CTM `15411`、dense64 `19894`），说明 `-0.1` 太弱，或者 throw 仍被其它收益覆盖。
- 关键混杂：`combat_weight` 同时缩放 attack/kill reward 和 death penalty。降低 combat weight 会意外降低死亡成本，因此它不是干净的“减少捕猎收益”旋钮。

进一步检查 world mechanics 后发现一个更根本的 shaping 空缺：worksite 只有在材料齐了之后，附近的 empty-handed agents 才会推进 assembly；但旧 proximity shaping 只奖励 carrying agents。也就是说最后真正需要“人留在工地装配”的阶段反而没有 dense reward。已把 runtime 改为：只有 active site 材料齐了之后，empty-handed dwell 才奖励；材料未齐前仍要求 carrying，避免罚站 exploit。Devin Review 又发现完工那一 tick 会因 site 已 completed 而漏发最后一步 dwell reward，也已修复。

`assemblydwell` seed108 首轮对照：

| 配置 | mean last5 avg fitness | deposits | craft | worksites | survivors | hunt | throw attempts |
|---|---:|---:|---:|---:|---:|---:|---:|
| CTM h256 | 2745.5 | 39 | 6 | 1 | 111 | 117 | 15146 |
| dense64 | 3874.5 | 16 | 6 | 0 | 76 | 232 | 24583 |

解释：修 assembly-phase shaping 后，CTM 在 deposits、worksites、survival 上领先，dense 仍在 fitness 和 hunt/throw 上领先。这说明行为/ fitness 错位非常清楚；但 worksite completion 仍太少，不能声称建设行为已经稳定。

`survivalreward` seed108 把 death penalty 提高到有效约 10 后，结果仍没有反转：CTM mean last5 fitness `1673.3`，dense64 `3248.2`；但 CTM 仍有更多 deposits `37 vs 25`、craft `9 vs 5`、survivors `116 vs 65`。worksites 双方都是 0。说明死亡惩罚不足以解释“高 fitness 低存活”。

## Reward decomposition 诊断

新增 `protagonist_behaviors.csv` 的 reward component columns 后，在 seed108 上跑了 5 代短诊断。下列数值已经除以每代 16 个 protagonist-evaluation（8 protagonists × 2 episodes），因此可和 avg fitness 直接比较：

| 配置 | food | goal | combat | communication | construction | survival | 实测 avg fitness |
|---|---:|---:|---:|---:|---:|---:|---:|
| CTM h256 | 1071 | 479 | 219 | 218 | 5 | 1.4 | 约 2033 |
| dense64 | 1249 | 360 | 289 | 157 | 0 | 1.1 | 约 2096 |

解释：

- 分量总和与 avg fitness 对上，说明这不是日志假象。
- 当前 fitness 主要由 **吃东西** 决定，其次是 goal/combat/communication；construction 几乎不影响选择压，survival 更可忽略。
- 这定量证明了 reward misalignment：dense 的“高 fitness”很大程度是 food/combat 路径，不代表更像样的建设群体。
- 因此单纯调 death penalty 或 throw penalty 不够，必须重做 reward scale：降低 `food_weight`，显著提高 `survival_weight`，并压低 combat/hunt 的垃圾动作收益。

已启动 `balancedreward` seed108 15 代对照：`food_weight 10→2`、`survival_weight 1→100`、`intrinsic_weight 4→1`、`combat_weight 1→0.2`、raw death penalty `50`、`hunt=2`、`throw_attempt=-0.1`。目标是测试 reward scale 修正后，fitness 是否开始和建设/库存/生存对齐，而不是只奖励吃东西和动作垃圾。

`balancedreward` seed108 结果：

| 配置 | mean last5 fitness | deposits | craft | worksites | survivors | hunt | throw attempts |
|---|---:|---:|---:|---:|---:|---:|---:|
| CTM h256 | 1183.7 | 46 | 20 | 1（gen12） | 151 | 105 | 17013 |
| dense64 | 1551.8 | 19 | 3 | 2（gen3/5，last5 为 0） | 79 | 174 | 29664 |

reward 分量（每 protagonist-evaluation）也确认 rescale 生效：

| 配置 | survival | food | goal | combat | communication | construction |
|---|---:|---:|---:|---:|---:|---:|
| CTM h256 | 134.2 | 226.2 | 456.9 | 50.2 | 267.9 | 0.6 |
| dense64 | 111.8 | 308.1 | 607.0 | 65.7 | 251.0 | 0.7 |

解释：

- food 不再统治 fitness；survival 从约 `1` 提升到 `112–134`，CTM 的总存活也几乎翻倍于 dense64。
- CTM 在 deposits、craft、survival 上明显领先，且唯一 late worksite 是 CTM gen12；dense64 的两个 worksite 都在早期，last5 没有 completion。
- dense64 仍靠更高的 food/goal reward 拿到更高 fitness，说明 fitness 仍未完全等于目标行为。
- construction reward 平均仍不到 `1`，因为 completion 太稀疏；真正瓶颈前移到“材料送达 active worksite”的 dense gradient。
- throw spam 没消失，但 CTM 明显少于 dense64（`17k vs 30k`）。

`deliveryreward` seed108 结果（balancedreward + `approach_worksite_reward=1.0`）：

| 配置 | mean last5 fitness | deposits | craft | worksites | survivors | throw attempts |
|---|---:|---:|---:|---:|---:|---:|
| CTM h256 | 1083.1 | 61 | 24 | 1（gen3） | 130 | 16089 |
| dense64 | 1169.6 | 55 | 10 | 3（gen4/5/7） | 44 | 48489 |

对比 balancedreward：dense64 的 stockpile deposits 从 `19→55`、craft 从 `3→10`、worksites 从 `2→3`，CTM 的 stockpile deposits 从 `46→61`、craft 从 `20→24`。当时这被解释为材料配送增强；后续归因审计证明这些 deposits 主要是库存点入库，不是送入工地，因此只能说明采集/库存链增强，不能证明建设链增强。

关键代码审计发现：delivery chain 里“把材料送进 active worksite”这一瞬間原本只写 episodic memory，**没有直接 reward**。`WorksiteLayer` 只在站点仍缺材料时发出 `WorksiteMaterialDeposited`，因此这个事件天然有上限、不能被无限 farming；它正是缺失的中继奖励。已在 commit `7eefb06` 增加 `reward.worksite_material_deposit_reward`（默认 0，不改变旧实验），并排除 completed Storage overflow deposit，避免库存刷奖励。

随后发现更严重的归因问题：此前的 `deposits_total` 来自 `NurseryLogisticsLayer::totalDeposits()`，意思是它统计的是**库存点入库**，不是直接送进工地的材料。`depositreward` clean telemetry 显示 CTM 15 代有 `3` 次 worksite completion，但 protagonist 的 `WorksiteMaterialDeposited` 是 `0`。也就是说，之前的 worksite completion 不能解释成主角建设成功；工地会把半径内散落材料被动吸入（`absorbNearbyMaterials`），而工地又刷在库存点附近，因此可能由环境噪声/投掷垃圾/被动材料完成。

已做两个修正：

- commit `57d344a`：behavior CSV 新增 `worksite_material_deposits_*`，把“送入工地”与“库存点入库”分开。
- commit `b8cfe5a`：新增 `world.worksite.passive_absorption_enabled`；strict construction 下关闭被动吸收，要求材料必须通过可归属的搬运交付进入工地。

`strictbuild` seed108 15 代干净对照：CTM stockpile deposits `36`、真实 worksite material deposits 只有 `1`（1 个 stone，gen9）；dense64 stockpile deposits `69`、真实 worksite material deposits `10`（7 stick + 3 stone，主要在 gen6/8/9/12）。两边 worksite completion 都是 `0`。这说明真实建设链几乎不存在；之前看似发生的建设大多是归因混叠。strict 条件下 dense64 反而比 CTM 更会执行配送链，但 delivery 仍太稀疏，无法在同一个 400-tick episode 内凑齐 `4 stick + 1 stone`。

`strictboost` seed108（材料交付奖励 `5→20`，库存点奖励 `20+12 energy→5+4 energy`）证明 reward alignment 有效但不是充分条件：

| 配置 | mean last5 fitness | stockpile deposits | 真实送工地材料 | worksite completion | survivors |
|---|---:|---:|---:|---:|---:|
| CTM h256 | 1082.5 | 28 | 7（5 stick/2 stone） | 0 | 151 |
| dense64 | 1260.4 | 22 | 4（2 stick/2 stone） | 0 | 85 |

CTM 的真实交付从 strictbuild 的 `1` 提升到 `7`，且 gen10 单代出现 `3 stick + 1 stone`，离 `4+1` 只差一根 stick。问题是 episode 只有 400 tick，材料必须凑在同一个 episode 的同一个 active site；稀疏 delivery 仍然很难跨过 assembly 阈值。

`stricteasy` seed108 把需求降为 `2 stick + 1 stone` 后出现首个可信 strict completion：

| 配置 | mean last5 fitness | 真实送工地材料 | worksite completion | craft | survivors |
|---|---:|---:|---:|---:|---:|
| CTM h256 | 1151.5 | 5（2 stick/3 stone） | 0 | 18 | 140 |
| dense64 | 1524.4 | 3（2 stick/1 stone） | 1（gen8） | 1 | 70 |

dense64 gen8 的 `2 stick + 1 stone` 正好满足材料需求，并伴随 construction reward `605`，这是关闭被动吸收后的第一个可信建设完成信号。CTM 仍未完成，但 deliveries、craft、survival 更高。

`assisteasy` seed108 启用仓库已有 goal-action assist 后，CTM 第一次出现清楚的行为优势（scaffold 结果，不能当作无辅助涌现）：

| 配置 | mean last5 fitness | stockpile deposits | 真实送工地材料 | worksite completion | craft | survivors |
|---|---:|---:|---:|---:|---:|---:|
| CTM h256 | 1196.8 | 98 | 18（11 stick/7 stone） | 5（gen0/1/5/8/9） | 26 | 161 |
| dense64 | 1579.7 | 25 | 3（2 stick/1 stone） | 1（gen4） | 2 | 71 |

解释：

- 关闭被动吸收后，这些 completion 必须来自可归属的搬运交付，不再是环境噪声假阳性。
- CTM 在 delivery、completion、craft、survival 四个目标行为上同时领先；dense64 的 fitness 仍高，主要说明 fitness 继续偏 food/hunt/goal，而不是 dense 更像目标群体。
- 这说明无辅助 run 的主要瓶颈很可能在运动导航/执行层，而不是高层决策完全缺失。
- 但 CTM 的 completion 集中在 gen0–9，last5 为 0；一个重要干扰是库存奖励被降低后，agent 常常不再入库，worksite 也就无法通过 progression 解锁。因此下一步 `assistpre` 会设置 `world.worksite.preactivate=true`，把“工地是否存在”与“是否学会配送/assembly”解耦。

`assistpre` seed108 是目前最强的行为结果（仍是 assisted scaffold）：preactivate 后，CTM 不再受“先入库才解锁工地”的随机门控，建设链稳定出现。

| 指标（15 代总计） | CTM h256 | dense64 |
|---|---:|---:|
| mean last5 fitness | 926.0 | 1526.2 |
| stockpile deposits | 263 | 248 |
| 真实送工地材料 | 84（55 stick/29 stone） | 57（43 stick/14 stone） |
| strict worksite completion | 17 | 9 |
| completion 出现代数 | 9/15 | 5/15 |
| craft | 25 | 10 |
| chop | 137 | 97 |
| hunt | 89 | 164 |
| throw attempts | 12001 | 25202 |
| survivors | 163 | 79 |
| last5 真实送料 / completion / survivors | 23 / 3 / 34 | 7 / 1 / 6 |

这是第一次有理由说 CTM 在目标生态行为上出现相对优势：它不是只提高 fitness，而是同时提高配送、建设、库存、制作和存活，并减少 hunting/throw spam。相反 dense64 的 fitness 仍高，再次证明 fitness 与目标行为错位。边界也很清楚：这个结果依赖 goal-action assist、worksite preactivate、`2 stick + 1 stone` easy curriculum；它证明的是“在合适执行 scaffold 下，CTM 的高层行为组织更强”，不是无辅助运动控制已经解决。seed109 replication 正在跑。

seed109 CTM replication 已经完成，结果复现并略强于 seed108：`64` 次真实送料（`41 stick / 23 stone`）、`12` 次 strict completion、`334` 次入库、`151` 存活；last5 仍有 `26` 次送料、`4` 次 completion、`39` 存活。更关键的是 generation14 episode0 的原始事件 trace 给出明确分工证据：protagonist `7` 在 tick1086/1127 送了两根 stick，protagonist `3` 在 tick1795 送了 stone，随后 `3` 和 `7` 都在工地停留约 2.5s，worksite 在 tick1819 建成。这不是被动吸材料，也不是单个 agent 偶然扫过，而是“分工送料 + 共同 assembly”的最小闭环。

seed109 dense 对照同时提醒我们不要把架构优势说满：dense64 达到 `59` 次真实送料、`14` 次 strict completion，和 CTM 的 `64/12` 很接近。差异更稳定地体现在群体存续和动作噪声：CTM `151` 存活、`9789` 次 throw；dense 只有 `88` 存活、`19354` 次 throw。两种子合并后，CTM 是 `148` 送料 / `29` completion / `314` 存活，dense 是 `116 / 23 / 167`。所以目前结论不是“dense 完全不会建”，而是“在 scaffold 下两边都能建，CTM 群体更稳、更少动作垃圾，且建设指标略高”。

### no-assist transfer：关键去脚手架测试

真正重要的是：把 seed109 的 assisted checkpoint 恢复到新训练后，**完全关闭 goal-action assist**，CTM 仍保留了一部分建设行为。generation15–19 总计 `25` 次真实送料（`16 stick / 9 stone`）、`4` 次 strict completion、`66` 次入库、`52` 存活；completion 出现在 gen15、gen18 两次和 gen19。generation19 episode0 trace：protagonist `4` 先送 stick，protagonist `8` 再送 stick，protagonist `4` 又送 stone，之后 `4` 和 `3` 在工地停留 assembly，tick1777 建成。这个证据比 assisted completion 强得多，因为它说明至少有一部分“配送→assembly→completion”链条能通过无辅助运动控制执行。

边界仍然必须写清楚：这是 **easy (`2 stick + 1 stone`) + preactivated worksite** 的课程环境，不是原始困难环境；并且它使用的是 assisted 训练后的 checkpoint，不证明从头无辅助训练也能学会。

dense64 的同等 transfer 对照已经完成，结果支持 CTM 的相对优势：dense 在 generation15–19 只有 `10` 次真实送料（`9 stick / 1 stone`）、`0` 次 completion、`19` 次入库、`0` 次 craft、`14` 存活；CTM 是 `25` 送料 / `4` completion / `66` 入库 / `11` craft / `52` 存活。dense 的平均 fitness 仍更高（`1631` vs `1419`），再次说明 fitness 仍偏向食物/捕猎/信号等短周期收益；但如果目标是“像样群体”的建设、库存和存活，no-assist transfer 下 CTM 明显更像样。

这不是最终证明，因为 transfer 只跑了 5 代、单 seed，并且课程环境仍然简单；但它是目前最有价值的正向证据：**assist 不是完全不可替代的魔法，至少部分行为已经转移到无辅助控制里**。

### 50% assist 从头共学（seed110）

为避免“先全靠 assist、后靠 transfer 碰运气”，下一轮把 `goal_action_assist_probability` 设为 `0.5`，从随机初始 population 重新训练 20 代。CTM 结果是目前最强的一组：

| 指标（20 代总计） | CTM h256 dropout50 |
|---|---:|
| mean last5 fitness | 1179.5 |
| stockpile deposits | 548 |
| 真实送工地材料 | 144（96 stick/48 stone） |
| strict worksite completion | 36 |
| completion 出现代数 | 17/20 |
| craft | 41 |
| chop | 248 |
| hunt | 114 |
| throw attempts | 28446 |
| survivors | 231 |
| last5 送料 / completion / craft / survivors | 30 / 7 / 9 / 56 |

关键是行为没有只停留在早期：completion 在 20 代里有 17 代出现，last5 仍有 `30` 次送料和 `7` 次 completion。generation19 episode0 trace 再次出现明确分工：protagonist `8` 连续送两根 stick，protagonist `2` 送 stone，随后 `2` 和 `8` 都贡献约 2.5s assembly，tick1991 建成。

这说明 dropout 版本比“100% assist 后再 transfer”更健康：运动输出从一开始就有机会参与行为链，而 assist 只在一半 tick 接管方向/拾取。边界依然重要：这不是完全无辅助；一半 tick 的执行仍被覆盖，而且环境仍是 easy + preactivated。

dense64 dropout50 对照已经完成：dense 并不是不会建设，它也有 `122` 次真实送料和 `26` 次 completion。因此“在强 scaffold 下完成建设”本身不是 CTM 独有证据。差异仍在稳定性和目标行为生态位：CTM 总计 `144` 送料 / `36` completion / `548` 入库 / `41` craft / `231` 存活；dense 是 `122 / 26 / 413 / 28 / 168`。last5 差距更清楚：CTM `30` 送料 / `7` completion / `9` craft / `56` 存活；dense `21 / 2 / 0 / 30`。dense 的 fitness 仍更高（`1536` vs `1179`）且 hunt 更多（`239` vs `114`），再次说明 fitness 仍偏向短周期收益。

还必须明确一个解释边界：当前建设链仍有规则版 `GoalManager` 作为高层执行器。它会在工地缺 stick/stone 时直接设置 `GatherStick/GatherStone`，在携带材料且记得工地时设置 `BuildWorksite`。所以这些实验主要验证神经网络在**规则高层目标下的感知、记忆和运动执行**，还不能声称神经网络自主学会高层规划。

dropout50 checkpoint 关闭 assist 后，行为保留但变弱：CTM 5 代 `14` 次真实送料（逐代 `2/1/2/4/5`）、`1` 次 completion、`31` 入库、`2` craft、`53` 存活；dense64 只有 `4` 次送料（全部集中在最后一代）、`1` completion、`7` 入库、`1` craft、`20` 存活。这说明 dropout 共学确实转移了一部分运动执行，CTM 也更稳定；但继续进化时行为会被仍错位的 fitness 拉走。

更关键的是 fresh no-assist scratch seed111：CTM 从随机初始 population、全程无 action assist 训练 25 代，仍总计 `68` 次真实送料（`49 stick / 19 stone`）、`9` 次 strict completion、`175` 入库、`269` chop、`231` 存活。completion 不是单次偶发，出现在 gen3/4/10/11/14/18/19。它证明在 easy + preactivated + 规则 GoalManager 的 hybrid 系统里，CTM 的运动执行层可以从头学会一部分“采集→配送→assembly”链条。

但 last5 只有 `2` 次送料、`0` completion、`0` craft：行为在继续进化中衰退。这是当前最重要的负结果之一——不是“完全学不会”，而是**学会过，却没有被 fitness 稳定保留**。这比单纯速度或容量问题更指向奖励/选择压力错位。

另一个严格性问题也已经修正：dense64 只有约 `46k` 参数，而 CTM h256 约 `110k`，所以 dense64 不是公平容量对照。最初我以为 dense512 和 CTM h256 参数量恰好相同，但这是启动日志 bug：日志总是构造 dense probe。直接解析 checkpoint 后，CTM h256 实际只有 `110094` 个可进化参数，而 dense512 是 `367477`。因此 dense512 是 **3.3 倍大容量对照**，不是等参数对照。

### dense512 大容量 fresh no-assist 对照（seed111）

| 指标（25 代总计） | CTM h256 | dense512 |
|---|---:|---:|
| 参数量 / protagonist | 110094 | 367477 |
| mean last5 fitness | 1346.5 | 2221.6 |
| stockpile deposits | 175 | 100 |
| 真实送工地材料 | 68（49 stick/19 stone） | 14（9 stick/5 stone） |
| strict worksite completion | 9 | 1 |
| craft | 5 | 1 |
| chop | 269 | 182 |
| hunt | 319 | 446 |
| throw attempts | 18839 | 16020 |
| survivors | 231 | 122 |
| mean generation time | 31.7s | 39.1s |
| brain time share | 5.8% | 29.5% |

这仍然是很强的架构证据：在**同 seed、同环境、全程无 action assist** 的条件下，CTM 用约三分之一参数量，就在配送/建设/库存/存活上明显强于 dense512，而且 brain 计算占比低得多。dense512 的 fitness 更高、hunt 更多，但这反而再次暴露 fitness 主要在奖励短周期捕食/食物/信号，而不是目标建设行为。

同时也要保留两个边界：第一，这仍是单 seed；第二，CTM 的 last5 行为也衰退，所以“能学会”不等于“会被当前奖励稳定保留”。下一步有两条：一是 reward-aligned scratch，测试能否把已出现的行为稳定下来；二是 dense153 等参数对照，因为 dense 公式约为 `717H+373`，H=153 时参数量几乎正好等于 CTM h256 的 `110094`。

## reward-aligned fresh no-assist scratch（seed112）与方向修正

在 fresh no-assist 基础上，我把 reward 更明确地压向目标行为：food 从 `2` 降到 `1`，communication 从 `4` 降到 `1`，hunt goal 从 `2` 降到 `0.5`，throw penalty 加强，同时给 gather/craft/build/completion 更高权重。20 代结果：总计 `58` 次真实送料、`8` 次 strict completion、`156` 次入库、`15` 次 craft、`223` 存活。总量与未对齐版本接近，但 last5 明显改善：对齐版 last5 是 `17` 送料 / `1` completion / `58` 入库 / `6` craft / `60` 存活；未对齐版 last5 是 `2 / 0 / 18 / 0 / 46`。这说明 reward alignment 确实提高了建设链在后期的保留率，但还不是稳定解决：gen14 曾单代 `12` 送料 / `4` completion，gen16–19 又明显回落。

用户随后明确指出：研究方向不应该继续围绕“证明原生记忆比 dense 强”打转，最终目标是训练出有组织、有纪律、看起来生机勃勃的世界。检查共享 board 后，另外两个 session 已分别认领 broad living-world/social-ecology 和 environmental-accessibility vibrancy，因此本 session 把方向收窄为 **strict 建设链课程 → 去脚手架自治**：采集、入库、分工送料、共同 assembly、craft、存活，以及这些行为在 scaffold 撤掉后的保留。

为此新增了 generation-dependent goal-action assist fadeout：配置可设置初始 assist 概率、最终概率和衰减代数，训练过程中每一代自动降低执行辅助。新训练 `protagonist_ecology_ctm_h256_fadecolony_seed113.toml` 采用 24 代、500 tick、12 protagonists、初始 assist `0.6`、16 代线性衰减到 `0`，并把 reward 更强地压向 gather/deposit/completion/craft。它的目标不是再做架构对照，而是测试能否训练出在辅助消失后仍保留建设组织的群体。

## 诚实结论

CTM-lite 目前不是“已经成功的原生记忆胜利”，也不应再把主要精力花在 dense 对照上。已经确定的事实是：strict 建设链能够真实发生；CTM 在规则高层 GoalManager + easy/preactivated 课程下能形成采集、送料、多人 assembly、craft 和较高存活；reward alignment 能改善后期保留，但仍不稳定。最重要的未解决问题已经从“CTM 是否比 dense 强”转为：**怎样让目标生态行为在 scaffold 撤掉后仍被选择和保留，并进一步融入一个更大、更生动、多物种持续运转的世界**。下一步优先看 fadeout colony 的后 8 代无辅助表现，再把成功 checkpoint 迁移到更少 preactivation、更接近正常材料需求的硬环境。

## fadeout / split / QD colony：从“出现过”转向“留下来”（seed113-115）

seed113 fadecolony 证明“慢慢撤掉 assist”本身不够：assist 归零后行为非常波动，虽然最后一代曾反弹到 `11` 次真实送料、`3` 次 strict completion，但整体无辅助阶段只有 `21` 送料、`4` completion，不能视为稳定自治。

seed114 改成 split-episode：每代一个 assisted episode + 一个 unassisted episode，并让 unassisted fitness 在选择中占更高权重。关键正向结果是，在 assist 仍逐步下降时，unassisted episode 多次达到 `4–6` 次真实送料和 `1–2` 次 strict completion；assist 归零后的前 3 代仍延续了 `22` 次送料、`4` completion。但随后行为衰退，last5 只剩 `9` 次送料、`0` completion。奖励分解显示重复的 GoalCompletion 奖励仍经常达到 `10k–70k`，明显大于真正 construction reward，因此 gather/stockpile/craft  farming 仍会把完整建设链洗掉。

物种层面，合并 foundation 中其他 session 的 spatial/cap 改进后，seed114 暴露出 pack hunter 无 per-species cap 时会相对爆量；给 7 个背景物种加 `max_living` 后，large herbivore / small forager / omnivore 的空间熵分别约 `0.89 / 0.95 / 0.90`，不再表现为所有物种挤在同一角落。但 pack/ambush predator 的 corner fraction 仍高（约 `0.57 / 0.78`），更像边缘伏击/捕食生态位，仍需要更长观察，不能直接宣称已经完美分化。

seed115 在同一 split/fade 课程上启用仓库已有的 ME-NEAT quality-diversity lifetime archive，并下调重复 gather/build/craft 奖励，目标是保留“会砍、会建、会 craft”的不同 stepping-stone 基因组。archive 最终覆盖 `23/25` cells。关键结果明显改善：last5 达到 `21` 次真实送料、`3` 次 strict completion、`53` 次入库、`93` 个 survivor-episodes；seed114 last5 只有 `9 / 0 / 21 / 84`。最重要的是 gen31 的完全无辅助 episode：`6` 次真实送料（`4 stick + 2 stone`）并建成 `2` 个 strict worksites，也就是两个工地都完成。

这仍然不是“已经涌现成功”：不少 post-fade episode 仍是 `0` 送料，行为波动大；建设仍依赖 easy 材料需求、preactivated worksite 和规则 GoalManager。可信结论应限定为：**split 无辅助选择 + quality-diversity archive + 奖励重排，第一次让 strict 建设链在完全撤掉 action assist 后仍能保留到训练末尾，并偶尔完成全部工地**。

seed115 也暴露了下一个瓶颈：很多 post-fade episode 的材料组成是 `1–2 stick + 0 stone` 或 `1 stick + 1 stone`，离 `2+1` 只差一步；训练世界初始没有石头，石头必须由第一次入库触发一次性解锁，而且数量少、距离偏远。因此 seed116 把 episode 延长到 600 tick，并增加/靠近解锁石头。它不是宣布成功的证明，而是测试资源可达性瓶颈修复后，建设链能否从“偶尔完成”变成“多代稳定完成”。

### seed116-117：自然 progression 下的部分自治建设

seed116 在 seed115 的 QD/reward 基础上，把 episode 延长到 600 tick，并把每次石头解锁数量提高到 16。它给出目前最强的 scaffolded colony 结果：完全无辅助 gen19–31 总计 `82` 次真实送料、`12` 次 strict completion，`24/26` 个 episode 至少有 1 次送料；last5 仍有 `33` 次送料、`7` 次 completion、`109` 次入库、`76` 个 survivor-episodes。gen28 的一个完全无辅助 episode 交付 `4 stick + 2 stone`，并完成两个 strict worksites。总 run 为 `222` 次真实送料、`46` 次 completion、`979` 次入库、`643` 个 survivor-episodes。post-fade profile 平均 generation `21.1s`，brain `21.8%`、world `64.5%`；瓶颈仍是 world/CPU，不是 CTM brain。

更关键的是 seed117：从 seed116 的高表现 checkpoint + ME archive 恢复，**全程无 action assist，并且关闭 worksite preactivation**。这意味着群体必须先入库触发 progression，解锁石头和工地，再配送材料并 assembly。结果不是零：24 个 resumed generations / 48 episodes 总计 `47` 次真实送料、`7` 次 strict completion、`169` 次入库、`374` 个 survivor-episodes。最重要的是 completion 不是开头残留：gen47 ep1、gen48 ep0+ep1、gen49 ep0 连续出现，且材料组成都是合理的 `2 stick + 1 stone` 或更多。这说明在自然 progression 中，行为链后期仍然能重新增强，而不是只靠 preactivated scaffold 的惯性。

边界仍必须保守：seed117 的 gen50–51 又回落到零星/零送料；许多 episode 没有 completion；环境仍是 easy `2 stick + 1 stone`、规则 GoalManager、增强石头可得性和 600 tick 课程。因此不能说已经实现稳定自治涌现。但可以更自信地说：**这条路线第一次让 strict 建设链在无辅助、非预激活环境里真实保留并间歇完成**。下一步最值得做的是继续同一 lineage 训练，判断 gen47–49 的反弹能否被选择稳定下来，然后再提高材料需求或扩大世界。
### seed118：同一 lineage 继续训练后的分工建设证据

seed118 从 seed117 的 `checkpoint_gen51` 继续到 gen75，保持同样的自然 progression：**无 action assist、worksite 不预激活、strict passive absorption 关闭**。24 个 resumed generations / 48 episodes 总计 `49` 次真实送料、`9` 次 strict completion、`20` 个 nonzero-delivery episodes、`158` 次入库、`415` 个 survivor-episodes。completion 出现在 gen57/60/63/67/75；中间仍有长段低迷，所以不能说已经稳定。

最重要的新证据在 gen75 episode1 的原始 event trace，而不是 CSV 汇总：

- 工地1：protagonist `12` 在 tick1099/1110 连续送 `2` 根 stick，protagonist `7` 在 tick1270 送 `1` 块 stone；随后 protagonists `3/4/5/7/8/12` 同时进入工地 assembly，tick1278 建成。
- 工地2：protagonist `4` 在 tick1366 送 stone，protagonist `8` 在 tick2177/2282 送 `2` 根 stick；protagonist `8` 随后单独贡献约 `5.1s` assembly，tick2332 建成。

因此 seed118 最后一代不只是“指标上出现 completion”，而是明确记录了**分工送料 + 多 agent 共同 assembly + 第二个工地继续建设**。gen75 episode0 也有 protagonist `5` 连续配送 stick/stone 并完成一个工地。最后一代两个 episodes 合计 `10` 次真实送料、`3` 次 completion。

物种空间分布在 seed118 gen75 也比早期“全部挤角落”好：protagonist entropy `0.87` / corner `0.12`，large herbivore `0.96 / 0.17`，small forager `0.89 / 0.31`，scavenger `0.87 / 0.28`，omnivore `0.84 / 0.37`。捕食者仍偏边缘/角落（pack hunter entropy `0.58` / corner `0.73`，apex `0.52 / 0.69`），这可能部分是捕食生态位，也可能仍是边界伪影；需要和其他 session 的 niche/boundary 改进合并后再判断。

不过这条 lineage 仍依赖一个关键 scaffold：规则版 `GoalManager` 会直接根据材料需求设置 `GatherStick/GatherStone/BuildWorksite`。所以 seed118 证明的是：在规则高层目标存在时，神经控制器能在自然 progression 中完成感知、记忆、配送和运动执行；它还没有证明神经网络自主发明了高层建设意图。下一步 `seed119 goaloff` 已从 seed118 `checkpoint_gen75` 恢复并关闭 `population.protagonist.goal_manager_enabled`，测试建设行为是否依赖这个规则高层控制器。启动后的第一个 resumed generation 已显示强烈依赖性：stockpile 入库、worksite 解锁和真实送料基本归零，携带 agent 也接近 0。这只是初代 transfer 崩溃信号，不能作为最终结论；关键看继续进化 20 代后能否重新自发形成目标结构。


### seed119：关闭规则 GoalManager 后的自治迁移

seed119 从 seed118 `checkpoint_gen75` 恢复，继续训练到 gen95，并同时满足四个条件：`goal_action_assist_probability=0`、worksite 不预激活、passive absorption 关闭、`population.protagonist.goal_manager_enabled=false`。也就是说，规则系统不再告诉主角当前应该采 stick、采 stone 还是建工地。

结果不是简单清零：20 个 resumed generations / 40 episodes 总计 `42` 次真实送料、`4` 次 strict completion、`21` 个 nonzero-delivery episodes、`184` 次入库、`348` 个 survivor-episodes。completion 出现在 gen84 ep1（`6` 送料 / `2` 建成）、gen85 ep0（`5/1`）和 gen89 ep0（`4/1`）。gen95 ep1 的 tail trace 还记录到 protagonist `4` 在没有 GoalManager 的情况下主动向 active site 交付 `1 stone + 1 stick`；它只是缺少第二根 stick，因此没有完成。

这比 seed118 更进一步：seed118 证明规则高层目标存在时神经控制器能完成配送和 assembly；seed119 说明去掉这个规则高层目标后，行为链仍会退化-波动，但经过继续进化可以重新出现，并非完全由 GoalManager 硬控出来。必须保留两个谨慎边界：第一，completion 仍不稳定，gen90 后多为零星送料、无建成；第二，当前 run 恢复了 lifetime ME archive，archive 可能把 seed116–118 中保存的行为多样性重新注入选择，因此它既可能是“自治行为真的保留”，也可能部分是“archive 记忆了旧 scaffold 下形成的 stepping stones”。为区分这两种解释，已从同一个 seed118 checkpoint 删除 `me_archive.bin` 和 `me_archive_genomes` 后启动 archive-reset 对照；它与 seed119 使用相同 seed 和训练长度。

### seed119 archive-reset：QD archive 不是装饰，而是当前保留建设 stepping stones 的关键机制

为检查 seed119 是否只是 lifetime archive 把旧 scaffold 时代的精英重新注入，archive-reset 对照从同一个 seed118 `checkpoint_gen75` 拷贝出发，但删除 `me_archive.bin` 和 `me_archive_genomes`，其余 seed、goaloff、训练长度和自然环境保持一致。20 代结果对比非常清楚：

| 条件（均为 goaloff / no assist / no preactivation / strict） | 真实送工地材料 | strict completion | nonzero-delivery episodes | 入库 | survivor-episodes |
|---|---:|---:|---:|---:|---:|
| lifetime archive 保留 | 42 | 4 | 21/40 | 184 | 348 |
| archive 清空重建 | 16 | 0 | 11/40 | 78 | 369 |

archive-reset 并不是完全失去行为：gen95 ep0 的 tail trace 仍记录 protagonist `3` 在连续 tick 向 active site 交付 `1 stone + 1 stick`，只是缺少第二根 stick 而未完成。也就是说，部分低层配送能力确实保留在 population 里；但 lifetime archive 对“完整建设链”的保留贡献很大。没有 archive 时，行为多样性会被普通 fitness 快速磨掉，20 代内没有 completion。

这给下一步一个很具体的方向：不要盲目崇拜 archive，也不能丢掉它。父 session 已经证明 reward/物理语义变化后 stale archive 会保留旧 exploit，所以正确做法不是永久信赖旧 archive，而是**在物理/奖励变化后清空 archive，同时用更真实的成本约束重新积累多样性**。当前已合并 object-logistics-cost 分支，并启动 goaloff + archive-reset + pickup/drop energy cost + 0.5s cooldown + drop penalty 的集成训练，测试反退化物理成本能否在不依赖旧 archive 的情况下保住真实物流链。

### object-cost integration：反退化物理成本的初步正结果与 reward 漏洞

合并 parent session 的 object-logistics-cost 分支后，先用同一 seed118 noarchive checkpoint 做了一轮 20 代 goaloff + archive-reset 集成训练。初步结果明显好于无成本对照：

| 条件（20 代，goaloff/no assist/natural progression/strict） | 真实送料 | strict completion | nonzero episodes | 入库 | survivor-episodes | throw attempts |
|---|---:|---:|---:|---:|---:|---:|
| goaloff + lifetime archive，无 object cost | 42 | 4 | 21/40 | 184 | 348 | 72736 |
| goaloff + archive reset，无 object cost | 16 | 0 | 11/40 | 78 | 369 | 80064 |
| goaloff + archive reset + object cost（初步） | 49 | 8 | 24/40 | 278 | 410 | 17794 |

这轮 object-cost run 的 completion 出现在 gen76/79/80/86/87，材料组成均为合理的 `2+ stick` 与 `1+ stone`；后期 completion 又消失，但 gen88–95 仍持续有零星送料和较多入库。因为它同时降低了 throw spam、提高了入库/配送/建成，parent session 的“给物体操作真实物理成本”方向值得集成。

但必须诚实记录一个 reward 漏洞：这轮初步 run 仍设置 `gather_stick=2 / gather_stone=2 / throw_attempt=-0.2`，而 throw 不触发 `object_drop_penalty`。因此理论上 pickup+throw 同一件材料仍有每轮 `+1.8` goal reward 的振荡激励。strict delivery/completion 本身不是假阳性（仍必须真实送入工地），但 selection 可能受到了这个漏洞污染。 review 后已把后续 costalign 配置改为 `gather_stick=0 / gather_stone=0`：拾取本身不再给直接奖励，物流只通过入库/送工地获得正向回报。第一轮 gen76 没有立刻 completion，也说明初步 run 的 gen76 双建成可能包含运气成分；是否真正稳健，要看 gather-neutral 复跑的 20 代结果。

### costalign：修正 pickup reward 漏洞后，自治建设反而更稳定

`goaloff_costalign` 使用与初步 object-cost run 相同的 seed118 noarchive checkpoint、goaloff、无 action assist、自然 progression 和 strict worksite，但把 `gather_stick/gather_stone` 归零，消除 pickup+throw 振荡的正向 shaping。20 代结果：

| 指标 | 结果 |
|---|---:|
| 真实送工地材料 | 55 |
| strict worksite completion | 11 |
| nonzero-delivery episodes | 23/40 |
| 入库 | 251 |
| survivor-episodes | 400 |
| throw attempts | 23019 |
| completion 出现代数 | gen77/82/83/86/88/91/94/95 |
| last5（gen92-95） | 11 送料 / 2 completion / 58 入库 / 82 survivor-episodes |

最重要的是 tail trace 直接记录了长时间跨度的自主补料：

- gen94 ep0：protagonist `3` 先在 tick1567 送 stone；protagonist `12` 在 tick3450/4010 送两根 stick，并在 tick4010 开始 assembly，tick4086 建成。完成后 protagonist `12` 又在 tick4470 开始给第二个工地送 stick。
- gen95 ep0：protagonist `7` 在 tick1968/1979 送两根 stick；protagonist `11` 在 tick4345 送 stone，随后 assembly，tick4402 建成。完成后 protagonist `11` 又在 tick4430 开始给第二个工地送 stone。

这说明行为不是被动吸收，也不是单 tick 巧合：agent 能在很长时间间隔后补齐缺失材料，并在完成后转向下一个工地。它仍不是完全稳定的“工业文明”：不少 episode 为 0，第二个工地通常来不及完成，completion 仍集中在部分 episode。可信表述应为：**在去掉规则 GoalManager、去掉 action assist、清空旧 archive、给物体操作真实成本并消除 pickup 振荡奖励后，population 仍能自发维持一条间歇但反复出现的 strict 建设链**。

物种空间分布也开始符合“分化而非挤角落”的方向。costalign 末期主角 centroid 约 `(79,99)`，靠近 base/worksite 定居点且 corner fraction 仅约 `0.05`，更像定居/建设聚集而不是边界伪影；large herbivore 与 small forager entropy 约 `0.98/0.95`，几乎全图分散；pack predator 偏右侧，ambush predator 偏左边缘，scavenger 偏下方，omnivore 偏左中。捕食者仍有明显边缘偏好，尚需和 niche/boundary 分支合并验证，但至少不同物种已经不再共享同一个角落模式。

下一步已从 costalign `checkpoint_gen95` 继续训练 seed120：物理/奖励语义不变、保留当前新 archive、episode 延长到 800 tick。目标不是再证明脑结构，而是测试这条群体能否从“单工地间歇建成”走向“多工地连续建设”。

### seed120：800 tick 后出现连续多工地建设

seed120 从 costalign `checkpoint_gen95` 恢复，保持同一组困难条件：goaloff、无 action assist、worksite 不预激活、strict passive absorption 关闭、object pickup/drop 有成本、pickup 本身无奖励、archive 在 episode 长度变化后清空重建。episode 从 600 tick 延长到 800 tick，训练 gen96–107，共 12 代 / 24 episodes。

结果明显强于前一阶段：

| 指标 | gen96-107 总计 |
|---|---:|
| 真实送工地材料 | 56 |
| strict worksite completion | 11 |
| nonzero-delivery episodes | 19/24 |
| 入库 | 213 |
| survivor-episodes | 244 |
| throw attempts | 18727 |

completion 出现在 gen97/98/99/100/103/106/107。最关键的是最后两代没有衰退，反而增强：gen104–107 的 8 个 episodes 仍有 `19` 次真实送料、`4` 次 completion、`6/8` 个 nonzero-delivery episodes、`55` 次入库、`88` 个 survivor-episodes。gen98 ep1 与 gen99 ep1 都交付 `4 stick + 2 stone` 并完成 **2 个 worksites**；gen107 ep1 再次交付 `4 stick + 2 stone` 并完成 **2 个 worksites**。这说明 800 tick 确实让群体从“常只够建一个”走向“同一 episode 连续建设多个工地”。

gen107 tail trace 给出了直接证据：

- ep0：protagonist `12` 在 tick2040 送 stick，protagonist `7` 在 tick2092 送 stick、tick2097 送 stone；protagonist `7` assembly 后 tick2147 建成工地1。之后 protagonist `2` 和 `10` 又分别给工地2送 stone/stick，但材料不够，未建成。该 episode 还有 `10` 次成功砍树、约 `27` 个 in-world birth events，仅 `1` 个 death event。
- ep1：protagonist `5` 在 tick1640/1700 送 stick+stone；protagonist `12` 在 tick2754 补第二根 stick，protagonists `1/12` 共同 assembly，tick2778 建成工地1。随后 protagonist `12` 立刻在 tick2779 给工地2送 stick，protagonist `1` 在 tick2844 补第二根 stick，protagonist `8` 在 tick3090 送 stone 并 assembly，tick3140 建成工地2。该 episode 还有 `6` 次成功砍树、约 `23` 个 in-world birth events，仅 `2` 个 death events。

这是目前最强的“有组织群体”证据：不是靠被动吸收，也不是单 agent 刷脚本；它包含分工送料、补料、建成后转向下一个工地、多人/单人 assembly、砍树和较高存活。仍不能说已经最终成功：不少 episode 仍只完成 0–1 个工地，材料需求仍是降低后的 `2 stick + 1 stone`，世界也只有两个 worksite 槽位；但这条 lineage 第一次表现出可重复的连续建设，而不是偶发 completion。

物种层面，gen107 的空间分布也不是全部挤角落：protagonist entropy `0.76` / corner `0.09`，large herbivore `0.97 / 0.21`，small forager `0.90 / 0.14`，omnivore `0.86 / 0.35`；pack/ambush predator 仍明显边缘化（corner `0.68/0.84`），更像捕食/伏击生态位与边界伪影混合，需要结合其他 session 的 boundary 实验继续判断。计算瓶颈仍是 CPU world：gen107 generation `27.97s`，brain `17%`、world `63%`、reward/other `19%`。

下一步已启动 seed121 material-scale：从 seed120 `checkpoint_gen107` 恢复，其他条件不变，把每个 worksite 需求从 `2 stick + 1 stone` 提高到 `3 stick + 1 stone`，并保留当前 ME archive。目标不是重新证明记忆架构，而是测试建设链能否在更真实材料需求下继续保留；如果能，再继续向原始更重材料需求和更大多物种世界推进。

### seed121-122：材料需求升到 3 stick + 1 stone 后的适应证据

seed121 把每个 worksite 的需求从 `2 stick + 1 stone` 提高到 `3 stick + 1 stone`，其他条件不变。第一轮 gen108–125 结果为 `62` 次真实送料、`3` 次 strict completion、`29/36` 个 nonzero-delivery episodes、`289` 次入库、`337` 个 survivor-episodes。completion 分别是 gen108 ep1 的 `6 stick + 2 stone / 2 sites` 和 gen119 ep1 的 `5 stick + 1 stone / 1 site`；但最后几代没有 completion，很多 episode 停在 `2 stick + 1 stone`，正好差一根 stick。

seed122 从 gen123 checkpoint 继续同难度训练到 gen143，用来判断这是适应失败还是只是新课程尚未稳定。20 代结果为 `41` 次真实送料、`3` 次 strict completion、`22/40` 个 nonzero-delivery episodes、`172` 次入库、`437/480` 个 survivor-episodes。最关键的是三次 completion 的材料组成全部精确为 `3 stick + 1 stone`：gen125 ep0、gen134 ep1、gen138 ep0。也就是说群体不是继续在旧 `2+1` 规则下碰巧成功，而是确实能偶尔适应新的材料需求。

但稳定性仍不足：gen140–143 没有 completion，虽然 `6/8` 个 episode 仍有少量真实送料。典型失败模式仍是 `1–2 stick + 1 stone` 或只有 stone。解释上更像“新课程下偶发适应、尚未固定”，而不是行为彻底崩溃。好的一面是生存非常强：seed122 survivor-episodes 约 `91%`；gen143 generation-level 行为仍有 `20` 次成功砍树、`3` 次 craft、`5` 次 hunt，fires 在多代出现过。

物种空间分化在 seed122 末尾反而更清楚：protagonist centroid `(57,102)`，entropy `0.78` / corner `0.11`，集中在营地-工地圈；large herbivore / small forager / scavenger entropy 分别约 `0.93 / 0.97 / 0.92`，omnivore `0.82`。捕食者仍偏边缘（apex/pack/ambush corner 约 `0.65/0.61/0.62`），但所有 7 个背景物种在 gen143 都有大量 spatial samples，不再是单角落单调集群。

当前结论：**这条 lineage 可以在完全自治条件下升级到 `3 stick + 1 stone`，但 completion 仍间歇性出现，没有稳定固定**。下一步 seed123 不再继续证明记忆或对照，而是向目标世界推进：保持 `3+1` 难度，从 gen143 checkpoint 扩展到 4 个连续混合类型 worksites（wall/shelter/storage/lookout），测试完成后能否持续扩张成一个更可见的营地，而不是只反复建同一种小工地。

### seed123：4 个连续工地槽位下的营地扩张证据，以及类型语义修正

seed123 从 materialscale `checkpoint_gen143` 恢复，保持 `3 stick + 1 stone`、goaloff、无 action assist、自然 progression、strict passive absorption 关闭、object-cost 和 gather-neutral 奖励，同时把 worksite 数量从 2 扩到 4，生成半径改为更紧凑的 `16`，并配置 wall/shelter/storage/lookout 混合类型分布。gen144–163 共 20 代 / 40 episodes 结果：

| 指标 | 结果 |
|---|---:|
| 真实送工地材料 | 110 |
| strict worksite completion | 12 |
| nonzero-delivery episodes | 30/40 |
| 入库 | 235 |
| survivor-episodes | 424/480 |
| throw attempts | 30274 |
| completion 出现位置 | gen145/150(ep0+ep1)/151/152/153/155/158/160/162(ep0+ep1)/163 |
| gen152 以后 | 71 送料 / 8 completion / 19 nonzero episodes / 271 survivor-episodes |

最重要的是后期没有衰退：gen162 的两个 episodes 都交付 `3 stick + 2 stone` 并各建成 1 个工地；gen163 ep0 也交付 `3 stick + 2 stone` 并建成。gen163 ep0 的直接 trace 显示 protagonist `11` 在 tick2124/2160/2165/2252 连续送 `1 stone + 3 stick`，随后 protagonist `11` 与 agent `14` 共同 assembly，tick2277 建成工地1；protagonist `10` 又在 tick3670 给下一个工地送 stone。这里要注意：agent `14` 是背景物种而不是主角，所以这轮 completion 的 assembly 可能包含跨物种/背景个体助力；不过 seed120 gen107 已记录过 protagonist-only 的多 agent assembly，因此“主角可以独立完成 assembly”仍有更早证据。严格说，seed123 证明的是：在混合生态中，主角能持续供料并触发连续工地建设，而不是每一次 assembly 都由主角独立完成。

不过必须同时记录一个实验语义 bug：这轮虽配置了混合 building type，但 `WorksiteLayer` 会把 capability-disabled 状态产生的默认 Wall 投票计入建筑类型决策，导致类型分布实际上可能仍偏向/等同 Wall。因此 seed123 的数字是**多槽位连续建设能力的有效证据**，不是墙/庇护所/仓库/瞭望塔混合营地功能的有效证据。已修复为只有 `building_type_choice_enabled` 时才统计投票，并新增 regression test：禁用 choice capability 时默认 Wall 不再覆盖预设分布。seed124 已从同一 gen163 checkpoint 用修复后的 binary 继续训练，后续 completion 才能作为真正 mixed-type colony 证据。

物种空间分布在 seed123 末尾继续改善：protagonist entropy `0.83` / corner `0.11`，large herbivore `0.99 / 0.17`，small forager `0.91 / 0.25`，omnivore `0.96 / 0.25`，scavenger `0.89 / 0.38`；pack/ambush predator 仍有边缘/角落偏好。可是长 episode 内的物种持续性仍是明显瓶颈：gen163 ep1 从 t5 到 t800，small forager `16→3`、scavenger `8→0`、omnivore `16→1`；large herbivore 保持 `20`，pack hunter `8→6`，主角 `12→11`。这说明“看起来分散”不等于“长期繁荣”：空间熵显示活动范围分化，但小型采集者/清道夫/杂食者在长 episode 里仍会衰减。后续不应只优化主角建设，还需要结合其他 session 的资源可达性、niche 和繁殖结果，优先修复小型物种持续补给问题。

### seed124：真正 mixed-type colony 的连续建设证据

seed124 用修复 building-type vote bug 后的 binary，从 seed123 `checkpoint_gen163` 继续训练 gen164–183。环境仍是 `3 stick + 1 stone`、goaloff、无 action assist、自然 progression、strict passive absorption 关闭、object-cost 和 gather-neutral 奖励；worksite 数量 4，wall/shelter/storage/lookout 预设分布为 `0.4/0.3/0.2/0.1`。

| 指标 | gen164-183 总计 |
|---|---:|
| 真实送工地材料 | 83 |
| strict worksite completion | 8 |
| nonzero-delivery episodes | 26/40 |
| 入库 | 317 |
| survivor-episodes | 409/480 |
| throw attempts | 32999 |
| last5（gen179-183，10 episodes） | 37 送料 / 5 completion / 9 nonzero / 105 survivor-episodes |

completion 出现在 gen166/174/177/180/181/182/183。gen180 ep1 最强，交付 `7 stick + 3 stone` 并完成 2 个工地；后期 completion 不是一次性运气，而是在 gen180–183 连续出现。

这轮的关键是类型语义终于有效。新 world trace 按建筑类型拆分 active/completed 后直接显示：

- gen182 ep1 结束时有 `completed_wall=1`，同时下一个 active site 是 `Shelter`。
- gen183 ep1 结束时有 `completed_storage=1`，同时下一个 active site 是 `Shelter`。

最后的 protagonist-only trace 也很干净：

- gen182 ep1：protagonist `11` 送 stick+stone，protagonist `2` 补 stick，protagonist `11` 再补第三根 stick；之后 protagonist `11` 独自 assembly 5 秒建成 Wall，随后 protagonist `3` 开始给第二个 Shelter 工地送 stone。
- gen183 ep1：protagonist `11` 连续送 `3 stick + 1 stone`，独自 assembly 5 秒建成 Storage；之后 protagonist `12` 给第二个 Shelter 工地送 stick+stone，protagonist `11` 又补一根 stick。该 episode 结束时尚未完工，但连续转向下一个工地的行为很明确。

因此这轮可以谨慎表述为：**该 lineage 在完全自治条件下，不只能建重复 Wall，而是已经能连续建设不同功能建筑，并在建成后转向下一处工地**。这不是 passive absorption，也不是背景物种代建；至少 gen182/183 的 completion 都由 protagonist 独立 assembly 完成。

物种层面仍有明显未解决问题。gen183 的空间分布继续分化：protagonist corner `0.06`、entropy `0.75`，large herbivore / omnivore entropy `0.99/0.96`，small forager `0.95`；捕食者仍有边缘偏好。但 gen183 ep1 从 t5 到 t800，small forager `16→4`、scavenger `8→0`、omnivore `16→5`；large herbivore 保持 `20`，pack hunter `8→6`，主角 `12` 全部存活。也就是主角 colony 组织已经明显增强，但“万物竞生”还受小型背景物种持续补给/繁殖/避敌限制。下一步 seed125 已启动：从 gen183 checkpoint 继续，worksite 槽位从 4 扩到 6、半径从 16 扩到 18，测试能否形成更大的多建筑营地；物种持续性问题则优先吸收其他 session 的 resource-accessibility / niche 结果，不重复造一套。

### seed125：6 槽位 colony expansion 与库存瓶颈

seed125 从 mixed colony `checkpoint_gen183` 恢复，worksite 槽位从 4 扩到 6、半径从 16 到 18，其他条件不变。gen184–203 结果：`99` 次真实送料、`12` 次 strict completion、`31/40` 个 nonzero-delivery episodes、`350` 次入库、`425/480` survivor-episodes。completion 分散在 gen184/185/188/190/191/195/196/197/200/203，不是一次偶然。最后 5 代仍有 `19` 送料、`2` completion、`7/10` nonzero episodes。

gen203 ep0 trace 是清晰分工：protagonist `4` 先送 stick，protagonist `2` 接着送 stick+stone，protagonist `4` 补第三根 stick；随后 `2/4` 共同 assembly，tick2848 建成 Wall。建成后 protagonist `2` 立刻给下一个 Lookout 工地送 stone，protagonist `4` 又补 stick。也就是说多 agent 分工和“建成后转下一工地”在更大 colony 里仍保留。

但这轮也暴露下一瓶颈：不是材料稀缺。gen203 ep0 后期 loose sticks 通常仍有 `11–20`、loose stones 增至 `10`；真正缺的是稳定库存缓冲。world trace 中 stockpiled_total 常常均值小于 1，仅少数 episode 短暂积累到 6–8。群体会建，但更像 just-in-time 直送，还没有形成“采集入库—库存缓冲—按需取出—连续施工”的稳定后勤体系。seed126 因此启动 inventory-shaping：base stockpile 的一次性 deposit fitness 从 `1` 提高到 `50`，仍远低于 worksite delivery/completion，且同一 object 不能重复拿入库奖励；因 reward 语义改变，archive 按要求显式重置。

### seed126：库存塑形后，建设与仓储同时增强

seed126 从 colonyexpand `checkpoint_gen203` 的无 archive 副本恢复，因 base stockpile deposit fitness 从 `1` 提高到 `50` 而显式重置 archive。同一 object 仍只能获得一次入库 credit，worksite delivery/completion 价值仍远高于入库。gen204–223 结果：`138` 次真实送料、`22` 次 strict completion、`34/40` 个 nonzero-delivery episodes、`324` 次入库、`441/480` survivor-episodes。最后 5 代仍有 `38` 送料、`7` completion、`106` 入库。

库存证据不再只是计数：gen223 ep0 `stockpiled_total` 平均 `4.49`、峰值 `14`（stick 峰值 `14`、stone 峰值 `10`），而 seed125 后期多个 episode 的均值常低于 `1`。gen222 ep0 trace 里 protagonist `11/2/1` 分别补 stick/stone， protagonists `10/1/2` 共同 assembly 建成 Wall，随后 protagonist `10` 立刻给下一个 Shelter 工地送 stone。gen222 ep1 则是 protagonists `5/9` 共同建成后，`9` 马上转向下一工地。

需要保留一个方法学 caveat：这轮同时提高入库 reward 并重置 archive，因此不能把全部提升单独归因于库存塑形；也可能包含 archive reset 后重新适应的成分。不过从目标导向看，结果第一次同时满足“更高 completion、更高 delivery、更高 survival、可见库存缓冲”，说明 inventory logistics 是 colony organization 的关键机制之一。下一步 seed127 已把材料需求升到 `4 stick + 2 stone`，测试这条 lineage 是否能承受接近原始规模的建设成本。

### seed127：4 stick + 2 stone 重材料需求下的多人集中施工

seed127 从 inventoryshape `checkpoint_gen223` 恢复，保持库存塑形与 6 槽位 mixed-type colony，把每个 worksite 需求提高到 `4 stick + 2 stone`。gen224–243 结果：`186` 次真实送料、`17` 次 strict completion、`29/40` 个 nonzero-delivery episodes、`286` 次入库、`419/480` survivor-episodes。completion 分布于 gen224/225/228/229/230/231/234/236/237/241/242；gen230 ep0 甚至交付 `12 stick + 8 stone` 并完成 3 个工地。

最强 trace 是 gen242 ep1： protagonists `3/5/6/7/8` 先后送齐 `4 stick + 2 stone`，随后 `2/4/5/6/7/8/11/12` 八个主角同时在工地内 assembly，约 `0.6s` 建成 Storage。之后 protagonists `3/5/8/12` 等又为第二个工地补齐 `4 stick + 2 stone`，`5/6/7/12` 四人 assembly，约 `1.2s` 建成 Wall。随后 agents 还继续向第三个工地送 stone，且 completed Storage 继续吸收多余 stone。这是目前最强的“多人采集—补料—集结施工—连续转向下一工地”证据。

稳定性仍不能夸大：gen238–240 出现明显低谷，多个 episode 为 0 送料/0 completion；gen241–242 又恢复并出现双 completion。最后 5 代合计 `38` 送料、`4` completion、`7/10` nonzero episodes。结论是能力已经真实存在且能达到重材料需求，但还没有固定为每个 episode 都可靠的稳定政策。seed128 已从 gen243 checkpoint 继续同条件训练，专门测试稳定性而不是继续加新机制。

### seed128：送料稳定化，但 stick 供给比例成为新瓶颈

seed128 从 hardmaterial `checkpoint_gen243` 继续同条件训练。gen244–263 结果：`177` 次真实送料、`12` 次 strict completion、`35/40` 个 nonzero-delivery episodes、`357` 次入库、`433/480` survivor-episodes。相比 seed127，最重要变化是**送料行为稳定化**：最后两代四个 episode 全部有送料，last5 为 `9/10` nonzero。但 completion 在 gen259 后消失，末期常见 `2–3 stick + 2 stone` 的 near miss。

world trace 显示这不是材料稀缺：gen263 后期 loose sticks 常有 `20–39`，loose stones 也逐渐积累。更准确的瓶颈是物流比例失衡：agent 仍会送 stone/部分 stick，但缺少把剩余 stick 补齐到 `4` 的稳定决策。seed129 因此不再继续加难度，而是保持 `4 stick`、把 stone 降回 `1`，测试重木材建设能否先稳定化；`4+2` 已在 seed127 被证明可行，不需要为了难度本身反复证明。

### seed130：库存型营地的长稳态证据

seed130 回到最强的 inventoryshape `checkpoint_gen223`，不再改变奖励/材料规则，连续训练 gen224–253。结果是目前最稳定的一轮：`283` 次真实送料、`48` 次 strict completion、`57/60` 个 nonzero-delivery episodes、`513` 次入库、`628/720` survivor-episodes。last5 仍有 `47` 送料、`8` completion、`9/10` nonzero。多个 episode 双建成，gen242 ep0 三建成；直到 gen252 两个 episodes 仍各建成 1 个工地。由此可以谨慎结论：库存塑形后的 lineage 已不是短暂高光，而是相对稳定地维持“采集—入库/缓冲—补料—多人 assembly—连续建设”的营地组织链。下一步主短板转向背景小型物种持续繁荣，而不是主角建设能力本身。

### seed129：降低 stone 需求的负向结果

seed129 曾尝试把 hard-material 需求从 `4 stick + 2 stone` 调成 `4 stick + 1 stone`，希望消除 seed128 末期常见的“差一两根 stick” near miss。结果是否定的：gen264–283 只有 `87` 次真实送料、`6` 次 strict completion、`29/40` 个 nonzero-delivery episodes，last5 仅 `13` 送料 / `1` completion，最后两代甚至回到 0 送料。这说明瓶颈不是简单“stone 太多”；同时这轮又重置 archive，重新适应成本也会干扰 lineage。因此后续停止沿这条分支继续加课，改回最强库存型 lineage 做长稳态验证。

### seed131：第二轮 30 代不变环境稳态增强

seed131 从 inventorylong `checkpoint_gen251` 继续，在完全相同环境下训练 gen252–283。结果比 seed130 更强：`316` 次真实送料、`52` 次 strict completion、`58/60` 个 nonzero-delivery episodes、`618` 次入库、`700/720` survivor-episodes。最后 5 代反而增强到 `65` 次送料、`12` 次 completion、`10/10` 个 episodes 全部有送料。gen280 ep0 单 episode 建成 `4` 个 strict worksites，gen281 ep0 建成 `3` 个，gen283 ep1 仍有 completion。

这一轮把 seed130 的结论进一步加强：库存型 lineage 的组织链不是一次偶然峰值，而是在 60 代累计尺度上仍能维持并增强。行为汇总还包括 `962` 次成功砍树、`258` 次 craft、`282` 次 hunt、约 `92151` 秒的主角共在合作时间；fires 仍很少（active-fire nonzero episodes 只有 8 个），所以火堆维护不是当前强项。

当前最重要的未解决问题已经不是“主角能不能建”，而是两个：第一，主角能否开始自己选择建筑类型，而不是只执行预设 wall/shelter/storage/lookout 分布；第二，背景小型物种能否在长 episode 中持续繁荣，而不是主角营地变强、其它物种逐步衰减。seed132 因此从 `checkpoint_gen283` 启用 protagonist building-type voting，并把 action dimension 从 14 扩展到 18；这不是为了继续证明 CTM 架构，而是测试 colony organization 能否从“会执行建设”推进到“会选择营地结构”。

### seed132：建设保留但投票未学习，暴露 archive-breeding 种群填满问题

seed132 从 inventorylong2 `checkpoint_gen283` 启用 protagonist building-type voting，action dimension `14→18`。修复 checkpoint population 和 lifetime-archive elite 的 action-dim extension 后，建设行为本身没有崩：gen284–313 总计 `278` 次真实送料、`46` 次 strict completion、`52/60` 个 nonzero-delivery episodes、`567` 次入库、`642/720` survivor-episodes；last5 仍有 `41` 送料、`6` completion、`9/10` nonzero。说明新增输出和 archive 续训至少没有破坏已有营地建设链。

但这轮不是有效的“投票学习”证据。检查 `checkpoint_gen311` 发现，12 个 population genomes 和 25 个 archive genomes 的最后四个 vote 输出权重/bias 全部仍是精确的 `0`，最终 trace 中 active/completed worksites 也全部是 Wall。根因是 MAP-Elites archive breeding 的 clone 规则：当 lifetime archive 有 `25` cells、population 只有 `12` 时，前 12 个 archive elites 会塞满整个下一代，没有任何 offspring slot 执行 crossover/mutation。因此新增输出永远保持 zero-init，不可能学习。该问题也可能影响此前 QD lineage 的“继续进化”解释：archive 填满后，很多 generation 更像固定精英库的重复评估/筛选，而不是持续产生新基因组。

已做两项修正：第一，archive-breeding 只保留少量随机 elite clones（由 `elite_ratio` 控制且最多一半人口），其余 slots 由 archive parents crossover+mutation 产生；archive 本身仍保存全部 stepping-stone elites。第二，world trace 新增 `vote_wall/shelter/storage/lookout` 分布，后续可以直接判断投票是否分化。seed133 已从 seed132 `checkpoint_gen311` 继续训练，目标是在不破坏建设链的前提下观察非 Wall vote 是否出现并影响营地类型。

### seed133：修正 archive breeding 后，建筑投票开始真实分化

seed133 从 seed132 `checkpoint_gen311` 继续，使用 bounded archive-elite cloning，并新增 vote 分布 trace。gen312–343 结果：`219` 次真实送料、`34` 次 strict completion、`51/64` 个 nonzero-delivery episodes、`469` 次入库、`634/768` survivor-episodes。last5 仍有 `29` 送料、`5` completion、`7/10` nonzero。建设链比 seed132/inventorylong2 略弱，但没有因为恢复 mutation 而崩掉。

关键正向证据是 vote 输出终于不再全零：gen323 population 里 `10/12` genomes 的 vote 权重非零，bias 偏好已出现 Wall/Storage/Lookout 分化；gen343 population bias vote 分布为 Wall `5`、Shelter `6`、Storage `1`、Lookout `0`，archive 中也有 `3` 个非零 Shelter-bias elites。最终 world trace 的 episodic vote 分布同样多样化，例如 gen343 ep1 平均约 Wall `3.43` / Shelter `2.75` / Storage `2.55` / Lookout `2.60`。

最终 trace 还首次出现非 Wall active sites：gen342 ep0 末尾激活 Shelter，gen342 ep1 激活 Lookout，gen343 ep0 激活 Storage，gen343 ep1 建成 Wall 后下一个 active site 仍是 Wall。谨慎解释：这证明投票基因和营地类型都开始多样化，但还不能百分百证明每一次非 Wall activation 都由 protagonist votes 造成，因为无 protagonist 靠近时仍会 fallback 到预设类型分布。下一步 seed134 已从 gen343 checkpoint 继续，目标是观察非 Wall vote 能否进入 archive、持续影响 activation，并最终完成非 Wall buildings。

### seed135：投票覆盖建筑类型的因果证据成立

seed134 partial 只用于过渡到 activation logging；seed135 从 `checkpoint_gen355` 继续 gen356–375。20 代结果：`112` 次真实送料、`15` 次 strict completion、`35/40` 个 nonzero-delivery episodes、`280` 次入库、`358/480` survivor-episodes；last5 为 `23` 送料、`2` completion、`9/10` nonzero。建设链仍存在，但强度较 seed133 稍有下降。

关键突破是 activation-decision logging 直接排除了 fallback 解释：seed135 共记录 `52` 次 worksite activation decision，`nearby_protagonists>0` 的比例是 `52/52`，fallback 为 `0`。最终类型分布为 Wall `30`、Shelter `10`、Storage `6`、Lookout `6`；例如同一个 episode 中可出现 seeded Wall 被 `3/4/0/3` 的附近投票改选为 Shelter，或 seeded Lookout 被 `2/2/0/3` 保持为 Lookout。也就是说，protagonist 的 vote 输出不只是“产生了非零噪声”，而是已经真实参与营地类型决策。

 caveat 仍要保留：目前最后 trace 中完成的建筑仍主要是 Wall，非 Wall activation 能否稳定转成 completed Shelter/Storage/Lookout 还没有充分证据；seed136 已从 `checkpoint_gen375` 继续，专门验证“投票多样化”能否进一步变成“混合建筑落成”。

### seed137：投票驱动的 Shelter 完工证据

seed137 从 seed136 `checkpoint_gen407` 继续 gen408–439，并新增 completion-type logging。32 代结果：`149` 次真实送料、`19` 次 strict completion、`46/64` 个 nonzero-delivery episodes、`435` 次入库、`559/768` survivor-episodes；last5 为 `31` 送料、`4` completion、`10/10` nonzero。最关键的是 `19` 次 completion 的类型日志全部可归属：Wall `10`、Shelter `9`、Storage `0`、Lookout `0`。这首次证明 protagonist 投票不只是改变 activation 类型，也已经能形成真实完工的非 Wall 建筑；营地开始出现墙与庇护所混合结构。Storage/Lookout 已被激活过但尚未完工，仍是下一步目标。

### seed138：四类建筑全部出现真实完工证据

seed138 从 seed137 `checkpoint_gen439` 继续 gen440–471。32 代结果：`125` 次真实送料、`15` 次 strict completion、`42/64` 个 nonzero-delivery episodes、`448` 次入库、`580/768` survivor-episodes；last5 为 `17` 送料、`3` completion、`5/10` nonzero。建设强度比最强 inventory lineage 弱，说明投票/ mutation 恢复后仍有稳定性成本；但类型多样性取得决定性进展：`15` 次 completion 类型为 Wall `8`、Shelter `5`、Storage `1`、Lookout `1`。至此四类建筑都有真实完工证据，且这些类型是在 protagonist vote 可覆盖 activation 的体系中出现的。谨慎边界：这不是说每个营地都稳定建成四类建筑，也不是说建设效率优于预设类型 lineage；它证明的是“自选择混合营地结构”已经可达。

## 2026-12-06：火维护与混合营地初步共存（seed141）

`firechoice3_seed141` 从 mixed-building checkpoint_gen471 继续训练，要求添柴必须消耗真实物理 stick（携带或身边散落），且燃料充足时不能反复添柴刷分；archive reset，`maintain_fire=10`，run_dir `data/runs/protagonist_ctm_h256_firechoice3/20261206-090801`，代码约 `a2715f0`。

20 代（472–491）总计：657 次库存存入、222 次真实工地材料交付、43 次 strict completion、228 次成功点火/添柴、192 次 craft、398/480 survivor-episodes。最后 5 代仍保持：246 存入、85 交付、17 建成、55 次火维护、104/120 survivor。gen491 单代达到 24/24 存活、74 存入、37 交付、9 建成、11 次火维护。

解释：这第一次显示“建设营地”和“维护火源”可以在同一主角 lineage 中并存，而不是完全互相挤掉。但它是带 dense fire maintenance reward 的课程结果；是否自治必须看 seed142 的 zero-reward transfer，不能直接宣称火维护已经涌现。

## 2026-12-06：低奖励火/建设平衡（seed143-144）

seed142 zero-reward transfer 证明火维护不是纯即时奖励驱动：奖励归零后每代仍有 10–14 次成功点火/添柴；但建设链在前两代后明显衰退，暴露火维护和建设之间的材料/注意力竞争。

seed143 将 `maintain_fire` 降为 2 后，中段曾出现共存（gen506–507 分别 18/28 次交付、3/6 次建成，同时 13/11 次火维护），但末尾仍衰退。seed144 从 checkpoint_gen511 继续 20 代：总计 421 存入、154 交付、27 次 strict completion、208 次火维护、379/480 survivor-episodes；最后 10 代为 230 存入、80 交付、14 建成、113 次火维护、200/240 survivor。结论：低奖励能让火/建设共存恢复到中等强度，但尚不稳定，不能把火维护线单独视为完成；下一步应引入其它种群 reproductive connectivity，并在更繁荣生态中测试营地是否仍能保持。

## 2026-12-06：繁殖连通性 + 火/建设营地的首次整合（seed145）

seed145 从 firebalance2 `checkpoint_gen531` 恢复，整合 d2a4 已验证的 mate-seek、公平繁殖位和 pack-hunter 主动寻猎机制；`max_spawns_per_tick` 从 1 提高到 4，archive reset，run_dir `data/runs/protagonist_ctm_h256_ecoint1/20261206-095153`。整合过程中修掉三个会污染结论的问题：低能量同类挡住可繁殖配偶、pack hunter 出洞后洞穴状态不刷新、求偶移动绕过坡度减速/耗能。

20 代（532–551）总计：58 次真实工地材料交付、9 次 strict completion、260 次真实物理点火/添柴、398/480 survivor-episodes。建设强度低于此前纯营地线，但不是单向崩溃：last5 恢复到 23 次交付、4 次建成、67 次火维护、101/120 survivor；gen545/548/550/551 均有 completion。解释上，新生态压力显著改变选择环境，主角需要重新适应；火维护保留得很好，建设链出现波动但未消失。

更重要的生态证据来自 gen551 直接 trace：post-tick0 出生确实跨物种发生。ep0 为 large herbivore 11、small forager 13、pack hunter 2、omnivore 9；ep1 为 large herbivore 13、small forager 5、pack hunter 2、ambush predator 1、omnivore 8。也就是说 reproductive connectivity 不是只在单一草食物种上有效，至少草食、小型采集者、杂食者和捕食者都出现了真实繁殖事件。空间上 large herbivore/small forager 仍较分散，protagonist corner fraction 约 0.09；pack/ambush predator 仍有明显边缘/角落偏向，但这更像捕食者生态位与边界问题并存，不能简单归为全物种挤角落。

负面边界同样明确：small forager 虽有出生，final alive 在 ep0/ep1 只有 6/1；scavenger final alive 为 0/0。也就是说“能繁殖”已经成立，但“小型物种长期持续繁荣”仍未成立。下一步 seed146 从 gen551 full checkpoint 继续 20 代，测试在机制不变时多物种繁殖和营地建设能否共同稳定，而不是只出现一代。

补充对照校准：firebalance2 gen551 未启用 mate/prey-seek 的 baseline trace 本来就有 post-tick0 出生（ep0/ep1：large 5/8、small 13/10、pack 5/4、ambush 2/3、omnivore 7/7），且 baseline final small_forager alive 为 11/13，高于 seed145 的 6/1。因此 seed145 不能声称 mate/prey-seek 已经提高繁殖或持续性；更准确的结论是“整合后繁殖链仍存在，但 pack-hunter 主动寻猎在 200m 小地图中可能过强，捕食压力压过了繁殖补偿”。这也给出下一个机制假设：110m prey-seek sense radius 是按更大世界验证的，在 200m 世界里接近全图感知，需要按世界尺度下调或配置化。

## 2026-12-06：生态连续性与 scaled prey-seek（seed146-147）

seed146 从 seed145 `checkpoint_gen551` 继续 20 代，机制不变。结果：122 次真实送料、21 次 strict completion、263 次火维护、383/480 survivor-episodes；last5 为 25 送料、4 建成、62 火维护。相比 seed145（58/9）明显恢复，说明主角营地能适应新的多物种生态压力。gen571 仍有多物种 post-tick0 出生，但 small_forager final alive 只有 3/5，持续性未解决。

seed147 从 `checkpoint_gen571` 继续，把 pack-hunter prey-seek radius 从 110m 下调到 45m，因为 110m 在 200m 小地图里接近全图感知。20 代结果：128 次真实送料、23 次 strict completion、288 次火维护、371/480 survivor-episodes；last5 为 35 送料、5 建成、59 火维护。gen591 small_forager 出生增加到 ep0/ep1 的 9/11，但 final alive 仍只有 1/4；large herbivore 仍稳定，pack hunter 达到 7/8。结论：缩小寻猎半径没有解决小型物种持续性，瓶颈不只是 predator 全图感知，可能还包括小型物种能量/寿命/避难机制不足或捕食者密度过高。下一轮应优先整合/验证 refuge 或 species-specific survival balance，而不是继续只调 prey-seek 半径。
