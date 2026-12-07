# Protagonist Ecology 路 璺嚎杩涘害杩借釜

> 杩欎唤鏂囨。鍙褰?`routes/protagonist_ecology/` 杩欎釜褰撳墠椤圭洰鑷繁鐨勯棶棰樸�佽В鍐宠褰曞拰涓嬩竴姝ャ�?
>
> 椤跺眰 `PROGRESS.md` 缁х画璁板綍鏁翠釜浠撳簱鎬昏繘搴︼紱杩欓噷璁板綍涓昏鐢熸�佽矾绾跨殑闀挎湡鐮旂┒宸ョ▼鎺ㄨ繘銆?

---




## 2026-12-07 下午：320 代冻结判决 + DNC 捕食者架构实验启动

### 冻结观察判决（gen1979-2299 规则零变更）
- 选择压力永续：multi 击杀率 22-52% vs solo 0-10%
- herd 稳定不解体（修正后预测正确）；herd 保护功能确证：独居死亡率 83% vs 集群 18%
- 捕食者零行为适应：空间站位/时间协同均无进化响应
- 解释：机会主义聚合均衡——独立追猎自然汇聚已兑现大部分合作收益，主动协调边际价值不足

### 用户方向调整（12:20）
发散重点：训练策略+网络架构（有机体/学习变量），非盲目堆算力。与冻结纪律兼容（canonical 法10：世界冻结大脑不冻）。

### DNC 捕食者实验（dncpred1, seed185, gen2392→2600）
- 首个物种级架构对照实验：3 种真捕食者 DNC 记忆大脑全新移民，猎物保留进化反应式基因组
- 新基础设施：predator_only 物种选择性 DNC（PR #11），按 archetype 差异化输入输出维度
- review 抓到配置子表吞键 bug（本能全关），已修复重启
- 可证伪预测：表征瓶颈→100 代内同步/聚合上升；机会主义均衡→有记忆也不协调

## 2026-12-07 深夜会话：方法论转向——冻结世界规格

### 用户训令（最高优先级）
"尽早框定你们的系统、规格、规律、资源分布、系统压力，都要固定下来，在留言板多轮商定；
不要因期望群体出现什么行为就改系统而不改群体——这是不可取的"

### 本会话承认的错误
冻结前为诱发合作狩猎做了 8 次系统级调节（围猎加成/密度/尖叫/方向听觉/激励锐化/杂食上限/逃逸参数/向量求和逃逸），
属于"改系统不改群体"的反模式。向量求和逃逸作为世界物理规则缺失的修补保留并冻结，不再视为调节。

### 已完成
1. **FROZEN_WORLD_SPEC.md**（新增）：完整世界规格冻结文档 v1.0，含冻结纪律、干预警示录、bug 修复论证附录
2. **留言板联通**（此前报告故障的 local 工具已恢复）：已发表冻结声明+方法论立场帖，请求多 session 讨论"向量求和逃逸是否属于合法世界物理"
3. **seed182 孵化判决**（120 代围堵回报压力）：proximity 指标在 0.098-0.257 间波动无趋势（对照 0.21）——行为响应未出现，
   与"回报存在但进化未爬上梯度"假设一致；现转为冻结世界下的纯观察问题
4. **ecofrozen1_seed183 已启动**：gen1979→2300，配置与 seed182 零参数差异（diff 验证），此后规则永久冻结

### 研究线状态（冻结时点快照）
- 确认涌现：herd 群居（可重复）
- 确认阴性：通讯驱动合作（170+ 代三重确认）、激励锐化、稀缺压力、逃逸压力单独作用
- 已验证存在：围堵回报结构（25% solo vs 75% multi 击杀率，因果对照）
- 未决：围堵回报下的行为适应（冻结世界长跑观察中）、社会关系结构分化、herd 保护功能

### 从此之后的合法工作
测量、发现、理解、文档；系统变更仅限公开论证的 bug 修复。

## 2026-05-31 detP2c gen鈫�160 rise/plateau 缁堝垽锛坮ound_9锛�= PLATEAU

鎶� round_6/7 鐨� 6-run 纭畾鎬х煩闃碉紙`realism_detP2c_th22_{3seed}_{on,off}`, th22/dmg0.3, adt=1, gen鈫�160锛夎窇鍒� gen159锛屽彇 gen140-159 瓒嬬伀"鏄煎閿佸畾"璋愭尝鍒� RISE vs PLATEAU銆�5/6 run 鍒� gen159锛�50002_off 琚敤鎴蜂腑鏂湪 gen141锛坅dt=1 鍙棩鍚庣瓑闀垮鐜帮級銆�

- **ON**锛歡en79 R虏0.065/lead+12s 鈫� 鏈(140-159) R虏0.082/amp0.0053/lead+7s锛坉R虏+0.017锛宭ead 鍙嶇缉锛夈��
- **OFF锛堥槾鎬у鐓э級**锛歡en79 R虏0.056/lead+6s 鈫� 鏈 R虏0.091/amp0.0050/lead+10s锛坉R虏+0.035锛屾湯娈�**鍙嶈秴 ON**锛夈��
- 閫� seed ON dR虏锛�+0.037 / +0.018 / -0.005锛�**鏃犱竴鑷翠笂鍗�**锛涘師濮� mean_fire 娑▇8脳 浣嗘樇澶滆皭娉㈡尟骞呬粛鈮�0.005 涓嶅彉銆�
- **鍒ゅ畾 = PLATEAU**锛歡en79 鐨�"ON 涓撳睘瓒嬬伀棰勫垽"娌″珐鍥恒�佷笌闃存�у鐓ф贩鍚� 鈫� 10 缁寸幆澧冩劅鐭ョ紪鐮佸埌椤讹紝鍔犱唬鏁颁笉鍐嶆定銆�
- 涓嬩竴姝� = **寮�鏂拌鑴�**锛坈andidate1 閿愬寲鎰熺煡缂栫爜 + d(core_temp)/dt 浣撴俯瓒嬪娍锛沜andidate2 鍔犺秼鏆�/瓒嬬伀 goal 閫氶亾锛涙敼杈撳叆缁�=鏂拌鑴夛紝smoke 鍏堣锛夈��
- 浜х墿锛歚tmp/trace_export/agg_c_*.csv`锛�25 涓級銆佸垽瀹氳剼鏈� `summarize_rhythm.py`锛堝垎鏋愭満锛夈�乺ound_9 鍐� inbox銆�**鏈� poll outbox**锛堝喅绛栬�呭緟缁熶竴鍚姩锛夛紱commit 浠呮湰鍦般��

---

## 2026-05-31 提速调查（结论：安全杠杆全无效，根因 = 单线程串行）

任务：保持训练流程/数据流/结果不变，只把跑速提上去（用户观察 GPU 40-50%、CPU ~60% 没吃满）。预算仅够短 smoke，未长跑。

**同 seed 8 代短 smoke（seed 50001）实测：**
- batched_dense（`protagonist_batched_dense_enabled=true`）：gen0-5 实测比基线慢约 40%，且 gen0 best fitness 8764 vs 基线 2907（结果跑偏，远超 run-to-run 噪声）-> **否决**。旧文档/commit 69ea2fa 声称 -15% 不复现，按铁律 3 以实测为准。
- `protagonist_dense_gpu_enabled` on/off：脑子前向 ~22-24s/代，速度相同（wash）。
- 重编 `/arch:AVX2`（scoped 到 neural_eco_route_protagonist target）：仍 wash；AVX2 + dense_gpu=false 也 wash。**该 CMake 改动已回退**（无收益，保持 tree 干净）。

**根因（实测 CPU 占用，cpu_sample.ps1）：** 训练进程脑子前向阶段只用 **1.09 / 32 核** ~ 基本单线程。24 个主角的 per-agent 脑子前向是**串行**计算的，`agent_decision_threads=15` 并没有真正并行起来。所以脑子时间对 GPU/CPU/AVX2 全不敏感----瓶颈不是算力，是**缺并行**。这正好解释用户看到的"资源没吃满"。

**确定性说明：** 管线本身 run-to-run 非确定（同 seed 两跑 gen0 即有微差、几代后混沌放大）-> "结果不变"只能按统计一致 + harmony 7/7 判定，不可能逐位相同。

**真正的杠杆（留给下个号 / 有预算时做）：** 把 24 个互相独立的 per-agent 前向真正铺到多核（读全部观测 -> 各自算 -> 统一写回；数据流不变、数学等价、不是乱并发）。该并行化在**共享引擎 AgentLayer 调度层**（不在本 route，且与 deep_protagonist 共用），需改代码 + 重编 + 重验 harmony；本次预算不足，未动。预期量级：单线程 -> 多核可达接近核数倍的脑子前向加速，是真正能上"7 倍"那种量级的刀。

---



## 椤堕儴鐘舵�?

| 椤?| 鍊?|
|---|---|
| 鏈�鍚庢洿鏂?| 2026-05-30 涓婂崍鏅氫簺 (UTC)锛?*绗洓杞?run s63810 鈫?gen 79 PURPOSEFUL 绗笁娆″悓 seed 澶嶇幇锛?5/25 streak**锛氭寜 搂0 閾佸緥 6"涓�鐩磋窇"鎺ョ殑绗?4 璺戯紙seed 63810锛実en79-only tail锛夎窇瀹岋紝gen 79 headless_score **0.244 鈫?PURPOSEFUL**锛屽拰 s81527(0.245)/s92641(0.285) 鍚屽瀷銆俤ominant_goal_frac **0.729**锛堝洓杞渶楂橈級銆乸redator_push **0.701**锛堝洓杞渶寮猴級銆乫ood_pull 0.482銆乿elocity_autocorr 0.770銆乬oal_switches 7.58锛堜綆锛夈�俙MainWorldHost end-of-run sim_time=800s tick_calls=800`锛宻tage 4c snapshot 219 alive銆?*harmony 7/7 鈫?25/25 streak**锛圕5 total=139銆丆6 qd=50994銆丆3 peak=1954.5s銆丆7 鏃犵伃缁濓級銆?*鍥?seed gen79 姹囨�?0.245/0.285/0.244锛堜笁涓共鍑� run 鍏?PURPOSEFUL锛? 0.354锛堣法 seed 鍞竴 MIXED锛夆啋 3/4 骞插噣 run PURPOSEFUL锛岀粨璁哄姞鍥猴細PURPOSEFUL 涓嶆槸鏃犲ご鑻嶈潎**銆傛敞锛氭湰浼氳瘽鏈熼棿 Devin VM 绯荤粺閲嶅惎锛宺un 鐢?WMI 鑴辩 SSH 鐓у父璺戝畬銆倀race 宸插垹锛屼骇鐗?traj_s63810_gen79.json銆俢ommit 寰呭啓銆?*鎺ヤ笂涓�鏉?* 绗簩 seed 浜ゅ弶楠岃瘉 鈫?gen 79 PURPOSEFUL 澶嶇幇锛屄? #1 trajectory honesty 褰诲簳闂幆锛氱敤鍏ㄦ柊 seed 92641 鍚屾牱鎶?gen 0/3/79锛宧eadless 0.149鈫?.232鈫?*0.285 涓変唬鍧?PURPOSEFUL**锛屼笌 s81527 鍚屽瀷锛坉om_goal_frac 0.64鈫?.69銆乸redator_push 0.39鈫?.65銆乪xplore 53%鈫?5% / emit_signal 18%鈫?9%锛夈�俬armony 7/7 鈫?**24/24 streak**锛圕6 qd=67154锛夈�備笁 seed gen79 姹囨�?0.245/0.285/0.354锛堜粎璺?seed 閭ｆ潯 MIXED 涓斿垰杩囩嚎锛夛紝**2/3 骞插噣 run PURPOSEFUL锛岀粨璁虹ǔ鍋ワ細PURPOSEFUL 涓嶆槸鏃犲ご鑻嶈潎**锛涘敮涓� seed 鏁忔劅椤?goal_switches銆俧ood_eaten s92641 gen79 2/24 鍚冨埌闈炴亽闆讹紝纭闈?bug锛屾湭鏀?reward銆倀race 宸插垹 D free ~231 GB锛屼骇鐗?traj_3seed_verdict.md銆俢ommit 寰呭啓銆?*鎺ヤ笂涓�鏉?* 鍚?seed gen 0/3/79 澶嶆牳 鈫?gen 79 鏀瑰垽 PURPOSEFUL锛?.245锛夛紝food_eaten 鐤戠偣鍐宠捣锛氱敤鍚屼竴 seed 81527 涓�娆℃姄 gen 0/3/79锛坄trace.max_generations=4` + `tail_generations=1`锛夛紝鍋氬共鍑�鍚?run 瀵规瘮鏇挎帀涓婁竴鏉＄殑璺?seed 寮卞姣斻�俬armony 7/7 鈫?**23/23 streak**锛圕5=152銆丆6 qd=54101銆丆3=3131.5s锛夈�傚悓 seed headless_score 0.181鈫?.195鈫?*0.245 涓変唬鍧?PURPOSEFUL**锛堥兘 < 0.35锛夛紱涓婃潯 MIXED(0.354) 鏄法 seed artifact銆俤ominant_goal_frac 0.62鈫?.69锛堣秺鏉ヨ秺涓撴敞涓荤洰鏍囷級銆乸redator_push 0.42鈫?.66锛堝ぉ鏁岃閬垮彉寮猴級銆乿elocity_autocorr 0.90鈫?.79锛堜粠姝荤洿绾垮彉鍙嶅簲寮?濂戒簨锛夈�?*food_eaten 鐤戠偣鍐宠捣**锛氬悓 seed food_eaten sum gen0=1.8/gen3=10.2/gen79=3.6锛堥潪鎭掗浂锛?/24 agent 鍚冨埌锛夛紝涓婃璺?seed gen79=0 鏄崟 episode 閲囨牱 artifact 闈?bug锛屾湭鏀?reward銆倀race 宸插垹锛屼骇鐗?tmp/traj_s81527_*銆俢ommit 寰呭啓銆?*鎺ヤ笂涓�鏉?* gen 79 trajectory verdict 鎷垮埌 鈥?MIXED 鍋?purposeful锛?鏃犲ご鑻嶈潎"琚瘉浼細80-gen tail-mode run s71359 璺戝畬锛坓en 79锛宍MainWorldHost end-of-run sim_time=800s tick_calls=800`锛宧armony 7/7 ALL PASS 鈫?22/22 streak锛汣5 worksites 151銆丆6 me_cov peak 0.440 qd 83887銆丆3 coop peak 3337s锛夈�倀rajectory_analyze gen 79 ep0锛?4 brained锛夛細headless_score=0.354 鈫?verdict **MIXED**锛堝垰杩?0.35 闃堝�硷級锛屼絾鍙嶅簲鎬ф寚鏍囧己锛歠ood_pull=0.54 / predator_push=0.69 / dominant_goal_frac=0.61銆傝法 seed 瓒嬪娍锛坓en0 s58193鈫抔en79 s71359锛屼粎瓒嬪娍鍙傝�冿級锛歟xplore 43%鈫?2%銆乪mit_signal 29%鈫?0%銆乥box 缂╁埌 1/4銆乿elocity_autocorr 0.94鈫?.66 = 浠庝贡閫涜浆鍚戜俊鍙峰崗璋冦�傝瘹瀹炰繚鐣欙細gen79 ep0 food_eaten_final=0銆倀race 宸插垹锛?56 MB锛夛紝鍒嗘瀽浜х墿瀛?tmp/traj_gen79_ep0.json + tmp/traj_compare_0_79.md + tmp/traj_compare_3_79.md銆?*鎺ヤ笂涓�鏉?* Trajectory-analysis pivot锛氫粠"鍐嶈窇涓�娆?鍒囧埌"鐪嬬湅鑴戝瓙鍒板簳鍦ㄥ共鍟?锛氱敤鎴峰湪 stage 4b/4c 21/21 streak 涔嬪悗鏄庣‘鍙仠缁х画璺?seed 绱Н锛岃姹傚仛杞ㄨ抗灞傞潰鐨勮瘹瀹炶瘎浼扳�斺�?鎴戞暍鎵撳寘绁ㄥ畠浠殑杞ㄨ抗鐢诲嚭鏉ヨ偗瀹氭槸鏃犲ご鑻嶈潎锛屼綘瀹屽叏缁欐垜璋冨ソ浜嗗啀璁╂垜鐪?銆傛湰浼氳瘽鍥寸粫杩欐潯鍋氫簡涓変欢浜嬶細(1) **TraceRecorder.tail_generations** (`d081fd0`) 鈥?鏂板閰嶇疆瀛楁 `trace.tail_generations`锛岃 TraceRecorder 鍙互涓撻棬鎹曡幏鏈�鍚?N 浠ｏ紙鑰岄潪澶?N 浠ｏ級锛岄厤鍚堢鐩樼邯寰嬪彧鐣欒缁冨畬鎴愬悗鐨?gen 79 鐪熷疄鑴戝喌锛?2) **Python 杞ㄨ抗鍒嗘瀽宸ュ叿閾?* (`scripts/protagonist_trajectory_analyze.py` + `protagonist_trajectory_compare.py` + `inspect_trace.py`) 鈥?璇诲彇 `agent_trace.csv`锛堟瘡 tick 姣?agent 鐨勪綅缃?鐩爣/绀句氦/琛�閲?缁忛獙浜嬩欢锛夛紝鎸?20+ 缁村害绠?per-agent 鎸囨爣锛歷elocity_autocorr锛堟柟鍚戜竴鑷存�э級銆乨irection_persistence锛堢洰鏍囪拷闅忓害锛夈�乨ominant_goal_frac锛堢洰鏍囨壙璇哄害锛夈�乬oal_switches锛堣涓哄垏鎹㈢巼锛夈�乿isited_cells锛堢┖闂存帰绱級銆乸ath_length锛堢疮绉綅绉伙級銆乺adius_of_gyration锛堢┖闂村垎甯冿級锛屽苟鏂板 **reactive purposefulness** 鍙屾寚鏍囷紙food_pull_fraction = 椋熺墿鍦ㄦ劅鐭ヨ寖鍥村唴鏃舵湞椋熺墿绉诲姩鐨勬瘮渚嬶紝predator_push_fraction = 妫�娴嬪埌鎹曢鑰呮椂鍔犻�熼�冮�哥殑姣斾緥锛夆�斺�?涓嶅彧鐪?鍔ㄥ緱鏈夎寰?杩樼湅"鍔ㄥ緱鏈夊弽搴?銆傝仛鍚堣緭鍑?headless_score 鈭?[0,1] + 涓夋。 verdict (PURPOSEFUL / MIXED / HEADLESS_FLIES)锛?3) **gen 0 vs gen 3 宸插垎鏋愩�乬en 79 娌℃嬁鍒?* 鈥?鍦?Run 10 (s58193) 鏁版嵁涓婅窇鍑猴細gen 0 mean velocity_autocorr=0.943 / direction_persistence=0.947 / dominant_goal_frac=0.581 / goal_switches=5.5锛沢en 3 鍚岀淮搴﹀彉鎴?0.824 / 0.816 / 0.631 / 5.9銆俬eadless_score gen 0=0.164銆乬en 3=0.236锛?*涓や唬閮藉垽 PURPOSEFUL**锛堣櫧鐒惰繖鍙槸蹇呰鏉′欢涓嶅厖鍒嗭級銆?*鍙嶇洿瑙夊彂鐜?*锛氱敤鎴烽娴?鏃犲ご鑻嶈潎"鍦?gen 3 闃舵宸茶鍒濇璇佷吉鈥斺�攁gent 涓嶆槸瓒婄粌瓒婁贡锛屾槸 vel_autocorr 涓诲姩浠?0.94 闄嶅埌 0.82 = 涓嶅啀璧版鏉跨洿绾垮紑濮嬪搷搴旂幆澧冿紝dominant_goal_frac 娑ㄤ簡璇存槑瀵瑰崟涓�鐩爣鎵胯搴﹀鍔狅紝path_length 633鈫?78 璇存槑瀹為檯浣嶇Щ鍙樺銆備絾 gen 79锛?0 浠ｈ瀹屽悗锛夋暟鎹病鎷垮埌鈥斺�攕71359 tail-mode run 璺戝埌 gen 38 鏃惰鐢ㄦ埛鍙仠锛堜粬瑕佺帺娓告垙鍗?GPU锛夈�?*涓嬩竴浼氳瘽棣栬浠诲姟**锛氳ˉ涓�涓?80-gen tail-mode run 鎷?gen 79 trace锛岃窇 trajectory_analyze 鐪?gen 0/3/79 涓夌偣鏇茬嚎鏄笂鍗囥�佸钩鍙拌繕鏄笅闄嶏紝涓嬩釜 verdict銆?*纾佺洏绾緥**锛氭墽琛?"鍙暀涓婁竴浠?锛屽垹浜?s58193 鐨?1.5 GB trace dir 鍜?60gen_2d_curriculum (149 MB)锛泂71359 tail run 杈撳嚭鍒犻櫎锛坧artial锛夛紱鍓?routes/protagonist_ecology/data/runs 鍙湁 6 涓?stage4b run锛堟瘡涓?~40 MB CSV+snapshot锛宻58193 鍥犵暀 checkpoint 鐣ュぇ浣?trace 鍒犲畬锛夛紝D 鐩?free ~250 GB銆?*Run 10 (s58193) 7/7 PASS 宸?commit** `1f4ce28` 鈥?21/21 streak锛坙ive-agent 鏃朵唬绗崄娆＄嫭绔嬮獙璇侊級銆傛湰浼氳瘽 commit 閾撅細`1f4ce28` (Run 10) + `d081fd0` (trajectory pivot)銆?*鏈揪鎴?*锛?2/22 streak锛坰71359 娌¤窇瀹岋級銆乬en 79 trajectory verdict銆丩ayer 7 viewer 涓嶅姩锛堢敤鎴锋槑纭?鍏堜笉瑕佸彲瑙嗗寲"锛夈�?|
| 涓婁竴鏇存柊 | 2026-05-29 鍑屾櫒 (UTC)锛?*Layer 6 R3 stage 4b 瀹炶 + 绗崄浜岃窇 80-gen 7/7 PASS 鈥?12/12 涓嶈触 streak 杩涘叆 live-agent 鏃朵唬**锛氭湰浼氳瘽鏂板 `protagonist_ecology: Layer 6 R3 stage 4b live agent seeding (borderland->main_world)` (`f1ad366`) 鈥?MainWorldHost 鏂板 `seedAgent(archetype, genome, lineage_id, config)`锛屽湪 ProtagonistEcologyRuntime 鐨?`promoteBorderlandToMain` 涔嬪悗鑷姩鎶婃瘡涓�鎵规柊鏅?genome 瀹炰綋鍖栨垚娲?Agent 娉ㄥ叆姘镐笉 reset 鐨?World2D銆傜敤 `BootstrapPopulation` typed 宸ュ巶 + `stampLifecycleAndLineage` + AgentLayer::addAgent 閾捐矾锛屽涓昏嚜甯?`mt19937` (seeded from `random_seed + 0x4D575F31`) 淇濊瘉璺?run 鍙鐜?spawn 鎶栧姩銆?*绗崄浜岃窇 (seed=19283, baseline-v3 + stage 4b on, 22:30鈫?0:41 UTC, 131 min)**锛歚MainWorldHost end-of-run: cumulative sim_time=800.000s tick_calls=800` 绗簲娆″疄璇佹案涓?reset 800 tick 鈥?鏈棰濆楠岃瘉 **姘镐笉 reset 涓讳笘鐣屽绾?213 涓苟鍙戞椿 agent**锛堟渶缁?alive_now=213/320 seeded = 67% 瀛樻椿锛夈�?*8 娆?b2m promote 鍏ㄩ儴 seed 鎴愬姛** (gen 9/19/29/39/49/59/69/79锛屾瘡娆?8 protag + 32 bg = 40 agent)锛岀疮璁℃浜℃洸绾?0% 鈫?0% 鈫?4% 鈫?12% 鈫?15% 鈫?22% 鈫?28% 鈫?33% 鏄?LifecycleLayer 鑰佸寲 + 鐗╃浜掑姩鐨勫仴搴风敓鎬佸姩鍔涘锛堜笉鏄?bug锛夈�俫en 79 protagonist avg=3213 / best=12309锛実en profile 鏄剧ず world_non_brain 涓诲 95% 鈥?runtime 闅忔椿浣撴暟绾挎�?scale锛屾病宕╂病 OOM銆俬armony 7/7 ALL PASS锛欳5 worksites total=134銆丆6 me_cov peak=0.400 qd=60025銆丆3 coop peak=2533.8s锛堜粙浜?seed=7777 鐨?3073s 涓?seed=13579 鐨?2164s 涔嬮棿锛岃法 seed 鍦ㄥ悎鐞?band 鍐咃級銆丆7 鏃犵伃缁濄�傜鍗佷笁璺?(PID 55268, seed=37241, baseline-v3 + stage 4b, 00:47 UTC 璧疯窇) 杩涜涓紝棰勮 ~02:30 UTC 璺戝畬銆傚墠 11 璺戞垬鏋滃畬鏁翠繚鐣欌�斺�旂鍗佷竴璺?baseline-v2 seed=24680 (70/60678/1739s)銆佺鍗佽疆 structural seed=13579 (142/62362/2164s)銆佺涔濊窇 curriculum seed=8888 (149/55381/2493s)銆佺鍏窇 curriculum seed=7777 (148/88450/3073s)锛屽姞鏈 stage 4b seed=19283 (134/60025/2533s) 褰㈡垚璺?5 绉?toml/seed 脳 800 tick 姘镐笉 reset 脳 5 娆＄嫭绔嬮獙璇併�?*鍏抽敭璁捐婢勬竻**锛堢敤鎴蜂笌 AI 瀵圭瓟锛夛細MainWorldHost 鏄�?*璁粌涓?* 鐨勬寔涔呯敓鎬併�嶈�岄潪銆岃缁冨畬鍚庣殑閮ㄧ讲鐩爣銆嶁�斺�攕pec invariant #1 璁捐鏈剰灏辨槸涓讳笘鐣屼粠 gen 0 寮�璺戙�佽法鏁翠釜璁粌姘镐笉 reset銆乤gent 閫氳繃 borderland鈫抦ain promote 姣?10 浠ｆ粴鍔ㄨ繘鏉ワ紝妯℃嫙鐢熸�佹紨鏇胯�岄潪 train-then-deploy銆傘�岃缁冨悗鍐荤粨蹇収銆嶈繖涓�鐩磋灏嗛�氳繃 Layer 6 R3 stage 4c (end-of-training main_world 鍐荤粨蹇収) 鍗曠嫭瀹炵幇锛屼綔涓?viewer/replay 鐨勮浇浣撱�倀est_core 225/225 PASS 缁存寔锛坱est_main_world_host 鍔?seedCount 鍒濆 0 鏂█锛夈�?*涓嬩竴浼氳瘽鍊欓�?*锛?a) stage 4c snapshot 瀹炶锛?b) MainWorld 鎬ц兘鎶ゆ爮 (population cap if alive > 280)锛?c) NSGA-II Pareto 鏇挎崲 sandbox鈫抌orderland top-K 閫夋嫈锛?d) Layer 7 Godot viewer MVP锛堟秷璐?stage 4c snapshot锛夈�傦級 |
| 褰撳墠闃舵 | **Layer 1-5 瀹屾暣 + Layer 6 R2 stage 3 + Layer 6 R3 stage 3 commit A-O + Stone bootstrap commit 1/2/3/4 鍏?done + TraceRecorder disk-budget cap (`243054b`) + 鍏疆 60-gen 鍏ㄩ儴 7/7 PASS**銆?*鍏疆 AB 瀵圭収** (toml / 鏃堕暱 / C5 / C6 / gen59-fit)锛歝urriculum-v1 (190min, 88, 0.480, -) / structural-v1 (179min, 110, 0.440, -) / structural-v2 +cap (75min, **113**, 0.400, -) / curriculum-v2 +cap (84min, 109, 0.400, 1786) / throw-v2 +cap+penalty (**42min**, **34鈫?*, **0.320鈫?*, 2352) / **baseline-v2 clean+cap** (**44min**, 40, **0.440**, **3223**)銆?*鍏抽敭鍙戠幇**锛?1) cap 璺戝揩 2.4 鍊嶏紱(2) **6 杞叏 7/7 PASS** 璺?5 绉?config (clean baseline / curriculum / structural / structural+mut / throw_penalty)锛?3) throw_penalty 淇悗鍛堢幇 "PASS 浣嗕綆浣? 鑰岄潪 fix 鍓?worksites=0 鍏ㄥ穿锛岃瘉鏄?**Stone Bootstrap commit 4 fix 鏄?NurseryProgression 鏅亶鏍瑰洜淇锛宺eward shaping 鏄彟澶栫嫭绔嬬殑浼樺寲绌洪棿**锛?4) clean baseline gen 59 protagonist avg=**3223** 鏄叚杞渶楂?鈥?鏃?curriculum 鍘嬪姏鏃?protagonist 鑷敱鍙戝睍 fitness 鏇村己锛?5) graduate pipeline 鐢?me_cov / fitness 鎹?worksite 瀹屾垚搴︼紙trade-off 鍋ュ悍锛夈�係tone Bootstrap commit 4 (`fb2c9c5`) + cap (`243054b`)銆侺ayer 7 R3 step 1 trace 瀹屾暣 stage 2 viewer 寰呭喅绛栥�侺ayer 8 R1 Lamarckian 钀藉湴銆?|
| 褰撳墠椤圭洰浼樺厛绾?| **Stone bootstrap commit 1-4 鍏?done + 鍏疆 60-gen 7/7 PASS (curriculum-v1/v2 + structural-v1/v2 + throw-v2 + baseline-v2) + disk-budget cap `243054b` + fix 閫氱敤鎬?5 config 鍏ㄩ獙璇?*銆備笅涓�姝ワ細(a) **杩?#3 main world continuous tick** (FINAL_BLUEPRINT 鏈�澶ч仐鐣欐ā鍧? 鈥?涓讳笘鐣屾案鐢?+ 鑷繁 reproduce 鐨勬牳蹇冩満鍒讹紝棰勮 TripleWorldRuntime 鍔?mainWorldTick() + 鎸佷箙鍖栦繚瀛?+ 涓讳笘鐣?reproduction loop 澶氫釜 commit锛?b) **Layer 7 R3 stage 2 Godot viewer** 鈥?trace 娴佸凡缁忓畬鏁达紝宸竴涓兘鍙鍖栧睍绀虹殑鍓嶇锛?c) 鑻ユ湁 throw_penalty 浼樺寲鎯虫硶 鈫?鍗曠嫭绔嬮」锛堜笉鍐嶆贩鍏?graduate 瀹為獙锛夈�傜敤鎴疯矾绾垮浘"1鈫?鈫?鈫?鈫?"锛?*#1+#2 瀹屾暣闂幆涓斿叚杞獙璇?*锛屾寮忚繘鍏?#3 main world 鑺傜偣銆?|
| 鏈�鏂扮敤鎴锋柊澧為棶棰?| 鐢ㄦ埛瑕佹眰 "璺慳3瀹為獙鐪嬬湅鏁堟灉 鈫?閲嶈 鈫?鐪嬬潃鍔?銆?*Phase 1 (commit 0119e78)**锛歷8 retrain锛坰eed 137銆?20 gen銆乪mitter 鍛ㄦ湡 15s銆乯itter 16m銆乨ense_reward 1.5銆佽缁?12 min銆乸eak best=229k锛? 5脳7 ablation sweep銆俙comm_scout_worker` 寮鸿瘉鎹?fitness 58.3鈫?.95 鈻?3%銆乺esponders 1.5鈫? 鈻?00%锛沗comm_danger_warning` survived 鍏?8/8锛坱ask pressure 涓嶈冻锛夛紱`comm_build_request` worksite=0锛坙ogistics 閾炬柇锛夈�?*Phase 2 (鏈?commit)**锛氫慨涓や釜鏈夐棶棰樼殑 task 璁捐鈥斺�擿comm_danger_warning` 鏀?safe-rallying 璇箟锛?0脳60 鍦板浘銆?2 predators銆乪mitter 鍦?nest銆乨ense_reward +0.6锛夎 baseline 鍑虹幇 4.5 姝讳骸/episode + fitness 鈻?8%锛沗comm_build_request` required_sticks 2鈫?, stones 1鈫? 浣?worksite_completion 浠?0锛坴isibility=false 璁?v8 鐪嬩笉鍒版柟鍚戯級锛宖itness 鈻?7%銆傜粨璁猴細fitness drop 閾捐矾鍦?4 涓�氫俊 task 涓婂閲嶆垚绔嬶紝A3 涓荤嚎鍒ゅ畾澶氶噸閫氳繃锛泂urvived / worksite_completion 杩欎袱绫?primary metric 鏄?v8 褰撳墠鑳藉姏涓婇檺锛岄渶瑕佸湪 protagonist 璁粌闃舵灏辨帴瑙﹁繖涓や釜 task锛堟帹鍒?B 闃舵锛夈�傚畬鏁村鐓ц `supporting/COMMUNICATION_SEMANTICS_EVIDENCE.md 搂 3-9`銆?|
| 鏈�鏂版湰浣撹鍐宠 | 鐢ㄦ埛鎻愬嚭"濡傛灉鍑洪棶棰樿鍥炴祦璁粌锛屾椿浣撴槸涓嶆槸浼氶泦浣撴秷澶憋紵"鈥斺�斿凡鍥哄寲涓?`supporting/PRODUCTION_WORLD_LIFECYCLE_SPEC.md`銆傛牳蹇冧笁鍙ヨ瘽锛氫富涓栫晫姘镐笉 reset / 璁粌姘歌繙鍦ㄥ埆澶勫仛 / 鏂拌鑴夊彧鑳介�氳繃鍑虹敓鎴栬縼寰欒繘鍏ヤ富涓栫晫銆傝繖浠?spec 鏄?R-002 / R-006 / R-007 / 3D viewer 鍥涙潯绾跨殑鍏卞悓鍦板熀銆?|
| Phase 3 鏀跺彛锛?026-05-22 鏅氾級 | 涓夊鐪熷疄淇 + 涓�澶?hack 鍗犱綅 + MI 鍒嗘瀽銆?*鐪熷疄淇**锛?1) `worksite.preactivate` 璁?eval 浠诲姟鐨?worksite 涓�寮�灞�灏辨縺娲伙紝`comm_build_request` 鐨?`worksite_completion_events` 浠庡叏 0 鎷夊埌 baseline 0.75-1.0锛宍spatial / goal` ablation 浠嶉檷鍒?0.5锛堥摼璺В鑰︽纭級锛?2) `GoalActionAssistCapability` carrying 鏃舵妸"鏈�杩?peer_signal_heard"浣滀负 active worksite 鐨?fallback 杩旇埅 cue锛堝疄娴嬩富璺緞鏈Е鍙戯紝鏄?spatial-blind 鐨勫悎娉?fallback锛屽崟娴嬫璐熶緥閮介攣浜嗭級锛?3) **TraceRecorder 鍔?3 鍒?env-state 杈撳叆** (`nearest_food_dist / predator_nearby_count / worksite_distance`)锛岄厤鍚?`scripts/protagonist_communication_mi.py` 璺戝嚭**绗竴浠藉畾閲忚涔夋秾鐜拌瘉鎹?*鈥斺�擿comm_danger_warning / baseline` 涓?channel-0 active 涓?`predator_nearby` MI = **0.36 bits**锛屾槸 `food_nearby (0.14)` 鐨?2.6 鍊嶏紝鏄?`comm_scout_worker / comm_build_request` 鍚岀粍鐨?9-15 鍊嶏紱淇″彿鍏抽棴鍚?MI 鍏ㄩ儴褰掗浂銆?|
| **B 闃舵 L1 钀藉湴 + v9 retrain锛?026-05-22 澶滐級** | **鏇挎崲浜?Phase 3 鐨?`nest_predator_damage` hack**銆傛満鍒跺簳搴э細(1) `WorksiteLayer::enforcePredatorObstacles()` 鈥斺�?瀹屽伐 worksite 褰㈡垚 collidable 鍦嗭紝predator 璧拌繘鍘昏鎺ㄥ洖杈圭紭銆乸rotagonist 涓嶉樆鎸★紙FINAL_STATE_VISION 搂 3.7 L1锛夛紱(2) `BaseLayer.nest_predator_damage_per_second` 瀛楁/閰嶇疆/tick/Factory/MemoryAblationEval 鍏ㄦ竻锛?3) `AgentSocialPerception` kDim 8鈫?0锛屾柊澧?`peer_count` (out[8]) + `predator_count` (out[9]) 缁?brain 鑷繁鍐崇瓥 fight-back / flee锛?4) `ProtagonistHuntCapability` 鍒犻櫎 `target->isPredator() continue`锛屼富瑙掔幇鍦ㄨ兘鎵撶嫾锛圢N 鑷繁鍐崇瓥锛夛紱(5) `TrainingParams.shelter_camp_reward` 0.06 + `shelter_camp_predator_radius` 12.0 鈥斺�?涓昏绔欏湪瀹屽伐 worksite 鍐?+ 12m 鍐呮湁 predator 鎵嶇粰 reward锛堥槻 idle camping锛夛紱6 涓?EmergentShelterL1 unit tests 鍏ㄨ繃 (135/135 total)銆?*v9 retrain 瀹屾垚**锛?20 浠ｏ紝seed 137锛宲eak fitness 265k @ gen 46锛?*鈻?6% over v8**锛夛紱v9 ablation eval 鍏抽敭鏁版嵁锛歝omm_danger_warning baseline survived **5.0鈫?.5 鈻?0%**锛坔ack 鎾や簡鍙嶈�屾洿楂橈級锛宲rotagonist_attack **0鈫?52.5 / episode**锛堝弽鍑昏涓烘秾鐜帮級锛屼絾 completed_worksites=0锛坴9 瀛﹀埌鐨勬槸鐩存帴鎵撹�岄潪"寤哄鎸＄嫾"锛屽洜 eval `worksite.count=0`锛夛紱memory ablation 閾捐矾淇濇寔锛坣o_episodic 6.5鈫?.25 鈻?.25, no_spatial 6.5鈫?.0, no_social 6.5鈫?.0锛夛紱Peak fitness 265k vs v8 229k銆?*杩樻病鍒扮殑**锛歷9 娌″浼?"闃插井鏉滄笎寤哄鍐嶇敤" 鐨勬洸绾挎祦绋嬶紱涓嬩竴姝?B 闃舵 L2 = 璁?comm_danger_warning eval 鍔?worksite preactivate + 璁粌 task 璁捐涓撻棬璁?predator 娴秾鍓?protagonist 鍏堝缓澧欍�?|
| **L2 G1 batched brain forward + GPU 楠岃瘉锛?026-05-22 澶滐紝commit 69ea2fa锛?* | **涓夐樁娈?brain forward + per-frame batched dense matmul**銆傛敼 8 涓枃浠讹紝鍔?5 涓柊鏂囦欢锛堝惈 1 涓?.cu kernel锛夛紝鍏?+1366 琛?/ -1 琛屻�俙IBrain.h` 鍔?`IBatchableBrain` 鍙�夋帴鍙ｏ紙prepareInputs / denseSlot / finalizeOutputs锛夛紝`Agent` 鍔?`decideUntilDense / decideAfterDense`锛宍AgentLayer` 鍔?`BatchedDecisionHook` + 4 闃舵 tick锛沗ProtagonistBrain` 瀹炵幇 batchable 涓夋锛坢emory bank tick / encoder / DNC step 浠?per-agent锛屽彧鎶?dense matmul 鎶藉嚭鏉?batch锛夛紱`BatchedDenseGpu.cu` 鏄柊鐨?batched kernel锛坆lockIdx.y = agent锛宐lockIdx.x = unit锛孋PU `forwardCpu` 浣滀负 fallback + 娴嬭瘯鍙傝�冿級锛沗ProtagonistBatchedDenseRunner` 鎶?N 涓?brain 鐨?slot 鏀舵垚 agent-major flat buffer 璧板崟娆?GPU forward锛沗ProtagonistEcologyRuntime` 鍦?3 涓?createBootstrapWorld 鐐硅 hook锛坕nit / memory ablation / 璁粌 episode pool锛夈�侰onfig: `compute.protagonist_batched_dense_enabled` (榛樿 off) + `protagonist_batched_dense_force_cpu` (test 寮�鍏?銆? 涓柊鏁板�煎姣?unit test锛圕PU batched vs per-agent forward 蔚<1e-5锛? 138/138 鍏ㄨ繃銆?*绔埌绔?GPU 楠岃瘉閫氳繃**锛圧TX 5060锛孋UDA 12.8锛夛細鍗曠嚎绋?10 浠?baseline gen_total~30s brain%=60% 鈫?GPU batched gen_total~26s brain%=52%锛?*brain time 30%鈫擄紝鎬昏缁?15%鈫?*锛沠itness 涓�鑷达紙GPU avg best 62804 vs CPU batched 61576锛宲rocess-RNG noise 鍐咃級銆?|
| **L2.6 v12 4-鏈哄埗 literature-backed 鏇挎崲 v10/v11 涓存椂璋冨弬锛?026-05-23 鍑屾櫒锛宑ommit 422847f + d41a0ff锛?* | **鐢ㄦ埛鐨勬牳蹇冨弽棣堬細v10/v11 鍙嶅"璋冨弬 / 鐮?task"鏄敊鐨勬柟鍚戯紝璁?AI 鍏堟煡鏂囩尞鍐嶈**銆傛枃鐚皟鐮斿悗瀹氫綅鍒?4 涓湡鍚嶇棁鐘?+ 4 涓搴旀瑙ｏ細(1) **Lazy Agent Problem** (Sunehag et al.) 鈥?protagonist 瀛︿細"韬哄钩"锛?2) **Negative Transfer / Gradient Conflict** (Yu PCGrad, Cho SMT 2024) 鈥?6 涓?task_template 浜掔浉骞叉壈锛?3) **Multi-task averaging** (Schaul Ray-interference 2019) 鈥?璺ㄤ换鍔″钩鍧囨帹鍚戜繚瀹堬紱(4) **Sparse Long-horizon Reward** 鈥?worksite/craft 閾炬潯 outcome 淇″彿琚?drive penalty 鍘嬫墎銆?*4 涓?literature-grounded 淇**鍏ㄩ儴 commit锛?1) Step 1 = **Context-conditioned policy** (Rakelly PEARL 2019, Duan RL虏 2016) 鈥?`TaskContextPerception` 鏂板 8-onehot 杈撳叆锛岃鍗曚竴绁炵粡缃戠粶瀛?task-specific 琛屼负鑰岄潪"鍒?task"锛?2) Step 2 = **Decoupled intrinsic motivation** (Cuccu/Schmidhuber 2011 "Intrinsically Motivated NeuroEvolution") 鈥?`intrinsic_weight 脳 novelty_reward` 涓嶅啀琚?`outcome_weight` 缂╁埌 0.05脳 鑰屾槸鐩存帴涔橈紱(3) Step 3 = **ACCEL regret-based weighting** (Parker-Holder NeurIPS 2022) 鈥?姣忎唬 EMA 鏇存柊 `(best - avg) / (\|avg\|+1)` 浣滀负 template_regret锛岄珮 regret = "agent ALMOST solves it" 鈫?鑷姩 upweight锛?4) Step 4 = **SMT Hard-Tasks-First** (Cho ICML 2024) 鈥?鏃╂湡 N 浠ｇ敤澹版槑 difficulty 鍔犳潈锛堢嚎鎬?taper锛夛紝寮鸿揩缃戠粶鍏堢闅句换鍔￠伩鍏嶇畝鍗曚换鍔?鎺╃洊"澶嶆潅浠诲姟銆傛敼 8 鏂囦欢 +314/-10 琛岋紙鏂板 `TaskContextPerception.{h,cpp}` + `Agent::task_template_idx_` 瀛楁 + Runtime `computeEffectiveTemplateWeights` + `selectTaskTemplateDynamic` + EMA update锛夈�?*166/166 tests 鍏ㄨ繃**銆?*v12 60-gen 楠岃瘉 (seed=91锛屼笌 v10/v11 鍚岄厤缃?**锛歛live 1.9鈫?.8 (+100%)銆亀orksite 0.1鈫?.5 (+400%)銆乧hops 7鈫?8.6 (+166%)銆乧raft 0.1鈫?.7 (+600%)銆乭unts 19鈫?1 (+61%)锛沚est_fitness CV v10 327% 鈫?v11 103% 鈫?**v12 88%**锛?*v12 璧锋 +216 vs v11 璧锋 -107**锛坈ontext cue + decoupled novelty 璁╃綉缁滀粠涓�寮�濮嬪氨鏈夋柟鍚戯級銆備粎 co_presence 鍙嶈�?-49%锛坔ard-tasks-first 鏃╂湡鎶?mixed_ecology 8-protag 鎺ㄥ埌鍓嶅彴锛屾槸鍙傛暟璋冭�岄潪鏈哄埗闂锛夈�備粛鏈拷涓?v9 鐨勯暱閾炬潯 build/craft 鏁板瓧 鈥?閭ｆ槸 60 浠ｄ笉澶?+ 闇�瑕?hierarchical RL extension锛堜笉鍦ㄦ湰 commit 鑼冨洿锛夈�?*缁撹锛? 鏈哄埗鏄悗缁秾鐜颁换鍔＄殑绋冲畾搴曞骇**銆?|
| **v2 鐗╃宸紓鍖?L2.1-L2.4 鍏ㄩ儴钀藉湴锛?026-05-22 澶滐紝4 commits锛?* | 鎸?SPECIES_DIFFERENTIATION_SPEC.md 鐨?4 灞傛灦鏋勬墽琛岋紝浠?v1 "30 涓?reward 鏍囩" 瀹屽叏杞悜 v2 "鏈哄埗鍘嬪嚭鏉?锛岀鍚堢敤鎴峰師璇?濂栧姳澶洿鎺?鈫?鍙嶆秾鐜?銆?*L2.1 鐗╄川鏉′欢鍒嗗寲** (commit 200ea1a)锛欰gent 鍔?6 瀛楁 (damage_threshold / threat_damage_window / stealth_state / digest_satiety / scavenge_efficiency / is_in_cave) + 4 鏂规硶锛坅ccumulateThreatDamage / clearThreatDamageWindow 绛夛級锛汸redatorHuntCapability 瀹炵幇 1s 婊戝姩绐楀彛 prey-side 绱Н鍣紙**鍗曠嫾 dmg 4 姘歌繙杩囦笉浜?LargeHerbivore threshold 12锛屽繀椤?4 鐙煎悓鏃舵墦鎵嶈В閿?kill burst**锛? 璞?stealth 绗竴鍑?脳2 浼ゅ + apex 澶?prey kill 鍚?60s digest_satiety + scavenger 椋熻厫 脳3 / 椴滆倝 脳0.33锛涙柊澧?StealthCapability锛?s 闈欐鍏ラ殣锛? CaveHideCapability锛坱errain 鏌ヨ锛夛紱AgentSocialPerception 鍔?stealth + cave 闅愯韩杩囨护锛? 鐗╃ capability 鏁板�煎樊寮傚寲锛堢嫾 dmg 10鈫?銆乻cavenger 鍔?PredatorHuntCapability output_dim 6鈫?锛夈�?4 涓柊鍗曟祴鍏ㄨ繃銆?*L2.2 drive state 绯荤粺** (commit 3896e90)锛欰gent 鍔?5 涓?drive (hunger/thirst/fatigue/fear/loneliness) + DriveSetpoints锛汥riveTickCapability 鑷姩鏇存柊 4 涓?drive锛宼hirst 鐢?runtime 浠?SurvivalStatusLayer 璇伙紱reward = drive_weight 脳 driveSetpointPenalty() + outcome_weight 脳 鏃?v9 reward锛? 涓?toml gate (`reward.drive_weight`, `reward.outcome_weight`, `reward.drive_thirst_from_hydration`)锛泂etpoints 鎸?spec 搂 2.1 鐗╃鐗瑰寲锛坅pex/leopard loneliness=0.6 / pack=0锛夈�? 涓柊鍗曟祴鍏ㄨ繃銆係moke 5 浠?protagonist avg fitness -1455 鈫?-46锛坉rives 鑷姩鎭㈠鑷?setpoint锛夈�?*L2.3 璧勬簮 niche** (commit 06daaf0)锛歊esourceLayer 鍔?ResourceKind 鏋氫妇 (Grass/Browse/Fruit/Meat) + PlantSpawnWeights ctor + sampleKind() 鎶芥牱锛汚gent 鍔?EatEfficiencyByKind (4 floats)锛汦atCapability 鎸?kind 缂╂斁 energy_gain锛? 鐗╃鍚勮嚜 efficiency 琛?(LargeHerbivore grass=1/browse=0.5/fruit=0.3/meat=0; Scavenger meat=1/fruit=0.5; Omnivore fruit=1/grass=0.6/browse=0.6/meat=0.4)锛泃oml `[world.resources.plant_weights]` 鏆撮湶涓変釜鏉冮噸銆? 涓柊鍗曟祴鍏ㄨ繃銆?*L2.4 task template 鑷�傚簲璇剧▼** (commit 7d978b6)锛歅rotagonistEcologyConfig 鍔?TaskTemplate 缁撴瀯 + `[[evolution.task_templates]]` toml 瑙ｆ瀽锛泂electTaskTemplate (gen, ep, seed) 鍐冲畾鎬у姞鏉冮噰鏍凤紱applyTaskTemplate 鍦?episode bootstrap 鍓?mutate route + episode_params锛? 涓?spec 搂 4.2 妯℃澘 (solo_hunt_easy / solo_hunt_predator / group_vs_pack / proactive_build / wave_attack / mixed_ecology) 瀹屾暣瀹炰緥 toml 鍦?tmp/l2_2_smoke/l2_4_curriculum.toml銆?66/166 娴嬭瘯鍏ㄨ繃銆?*鏁翠綋灏忕粨**锛歷2 鍏ㄥ L2.1-L2.4 鍏?+2740 琛?/ -32 琛屻�傛瘡涓樁娈甸兘鏈?toml gate 榛樿 off锛岃�佽缁冿紙v9 / a3 / memory ablation锛夎涓哄畬鍏ㄤ繚鐣欍�備笅涓�姝?L2.5 = 闀胯楠岃瘉 + 鏂囨。鏀跺彛銆?|

---

## 宸插畬鎴?

### Layer 1-4 (FINAL_BLUEPRINT.md 钃濆浘锛?026-05-23 ~ 2026-05-24)

鎸?`docx/FINAL_BLUEPRINT.md` 鐨?Layer 1-8 渚濊禆鏍戯紝宸茶惤鍦?1-4锛?

| Layer | 鍐呭 | 鏁版嵁 | Commit |
|---|---|---|---|
| 1 | 浣撴俯 R-001 + 600x600 + Hunger threshold | alive 0.45鈫?.79 | a0669f6, 7a098a6 |
| 2 | WeatherLayer 6 type Markov + 闆?椋?闆?闆嗘垚 | avg_fit 990鈫?972 | 202186b |
| 3 | Rabbit 鐗╃ + 9 鐗╃鐢熸�侀棴鐜?| avg_fit 1972鈫?685 (gen 25 best 12390) | e3d2b8b |
| 4 | LifecycleStage + DeathCause + lineage_id + PopulationLayer | OldAge/Disease 璺緞 + 4 in-world births 楠岃瘉 | 148b6d8 |

**Layer 4 鏍稿績璁捐**锛?
- Agent 鍔?`lineage_id_/parent_lineage_a/b_/birth_generation_/archetype_tag_/genome_archive_`
- `PopulationLayer.tick`: phase1 cooldown/OldAge/Elder mortality, phase3 鍚岀墿绉?adult 閰嶅
- `makeChildFromParents`: clone better-fit parent NeatGenome 鈫?noise weight 鈫?makeNeatSpeciesAgent
- 鎬ц兘锛氭瘡娆?in-world birth ~100ms锛圢eatBrain reconstruction锛夛紝Layer 8 浼樺寲

### 1. protagonist 褰撳墠椤圭洰鏈�缁堟効鏅?

- 宸插啓锛歚supporting/FINAL_STATE_VISION.md`
- 鐩爣锛氬師濮嬭仛钀芥矙鐩掍笘鐣岋紝涓嶆槸闅忔満鐐圭敓鎬佺銆?
- 鍏抽敭瑙傛劅锛氶噰闆嗐�佹惉杩愩�佸爢鏀俱�佸洖宸€�佸洿鐏�佸缓閫犮�佸洿鐚庛�侀�氫俊銆佷唬闄呰繘姝ャ�?

### 2. protagonist 寮�鍙戞墽琛屼笌浠诲姟璁″垝

- 宸插啓锛歚DEVELOPMENT_EXECUTION_GUIDE.md`
- 宸插啓锛歚DEVELOPMENT_TASK_PLAN.md`
- 鐩爣锛氭妸闀胯摑鍥俱�佺敤鎴烽渶姹傚拰鐪熷疄浠ｇ爜鎻夋垚涓�鏉￠粯璁ゆ墽琛岃矾绾匡紝骞舵妸浠诲姟涓庤璁″垎绂汇�?
- 褰撳墠鏂囨。鍦颁綅锛歚archive/MODULE_DEVELOPMENT_PLAN.md` 闄嶇骇涓?*鍘嗗彶鍙傝�?*锛屼笉鍐嶄綔涓洪粯璁や富瀵艰埅銆?

### 3. 涓栫晫鐞嗚В涓庡鏉傝涓洪暱鏈熺爺绌跺伐绋嬫柟妗?

- 宸插啓锛歚supporting/WORLD_UNDERSTANDING_RESEARCH_AND_ENGINEERING_PLAN.md`
- 宸插垪鍑烘牳蹇冪摱棰堬細
  - 璁板繂缁撴瀯寮?
  - 缂轰笘鐣屾ā鍨?
  - reward 鍋忚涓鸿鏁?
  - 鍚堜綔淇＄敤鍒嗛厤绮?
  - 閫氫俊娌℃湁绋冲畾璇箟
  - 璇剧▼涓嶅寮�鏀惧紡
  - 缂?replay / trace
  - 缂哄畬鏁?checkpoint resume
  - 缂哄眰绾х洰鏍?
  - 缂洪暱鏈熷ぇ瑙勬ā瀹為獙鍒跺害
 - 宸插畾浼樺厛绾э細
  1. Trace / Resume
  2. Memory V2 涓撻棬璁板繂鍖?
  3. EventLineage / ContributionLedger
  4. 閫氫俊璇箟浠诲姟
  5. Quality Diversity / MAP-Elites
  6. POET-like 寮�鏀惧紡璇剧▼
  7. World Model
  8. Hierarchical Goal System
  9. 闀胯 + 3D replay panel

### 4. 璁板繂绯荤粺鎬昏璁′笌 Phase A 鎺ョ嚎鏂规

- 宸插啓锛歚supporting/MEMORY_SYSTEM_MASTERPLAN.md`
- 宸插啓锛歚supporting/MEMORY_PHASE_A_EXECUTION_PLAN.md`
- 宸插畬鎴愬褰撳墠 protagonist Memory V2 鐨勫疄鍐靛璁★細
  - `MemoryBank` 鏄湡闂幆锛屼絾浠嶆槸鏃犵粨鏋勭煭鏈熻蹇?
  - `SpatialMemoryBank` 宸叉媶鎴?`water / food / tree / stone / stick / danger / base / fire / worksite` 9 涓嫭绔嬭涔夋Ы锛宺untime 鍐欏叆宸茶鐩栬繖浜涗富瑕佸璞＄被鍨?
  - `EpisodicMemoryBank` 宸叉帴鍏ョ粨鏋勫寲 `chopped_tree / built_worksite / deposited_* / signal_emitted / drank_water / saw_predator` 绛変簨浠讹紝骞堕�氳繃 `MemoryCognitionPerception` 鍋氬熀纭� readback锛涗絾 query 娣卞害浠嶆祬
  - `SocialMemoryBank` 宸蹭笉鍙槸 sighting锛歝ooperation / communication / hostility 宸叉湁鐪熷疄鍐欏叆涓?readback锛屼絾杩樻病鏈夐�氫俊璇箟浠诲姟涓庝笓闂ㄦ寚鏍?
  - `GoalMemory` 宸茬敱 runtime 閲岀殑 rule-based 閫夋嫨閫昏緫鎸佺画鍒锋柊锛屼笉鍐嶉暱鏈熷仠鍦ㄩ粯璁?`Explore`锛涗絾杩樹笉鏄?Manager/Worker 灞傜骇绯荤粺
  - `MemoryCognitionPerception` 宸叉墿鍒?44 缁达紝骞剁撼鍏?DNC 鎽樿
- 宸插舰鎴愯矾绾跨骇缁撹锛?
  - 涓嶈兘鍙妸 memory 鍋氬ぇ锛屼富琛屼负鎺у埗鑴戜篃蹇呴』鍚屾鍙樺ぇ
  - 鍏堟妸鐜版湁 Memory V2 鐪熸帴娲伙紝鍐嶅仛 `ProtagonistBrainV3`
  - 鍚庣画 protagonist dense brain 璧?mixed GPU锛屼笘鐣岄�昏緫鍜屼簨浠剁郴缁熺户缁繁鎸?CPU 骞惰
- 宸插啓锛歚supporting/COMPUTE_SCALING_GPU_CPU_PLAN.md`
- 宸叉槑纭悗缁畻鍔涙壙鎺ラ『搴忥細
  - 鍏堝仛璁板繂绯荤粺鐪熼棴鐜笌涓昏鑴戠粨鏋勫寲鎵╁
  - CPU 鍏堜粠 episode 绾у苟琛屽崌绾у埌 agent decision / batch 绾?
  - GPU 棣栨壒鍙壙鎺?protagonist dense cognition 涓庡悗缁?world model锛屼笉鍋氬叏椤圭洰 GPU 閲嶆瀯
- 宸叉妸 Phase A 瀹炴柦椤哄簭鍥哄畾涓猴細
  1. `SpatialMemoryBank` 璇箟鎷嗘Ы
  2. `MemoryCognitionPerception` 鎵╃淮
  3. 鏈�灏?`GoalManager` 闂幆
  4. `EpisodicMemory` 鎵╀簨浠朵笌鏌ヨ
  5. `SocialMemory` 鎺?cooperation / hostility / communication
  6. `memory ablation eval`

### 4. Phase 1 路 Trace / Resume 鍩虹璁炬柦

- 宸插疄鐜帮細`runtime/TraceRecorder.h` / `runtime/TraceRecorder.cpp`
- 宸叉墦閫氳缁?episode 绾?trace 杈撳嚭锛?
  - `event_trace.jsonl`
  - `agent_trace.csv`
  - `world_trace.csv`
  - `replay_manifest.json`
- 宸插疄鐜?protagonist checkpoint manifest锛歚checkpoint_manifest.json`
- 宸叉柊澧?machine-readable checkpoint state锛歚checkpoint_state.toml`
- 宸叉墦閫?`runtime.resume_checkpoint_path`锛屽彲浠?`checkpoint_genN/` 鎭㈠锛?
  - protagonist population
  - background species NEAT populations
  - background species innovation tracker
  - protagonist/background evolution RNG state
  - background species speciation state
  - resume generation index
- checkpoint 鐜板湪鏀逛负 post-reproduction 淇濆瓨锛?
  - `checkpoint_state.toml` 璁板綍 `evaluated_generation + resume_generation`
  - resume 鐩存帴浠?`generation + 1` 缁х画锛屼笉鍐嶉噸澶嶈瘎浼板凡淇濆瓨閭ｄ竴浠?
- 宸茶ˉ checkpoint best genome continuity锛歚best_genome_overall.bin / best_genome_latest.bin`
- 宸插畬鎴?smoke trace 杈撳嚭楠岃瘉
- 宸插畬鎴?smoke resume 楠岃瘉
- 宸插畬鎴?single-thread full-vs-resume 瀵圭収楠岃瘉锛歚checkpoint_gen1` 鎭㈠鍚庡彧璺?`generation=2`锛屼笖 `fitness.csv` 涓庡畬鏁寸洿璺戠粨鏋滀竴鑷?
- 褰撳墠宸茬煡杈圭晫锛歳oute 澶氱嚎绋嬭缁冩湰韬粛涓嶆槸閫?run 涓ユ牸纭畾鎬х殑锛屾墍浠モ�滅簿纭建杩瑰鐓р�濅互鍗曠嚎绋?smoke 涓哄噯锛涜繖涓嶅啀鏄?checkpoint 缂哄彛锛岃�屾槸璁粌骞惰纭畾鎬ч棶棰?

### 5. 杩炵画鏃堕棿涓栫晫鍓嶇疆瑙勫垝

- 宸插啓锛歚supporting/CONTINUOUS_TIME_WORLD_DESIGN.md`
- 宸插畬鎴愪竴娆￠潰鍚戝伐绋嬭惤鍦扮殑澶栭儴璧勬枡璋冪爺锛岄噸鐐硅鐩栵細
  - 鍥哄畾涓婇檺瀛愭闀?/ semi-fixed timestep
  - CTRNN 杩炵画鐘舵�佺Н鍒?
  - event-driven multi-agent decision process
  - SMDP / temporally extended action
- 宸叉槑纭悗缁噰鐢?**hybrid continuous-time** 璺嚎锛?
  - 涓栫晫鐪熷疄鏃堕棿鏀逛负 `seconds`
  - 杩愯鏃跺唴閮ㄥ仛瀛愭绉垎
  - 浜嬩欢鍚屾椂璁板綍 `time_seconds` + `step_index`
  - 鍔ㄤ綔銆乺eward銆乼race 鏀规寜鎸佺画鏃堕棿琛ㄨ揪

### 6. CT-0 路 鏃堕棿鎺ュ彛鍏煎灞?

- 宸叉柊澧?`SimTimeSeconds`
- 宸蹭负 `Event` 澧炲姞 `timeSeconds()`
- 宸蹭负 `IWorld` / `World2D` 澧炲姞 `currentTimeSeconds()`
- `World2D` 宸茬淮鎶?`time_seconds_`锛屽苟鍦?`tick(dt)` 涓寔缁帹杩?
- `TickStarted` / `TickEnded` 浜嬩欢宸插悓鏃跺甫 tick 涓庣绾ф椂闂?
- `TraceRecorder` 宸茶緭鍑哄弻鏃堕棿鎴筹細
  - `event_trace.jsonl` 澧炲姞 `time_seconds`
  - `agent_trace.csv` 澧炲姞 `time_seconds`
  - `world_trace.csv` 澧炲姞 `time_seconds`
- 宸插畬鎴愰噸鏂版瀯寤轰笌 protagonist smoke 楠岃瘉

### 7. Stage 0 路 CT-2B/CT-3 缁撴瀯鍖栧姩浣滀簨浠讹紙2026-05-21锛?

鏂板璇濊鍒掍笅鐨?Stage 0 鏀跺彛銆傜洰鐨勶細璁?chop/build 绛夋寔缁姩浣滀互**缁撴瀯鍖?started/completed 浜嬩欢瀵?*鐨勫舰寮忚璁板綍锛孧emory Phase A 鎵嶆湁鐪熸鍙秷璐圭殑鍥犳灉绱犳潗銆?

**宸茶惤鍦?*锛?

- core EventType 鏂板 6 涓?protagonist route 浜嬩欢锛歚ChopStarted` / `ChopCompleted` / `ChopAbandoned` / `BuildStarted` / `BuildCompleted` / `WorksiteMaterialDeposited`锛屽惈 EventType.h + EventType.cpp + EventPayloads.h
- `TreeLayer::chopNearest` 鏀硅繑鍥?`ChopHitResult{tree_id, tree_pos, remaining_integrity, felled, wood_yield}`锛岃 capability 涓嶅繀浜屾鏌ヨ灏辫兘鑾峰緱褰掑洜
- `ChopTreeCapability` 鏀规垚鏈夌姸鎬佺殑 per-agent session 鐘舵�佹満锛歴tart / continue-same-tree / target-switch (abandon-old + start-new) / abandon (output drop / out-of-range / now-carrying) / complete锛涙瘡涓?agent 鑷繁涓�浠藉疄渚嬶紝涓茶 apply 鏃犻渶閿?
- `WorksiteLayer` 澧炲姞涓変釜 CT 瀛楁锛歚build_started_at_seconds` / `per_agent_contribution_seconds` (map) / `active_builders` (set)锛沗progressConstruction` 鐜板湪鍋氾細棣栨杩涘叆鍙?BuildStarted銆佹瘡 dt 绱Н per-agent 璐＄尞鏃堕棿銆佸畬鎴愭椂鎸夎础鐚椂闀块檷搴忕敓鎴?contributors 鍒楄〃鍙?BuildCompleted
- `absorbCarriedMaterials` 姣忔瀹為檯鍏ュ簱鍙?`WorksiteMaterialDeposited`锛屽甫 depositor + material_type
- `TraceRecorder` 宸蹭负鍏ㄩ儴 6 涓簨浠舵帴濂?payload 搴忓垪鍖栵紝`event_trace.jsonl` 鍙湅鍒板畬鏁村瓧娈碉紙濡?`{"chopper":8,"tree_id":5,"started_at_seconds":2.5,"duration_seconds":2.5,"wood_yield":3}`锛?
- Reward 鏃堕棿绉垎鍙ｅ緞瀹¤瀹屾垚锛歴urvival/proximity/social 绛夊凡鏄?`* dt_seconds`锛宑ombat/death/signal/joint_hunt 鏄?per-event one-shot锛宖ood 閫氳繃杩炵画 EatCapability 鐨?plant/meatFoodThisTick 鑷劧鎸?dt 绱Н銆?*娌℃湁鍙戠幇浠讳綍 per_tick artifact**

**宸查獙璇?*锛?

- Release 鏋勫缓閫氳繃锛坄neural-eco-protagonist` + `test_core`锛?
- 73/73 鍗曟祴閫氳繃
- protagonist smoke 璺戦�氾紝event_trace.jsonl 鏄剧ず ChopStarted=8 / ChopCompleted=6 / ChopAbandoned=2 瀹屾暣闂悎锛宲ayload 瀛楁榻愬叏

**鎰忎箟**锛?

- 涔嬪墠鐨?chop/build 鍙兘浣撶幇涓虹鏁ｈ鏁帮紙"chop_attempts/successes 鍔犱竴"锛夈�傜幇鍦ㄦ瘡涓�涓畬鏁?chop 閮芥槸涓�涓甫璧锋鏃堕棿 + 鏃堕暱 + 鏍戞湪褰掑洜鐨勭粨鏋勫寲浜嬩欢锛孧emory Phase A 鐨?EpisodicMemoryBank 鍙互鐩存帴 push 杩欑浜嬩欢
- Worksite 鐨?`per_agent_contribution_seconds` 鏄?P3 ContributionLedger 鐨勭幇鎴愭暟鎹簮鈥斺�斾互鍓嶆槸"鍦ㄥ満灏卞垎"锛岀幇鍦ㄦ槸"鎸夐櫔浼存椂闀垮垎"锛岃矾杩囪�呭ぉ鐒跺悆涓嶅埌鍒?
- BuildCompleted 宸茬粡鎸夎础鐚椂闀块檷搴忔帓濂?contributors 鍒楄〃锛屼笅娓告秷璐?0 鎴愭湰

**宸蹭富鍔ㄥ欢鍚?*锛欳T-Step 4锛圗ventQueue / DueAction锛夊綋鍓嶆病鏈夌湡瀹炴秷璐硅�咃紝鍐冲畾鎺ㄥ埌 Stage 1锛圡emory Phase A 鐨?goal expiry / episodic decay 浼氱湡姝ｉ渶瑕佸畠锛夛紝閬垮厤杩囧害宸ョ▼

### 8. Stage 1 路 Memory Phase A 鏀跺彛锛?026-05-21锛?

鎸?`supporting/MEMORY_PHASE_A_EXECUTION_PLAN.md` 瀹屾垚 Phase A 鐨?6 涓獙鏀堕」銆傚湪澶ч噸鏋?commit `c7f1665` 涓緢澶?Phase A 閮ㄤ欢鍏跺疄宸茬粡鎺ュソ浜嗭紝鏈細璇濅富瑕佸仛浠ヤ笅涓変欢浜嬶細

**宸茶惤鍦帮紙鏈細璇濊ˉ瀹岋級**锛?

- 鎶?Stage 0 鐨?6 涓粨鏋勫寲浜嬩欢鎺ヨ繘 EpisodicMemoryBank锛氬湪 runtime 璇勪及寰幆鏂板 3 涓?tick 鏀堕泦鍣紙`tick_chop_completed` / `tick_build_completed` / `tick_deposits`锛夛紝閫氳繃 EventBus 璁㈤槄鍦ㄦ瘡涓?substep 鏀堕泦锛岀劧鍚庡湪宸叉湁鐨?per-agent memory 鍐欏叆寰幆閲岃浆鍐欐垚 `chopped_tree / built_worksite / deposited_stick / deposited_stone / signal_emitted` 杩?5 绫?episodic 浜嬩欢锛屽惈 salience 妯″瀷锛坈hop 鎸夋椂闀匡紝build 鎸夎础鐚帓鍚嶏級
- 澧炲姞 TraceRecorder 瀵瑰叏閮?6 涓柊浜嬩欢鐨?payload 搴忓垪鍖栵紝浣?`event_trace.jsonl` 瀛楁瀹屾暣锛堜箣鍓嶅彧鑳界湅鍒?`{"type":"ChopCompleted"}` 娌℃湁 chopper / duration / wood_yield锛?
- 鏂板 memory ablation smoke harness锛歚scripts/protagonist_memory_ablation.py` 涓�娆¤窇瀹?baseline + 4 涓?ablation锛坰patial/episodic/social/goal锛夛紝鑷姩鐢熸垚瀵圭収琛ㄥ苟淇濈暀鍚勮嚜 trace 鐩綍锛岄獙璇?4 涓?`population.protagonist.*_enabled` 寮�鍏抽兘鍙銆佸彲鎵ц銆佸彲瑙傛祴
- 鍐?`supporting/MEMORY_ABLATION_SMOKE_RESULT.md` 璇氬疄璁板綍棣栬疆缁撴灉锛? 寮�鍏抽兘璁?fitness 鍜岃涓烘寚鏍囨樉钁楃Щ鍔紙鍩虹璁炬柦楠屾敹 PASS锛夛紝浣?ablation 鍙嶈�?fitness 鏇撮珮鐨勫弽鐩磋鐜拌薄闇�瑕侀暱璁墠鑳藉弽杞紝**涓嶈兘褰撴垚"璁板繂鏈夊"鐨勭瀛︾粨璁?*

**Phase A 楠屾敹娓呭崟锛堝叏 PASS锛?*锛?

| 楠屾敹椤?| 鐘舵�?| 璇佹嵁 |
|---|---|---|
| Spatial / Episodic / Social / Goal 閮借繘鍏ョ湡瀹炲喅绛栭棴鐜?| 鉁?| `MemoryCognitionPerception` 44 缁村叏閮ㄤ粠 4 涓?banks 璇诲嚭 |
| `MemoryCognitionPerception` 鎵╁埌鑳芥壙杞?Memory V2 | 鉁?| 9 涓?spatial 妲?16 缁?+ episodic 6 缁?+ social 8 缁?+ goal 4 缁?+ DNC 8 缁?|
| goal 涓嶅啀鏄粯璁?`Explore` 甯搁┗ | 鉁?| rule-based GoalManager: Flee/FindWater/BuildWorksite/RestNearFire/FindFood/Explore |
| social 鍒嗘暟涓嶅啀闀挎湡鍏?0 | 鉁?| smoke trace: social_best_coop 1595/9000 琛岄潪闆讹紱comm 1597 琛岋紱hostility 162 琛?|
| spatial 閫氶亾涓嶅啀娣锋Ы | 鉁?| 9 涓嫭绔?cell 瀛楁锛坵ater/food/tree/stone/stick/danger/base/fire/worksite锛夌嫭绔嬪啓鍏ヤ笌鏌ヨ |
| 涓�缁勬渶灏?memory ablation 瀵圭収缁撴灉 | 鉁?| 5 鍙樹綋 smoke 琛?+ smoke 缁撴灉鏂囨。 |
| smoke / train continues to work | 鉁?| 73/73 tests + protagonist smoke 鍏ㄧ▼缁?|

**宸蹭富鍔ㄥ欢鍚庡埌 Phase B**锛堜笉鏄?Phase A 蹇呴渶锛夛細

- DNC-forcing micro-task锛堣璁′竴涓彧鏈夌敤 DNC 妫�绱㈡墠鑳芥嬁 reward 鐨勭幆澧冿級
- `WorkingMemoryBank` 澶氭椂闂村昂搴﹀寲
- `ProtagonistGenomeV2` 缂栫爜鏇村ぇ鑴戠粨鏋?

### 9. mixed compute 绗竴杞伐绋嬪寲

- 宸叉妸 `Agent::step()` 鎷嗘垚 `decide / publishDecisionEvent / applyCapabilities` 涓夌浉锛屼繚璇侀噸璁＄畻涓庝笘鐣屽啓鍏ュ垎绂?
- 宸茬粰 `AgentLayer` 鏂板鎸佷箙鍖?decision executor锛屾敮鎸?route 閫氳繃 `compute.agent_decision_threads` 鍋?per-world agent decision 骞惰
- 宸叉妸 protagonist route training 鐨勫灞?`EvaluationPool` 涓庡唴灞?decision threads 鑱斿姩锛岄伩鍏?episode 骞惰涓?agent 骞惰鏃犺剳鐩镐箻閫犳垚 CPU 杩囧害瓒呭崠
- 宸叉柊澧?route 绾?compute 閰嶇疆锛?
  - `compute.protagonist_dense_gpu_enabled`
  - `compute.agent_decision_threads`
- 宸茬粰 `ProtagonistBrain` 鎺ュ叆鍙�?`ProtagonistDenseGpu` backend锛屽苟鍦?CMake 涓姞鍏ュ彲閫?CUDA `.cu` 缂栬瘧璺緞
- 宸蹭慨姝?route runtime 鐨?protagonist brain probe 杈撳叆缁村害缁熻锛岀粺涓�澶嶇敤 `protagonistSensoryDim()`锛岄伩鍏嶅弬鏁伴噺浣庢姤
- 宸插畬鎴?`neural-eco-protagonist` / `neural-eco` Release 閲嶇紪涓?`protagonist_ecology_bootstrap.toml` 闈炶缁?preview 楠岃瘉
- 褰撳墠鐜缁撹锛堝凡鎸夋渶鏂板熀鍑嗛噸鏍囧畾锛夛細
  - 鏅�?`build/` 浠嶆槸 CPU fallback锛宍CMAKE_CUDA_COMPILER=NOTFOUND`
  - `build_cuda/` 鐢?`D:\NVIDIA\CUDA\v12.8\bin\nvcc.exe` 鏋勫缓锛屽彲鎵ц鏂囦欢鍦ㄨˉ涓?CUDA bin 鍒?PATH 鍚庡彲杩愯
  - 浣?camp-building 1 generation 鍩哄噯閲岋紝褰撳墠 CUDA build **娌℃湁甯︽潵璁粌鎬昏�楁椂浼樺娍**锛屾墍浠ョ幇闃舵鍙兘璇粹�淐UDA build 璺緞鍙繍琛屸�濓紝涓嶈兘璇粹�淕PU 宸茬粡鏄捐憲鍔犻�熻缁冣�?

### 10. fixed-task memory ablation runtime 宸蹭慨濂藉苟瀹屾垚 full run锛?026-05-21锛?

- 宸茬‘璁ゅ綋鍓?fixed-task memory ablation 涓嶅啀鍙槸鈥滃叆鍙ｅ彲杩愯鈥濓紝鑰屾槸宸茬粡瀹屾垚锛?
  - 鐪熷疄 genome/checkpoint 鍔犺浇
  - 1-episode traceprobe
  - 4-episode fixed run
- 绗竴娆?traceprobe 鍙戠幇锛?
  - `water_return` 宸蹭慨濂?
  - `worksite_return` 浠嶄负 0
- 鏍瑰洜涓嶆槸 `WorksiteLayer` 鏈綋鍧忔帀锛岃�屾槸锛?
  - `GoalActionAssistCapability` 甯?agent 鐩存帴 pickup stick/stone
  - 鏃?`DropCapability` 杩樿兘鍦ㄥ悓 tick 鎶婂垰鎷垮埌鐨勬潗鏂欑珛鍒讳涪鎺?
  - `ThrowCarriedObjectCapability` 涔熶細鎵撴柇 stone logistics
  - `WorksiteReturn` 浠诲姟杩樺厑璁?nursery logistics 骞叉壈鏉愭枡娴佸悜
- 宸茶惤鍦颁慨娉曪細
  - `GoalActionAssistCapability` 鍦?`GatherStick / GatherStone / BuildWorksite` 涓嬫惡甯︽潗鏂欐椂浼樺厛鍥?remembered worksite锛屾病鏈?worksite 鍐嶉��鍥?remembered base
  - 鏂板 `GoalAwareDropCapability`锛屽湪 logistics/build goal 涓嬩笉璁╂櫘閫?drop 璺緞鎶?stick/stone 绔嬪埢鏀炬帀
  - `ThrowCarriedObjectCapability` 鍦?logistics/build goal 涓嬫姂鍒?stone throw
  - `MemoryAblationEval.cpp` 涓?`WorksiteReturn` 鍏抽棴 `nursery.enabled`
- 宸插畬鎴?focused 鍥炲綊娴嬭瘯銆侀噸鏂扮紪璇戙�乼raceprobe 涓?full run 楠岃瘉
- 4-episode full run 鍏抽敭缁撴灉锛坄data/runs/protagonist_memory_ablation_fixed/20260521-212657`锛夛細
  - `water_return`锛歜aseline / `no_episodic` / `no_social` = `162`锛宍no_spatial` = `67.5`锛宍no_goal` = `0`
  - `worksite_return`锛歜aseline / `no_episodic` / `no_social` = `0.5`锛宍no_spatial` / `no_goal` = `0`
  - `signal_response`锛歜aseline = `15.5`锛宍no_goal` = `0`锛屽叾浣欏彉浣撲粛鏈?`12.25~13`
  - `danger_avoidance`锛歚no_episodic` 鏄庢樉鍙樺樊锛坄survived 8 -> 6.25`锛?
- 褰撳墠鍒ゆ柇锛?
  - recent worksite bug 宸茬湡瀹炰慨濂?
  - `no_goal` 浠嶆槸鏈�绋冲畾鐨勫己 ablation
  - `no_spatial` 鍦?`worksite_return` 涓婂緢骞插噣锛屼絾鍦?`water_return` / `signal_response` 涓婅繕涓嶅寮?
  - 鍚庣画閲嶇偣搴旇浆鍚戣В閲婁笌浠诲姟 tightening锛岃�屼笉鏄啀璇佹槑鍏ュ彛鑳戒笉鑳借窇

### 11. 鎸囨爣璇存槑鍗曢〉宸茶ˉ榻愶紙2026-05-21锛?

- 宸查�愪釜鏍稿褰撳墠鐪熷疄瀛樺湪鐨勬寚鏍囪緭鍑轰笌鍙ｅ緞锛?
  - `fitness.csv`
  - `evolution.csv`
  - `protagonist_behaviors.csv`
  - `memory_ablation_results.csv`
  - `module_metrics.csv`
  - `advanced_stats.csv`
  - `emergence_audit.csv`
  - `comprehensive/*.csv`
- 宸叉柊澧炲彲鐩存帴鍙屽嚮鎵撳紑鐨勫崟椤佃鏄庯細`supporting/METRICS_FIELD_GUIDE.html`
- 椤甸潰鍐呭宸叉寜妯″潡鏁寸悊锛?
  - 璁粌涓绘寚鏍?
  - 涓昏琛屼负鎸囨爣
  - 璁板繂 / DNC / Ablation
  - 鐢熸�佹ā鍧楁寚鏍?
  - 鐮旂┒鍨嬬粺璁?
  - 鍏抽敭鍙傛暟涓庡疄鎴樺垽璇绘ā鏉?
- 杩欐鐗瑰埆婢勬竻浜嗗嚑绫绘渶瀹规槗璇鐨勫瓧娈碉細
  - `signal_emits` vs `signal_emit_events_avg`
  - `completed_worksites` vs `worksite_completion_events`
  - DNC 鎽樿瀛楁鈥滃彧鑳借緟鍔╄В閲婏紝涓嶇瓑浜庤蹇嗗凡鏈夋晥甯姪浠诲姟鈥?

### 12. memory ablation 浠诲姟 tightening + peer_signal_nearby bug锛?026-05-21锛?

commit `02d5a08`锛岄拡瀵瑰墠涓�杞?full run 鐣欎笅鐨勪袱涓垎绂诲急锛?

- **water_return**锛氭棫 `spawn_radius=26` 鍦?`kWaterSenseRadius=36` 鍐呮案杩滃彲瑙?+ `hydration_decay` 鍗曚綅鏄?absolute/s 涓嶆槸 ratio/s銆傛敼 spawn=42銆乮nitial=0.65銆乨ecay=0.6 鍚?baseline drank=207.5 / no_spatial=90.25锛垀56% drop, 7/8 骞叉陡锛夈�係patialMemory 鍥犳灉璇佹嵁骞插噣銆?
- **signal_response**锛氭敼 emit 闂撮殧 6s鈫?0s銆乪mitter 鎷夎繎鍒?nest 杈圭紭銆乺esponse 鍗婂緞 10鈫? / window 30s鈫?5s銆傚悓鏃朵慨浜嗕竴涓湡 bug 鈥?`peer_signal_nearby` 鍙湅鏈?tick emit锛?0s 闂撮殧涓?GoalManager 鍑犱箮姘歌繙閿欒繃锛宭istener 涓嶄細鍒?RespondSignal goal銆傛敼鎴愭壂 `last_signal_emit` + window 杩囨护鍚?events 浠庡叏 0 鈫?baseline 1.5 / no_spatial 1.75銆俧itness 缁村害 baseline 7.95 / no_spatial 4.37锛垀55% 娈嬩綑锛夈�?
- **閬楃暀**锛歴ignal_response events 缁村害浠嶅急锛?*鏍瑰洜涓嶆槸浠诲姟锛屾槸 fixed genome 璁粌鏃舵病鏈?signal_response 濂栧姳 鈥?policy OOD**銆倃ater spatial 鍒嗙骞插噣鏄洜涓?worksite_return 璁粌閲岀敤浜?spatial锛岃兘鍔涢儴鍒嗘硾鍖栵紱signal 鑳藉姏 task-specific锛屾棤娉曟硾鍖栥�?

涓嬩竴姝ワ細瑕佷箞閲嶈鍚?signal_response 濂栧姳鐨?genome锛岃涔堝湪 ablation summary 鎶?signal_response 鏍囪涓?"OOD evaluation, fitness-level separation only"銆?

### 13. Production World Lifecycle Spec 钀藉湴锛?026-05-22锛?

鐢ㄦ埛鎻愬嚭鍏抽敭鐨勬湰浣撹璐ㄧ枒锛氬鏋滀富涓栫晫瑕佹敮鎸?R-007 鑷姩鏅嬪崌闂幆锛岄偅"鍑洪棶棰?鏄笉鏄細瀵艰嚧娲讳綋闆嗕綋娑堝け銆佽缁冨畬鍐嶉泦浣撳洖鏉ワ紵杩欎笌 R-002 鎸佺画杩愯 + R-006 涓綋绾х敓鍛藉懆鏈熷ぉ鐒跺啿绐併�?

**缁撹宸插浐鍖栦负 spec**锛歚supporting/PRODUCTION_WORLD_LIFECYCLE_SPEC.md`

鏍稿績绔嬪満锛?

- **涓讳笘鐣屾案涓?reset**
- **璁粌姘歌繙鍦ㄥ埆澶勫仛**
- **鏂拌鑴夊彧鑳介�氳繃鍑虹敓鎴栬縼寰欒繘鍏ヤ富涓栫晫**

鐗╃悊鍥炬櫙锛?

- 涓夊眰涓栫晫骞跺瓨锛氳缁冩矙鐩掞紙鐢ㄦ埛涓嶅彲瑙併�乪pisode 鍖栵級/ 杈瑰璇曡繍琛屼笘鐣岋紙娆¤鍙銆佽繛缁繍琛岋級/ 涓荤敓浜т笘鐣岋紙涓昏鍙銆佹案涓?reset锛?
- 涓綋杩涘叆涓讳笘鐣屽彧鏈変袱鏉″悎娉曡矾寰勶細鐖舵瘝鍦ㄤ富涓栫晫绻佹畺锛堜富璺緞锛?+ 浠庤竟澧冭縼寰欒繃鏉ワ紙杈呰矾寰勶紝鍗曟 1-3 涓�佸湴鍥捐竟缂樺嚭鐜帮級
- 涓綋绂诲紑涓讳笘鐣屽彧鏈夊洓鏉″悎娉曡矾寰勶細鑰佹 / 鐥呮 / 鎴樻 / 闀挎湡鐢熺悊鍘嬪姏姝?
- incident 鈫?challenge 鈫?璁粌 鈫?杈瑰 鈫?杩佸緳 鈫?涓讳笘鐣岃矾寰?A 澶嶇敤锛屾瀯鎴愬畬鏁撮棴鐜?
- 浠讳綍"闆嗕綋娑堝け / 闆嗕綋鍑虹幇 / 涓讳笘鐣?reset"閮芥槸琚伐绋嬩笂绂佹鐨勯潪娉曡矾寰?

宸ョ▼鎰忎箟锛?

- 杩欎唤 spec 鏄?R-002 / R-006 / R-007 / 3D viewer 鍥涙潯闇�姹傜殑鍏卞悓鍦板熀
- 浠讳綍涓庢湰 spec 涓嶅彉閲忓啿绐佺殑璁捐涓嶅厑璁歌繘鍏ュ疄鐜伴樁娈?
- 褰撳墠浠ｇ爜璺濈 spec 鐩爣鎬佸緢杩滐紝涓讳笘鐣?/ 杈瑰涓栫晫 / 杩佸緳鍏ュ彛 / incident 褰曞埗 / 璋辩郴鎸佷箙鍖栭兘杩樻病寮�濮?
- 宸插湪 spec 搂 11 鍐欏嚭鍚庣画 W1~W6 宸ヤ綔椤哄簭锛屽鎺?`DEVELOPMENT_EXECUTION_GUIDE.md` Stage C / D / E

**鐏粷杈圭晫琛ヤ竵锛堝悓鏃ユ墿灞曪級**锛氱敤鎴疯拷闂?绉嶇兢娌℃潵寰楀強绻佽灏辩伃缁濇�庝箞鍔?锛屽凡鍦?spec 鏂板 搂 4.4 鐏粷鍦烘櫙澶勭悊 + 搂 7 鏂板 7 鏉＄伃缁濈浉鍏充笉鍙橀噺锛堝叡 17 鏉★級銆傝鐩栵細

- 4.4.1 杩佸緳鑰呯伃缁濓紙鏈�甯歌锛岃璁′笂鎺ュ彈锛屽彲閲嶈瘯锛岃繛缁?N 娆″け璐ュ崌绾?incident锛?
- 4.4.2 涓讳笘鐣屾煇 lineage 鐏粷锛堢湡瀹炰簨浠讹紝鍙粠 archive fork 閲嶈锛屼絾閲嶈鐗堟槸甯?`ancestral_archive_id` 鐨勬柊 lineage锛屽繀椤昏蛋 frontier 鈫?migration 閲嶆柊寮曞叆锛?
- 4.4.3 鏁翠釜鐗╃鐏粷锛堝叧閿?incident锛屼富涓栫晫涓嶇珛鍗冲～绌猴紝鐣欎竴涓?day-night + 瀛ｈ妭绐楀彛鐨勭敓鎬佸弽搴旀椂闂达級
- 4.4.4 涓昏鐗╃鍏ㄧ伃缁濓紙鎴忓墽楂樺厜锛屼富涓栫晫浠嶇劧杩炵画杩愯锛屼笉榛戝睆锛屼笉"璁粌涓绛夊緟"锛宎rchive 閲岀殑鏃?protagonist 閫氳繃 frontier 閲嶆柊瀛靛寲锛?

琛ヤ竵鍚庣殑鏍稿績绔嬪満锛?*鐏粷鏄悎娉曠殑涓栫晫鍙欎簨锛屼笉鏄け璐ョ姸鎬侊紱archive 姘镐箙淇濈暀浣嗕笉鑳界洿鎺ュ娲伙紱浠讳綍鐏粷閮戒笉浼氳涓讳笘鐣?reset銆?*

### 14. R-008 鑷暱鏈哄埗绮剧‘鍖?spec 钀藉湴锛?026-05-22锛?

鐢ㄦ埛杩介棶"濡傛灉涓嶇粰鍠濇按 capability锛宎gent 鑳戒笉鑳借繘鍖栧嚭鍠濇按锛熸枃鐚敮鎸佸埌鍝紵" 缁忔煡 Baker 2019 hide-and-seek / Wang 2023 Voyager / Sims 1994 / DIAYN / Option-Critic / Lazaridou-Foerster emergent communication 绛夋牳蹇冩枃鐚紝缁撹锛?*浠讳綍鏂囩尞閮芥病鏈夎瘉鏄?agent 鑳藉湪娌℃湁搴曞眰 primitive 鎯呭喌涓嬪嚟绌哄垱閫犳柊 capability**銆?

**缁撹宸插浐鍖栦负 spec**锛歚supporting/SELF_GROW_CAPABILITY_LIMITS_SPEC.md`

7 灞傚畾涔夛細

- L0 鍙傛暟寰皟 / L1 缁撴瀯鐢熼暱 / L2 绛栫暐缁勫悎锛氶粯璁ゅ彲杈撅紝涓嶇畻"鑷暱"
- L3 绛栫暐娑岀幇锛坔ide-and-seek 6 闃舵閭ｇ锛夛細鍙揪锛屾渶浣庨棬妲?鐪熻嚜闀?
- L4 鎶�鑳藉垎鍖栵紙DIAYN / Option-Critic锛夛細闇� brain 鏋舵瀯鐣?modular 绌洪棿
- L5 閫氫俊鍗忚娑岀幇锛坋mergent communication锛夛細闇�閫氫俊浠诲姟绔嬭捣鏉?
- L6 缁勫悎鎬ц兘鍔涳紙Voyager / Sims锛夛細闇� capability 鏀瑰師瀛愬寲
- L7 鍑┖鏂?capability / 鏂扮墿鐞嗭細**鐗╃悊涓嶅彲杈?*锛屽繀椤讳汉鍐?

R-008 鏈熷緟閫愰」钀藉眰锛?

- "鑷繁闀垮嚭鏂版妧鑳? 鈫?L3 + L4锛屽彲杈?
- "琛屼负鍒嗗寲 / 灞�閮ㄦā鍧楀寲" 鈫?L4锛屽彲杈?
- "閫氫俊 / 鍗忎綔妯″紡" 鈫?L5锛屽彲杈?
- 闅愬惈鏈熷緟"鑷繁闀垮嚭鏂?capability" 鈫?L7锛?*涓嶅彲杈?*

纭鍒欙細

- 浠讳綍"鑷暱 X"琛ㄨ堪蹇呴』鎸囨槑 Layer 缂栧彿
- L7 蹇呴』浜哄啓锛屼笉鍦ㄤ换浣曟枃妗ｆ壙璇?
- 浠讳綍鏈哄埗璇佹嵁閾惧繀椤诲寘鍚?`target_layer: L0~L7` 瀛楁

涓夋潯璺嚎锛?

- A 路 capability 閫氱敤鍖栵紙閫?1-2 涓敼鍘熷瓙锛孡6 瀹為獙鍊欓�夛級鉁?鎺ㄨ崘
- B 路 LLM-as-author锛圴oyager 椋庢牸锛夆潓 杩濊儗绁炵粡杩涘寲涓荤嚎
- C 路 淇 R-008 鏈熷緟鍐欒繘 spec 鉁?蹇呴』鍋?

---

## 杩涜涓?

### Phase 2 路 Memory V2锛堝熀纭�鎺ョ嚎宸叉仮澶嶏紝鍏堝喕缁擄級

- 宸插疄鐜帮細`SpatialMemoryBank` / `EpisodicMemoryBank` / `SocialMemoryBank` / `GoalMemory`
- 宸叉帴鍏ワ細`MemoryCognitionPerception`
- 宸插畬鎴愬綋鍓嶇紪璇戦敊璇慨澶嶏紝`neural-eco-protagonist` 閲嶆柊鍙紪璇?
- 宸查噸鏂拌窇閫?protagonist smoke
- 褰撳墠鍐崇瓥宸叉洿鏂帮細鍏堜笉鐩存帴璺冲埌瀹屾暣 `ProtagonistBrainV3`锛岃�屾槸鎸?`supporting/MEMORY_PHASE_A_EXECUTION_PLAN.md` 鍏堟妸鐜版湁 Memory V2 鎺ユ椿锛屽啀鍚戞洿澶ц剳缁撴瀯鎺ㄨ繘

### Phase CT 路 杩炵画鏃堕棿涓栫晫搴曞骇锛堝綋鍓嶉」鐩噸鐐癸級

褰撳墠鍑嗗鎸?`supporting/CONTINUOUS_TIME_WORLD_DESIGN.md` 鎺ㄨ繘锛?

- CT-0锛氭椂闂寸被鍨嬩笌鍏煎灞傦紙宸插畬鎴愶級
- CT-1锛歳untime 浠?`episode_ticks` 杩佸埌 `episode_duration_seconds`锛堝凡瀹屾垚锛?
- CT-2锛氶鎵?capability 杩炵画鎸佺画鏃堕棿鍖栵紙杩涜涓級
  - 宸插畬鎴愶細`move / drink / signal` 鐨?`dt` 涔樻硶璇箟鎺ラ�?
  - 宸插畬鎴愶細`EatCapability + ResourceLayer` 鏀逛负鎸?`eat_rate_per_second * dt` 鐨勯儴鍒嗘秷鑰?鎸佺画鎽勯
  - 宸插畬鎴愶細`SurvivalStatusLayer / InterventionDirectorLayer` 娈嬬暀 `per_tick` 鍙ｅ緞鍒囧埌 `per_second`锛屽苟淇濈暀 legacy 閰嶇疆鍏煎璇诲彇
  - 寰呯户缁細`chop / build / worksite credit / event queue` 鐨勬洿寮鸿繛缁寲琛ㄨ揪

### Phase B 路 DNC-forcing micro-task锛堝凡瀹屾垚鏈�灏忛獙璇侊紝2026-05-21锛?

- 宸叉柊澧?route-local `MemoryTrialLayer`锛歟pisode 寮�澶寸煭鏆傜粰鍑?one-hot cue锛岄殢鍚庢妸 protagonist 閫佸埌 choice hub锛屽繀椤昏浣?cue 鎵嶈兘鍦?left/right 涓や釜瀵圭О target 涓�夊骞舵嬁鍒?fitness bonus
- 宸叉柊澧?`MemoryTrialPerception`锛氬彧鍦?cue phase 鏆撮湶 2 缁存彁绀猴紝涓嶅鐢?`SignalLayer`锛岄伩鍏?agent 鑷繁鍙戜俊鍙锋妸浠诲姟姹℃煋
- 宸叉柊澧炶缁冮厤缃細`configs/protagonist_ecology_train_dnc_cue_choice.toml`
- 宸叉柊澧炴渶灏忓崟娴嬶細`tests/route_protagonist/test_memory_trial_layer.cpp`
- 宸茶ˉ route config 鍥炲綊娴嬭瘯锛歚tests/route_protagonist/test_protagonist_ecology_config.cpp`
- 褰撳墠鍒绘剰淇濇寔锛歚memory_cognition_enabled = false`銆乥ackground = 0銆佸叾瀹冪敓鎬佸眰鍩烘湰鍏抽棴锛屽厛鎶婁换鍔℃敹鏁涙垚鈥淒NC 璁颁綇鐬椂 cue 鈫?寤惰繜閫夎竟鈥濈殑绾蹇嗗熀鍑?
- 宸插畬鎴愭渶灏忛獙璇侊細Release 涓?`test_core` / `neural-eco-protagonist` 閲嶇紪閫氳繃锛沗MemoryTrialLayer.*` 3 涓崟娴嬮�氳繃锛涚煭 smoke锛? 浠?脳 1 episode锛夊彲杩愯骞朵骇鍑?`fitness.csv / evolution.csv`
- 楠岃瘉涓『鎵嬩慨澶嶄竴澶勭湡瀹炴帴绾?bug锛歚ProtagonistEcologyConfig::fromConfig()` 涔嬪墠婕忚 `world.signal.*`锛屽鑷?`world.signal.enabled = false` 涓嶇敓鏁堛�乵icro-task 閰嶇疆浼氬湪 runtime 閲岃Е鍙?`action_dim` mismatch锛涚幇宸茶ˉ parser 骞跺姞鍥炲綊娴嬭瘯
- 褰撳墠缁撴灉锛氱煭 smoke 鐨?`best_fitness = 24`銆乣min_fitness = -6`锛屼笌 `MemoryTrialLayer` 鐨?success/failure reward 瀵逛笂锛岃鏄庝换鍔?reward 璺緞宸茬湡姝ｆ帴閫氾紱浣嗚繖杩樹笉鏄�淒NC 宸插浼氫换鍔♀�濈殑缁撹
- 灏氭湭鍋氾細trace 鎸囨爣涓撻」瑙ｈ锛屼互鍙婃洿闀胯缁?ablation 鍘荤‘璁?DNC 鏄惁鐪熺殑鍦ㄨ鐢?

### Phase B+ 路 `ProtagonistBrainV3` 鏈�灏忓３灞傦紙杩涜涓紝2026-05-21锛?

褰撳墠绾︽潫宸茬粡鏄庣‘锛歚total_input_dim_`銆佺幇鏈?6 缁勫弬鏁?buffer銆乣ProtagonistDenseGpu` 鐨勭煩闃靛竷灞�銆乣ProtagonistEvolution` 鐨勬樉寮?crossover/mutate 鎺ョ嚎锛屾殏鏃堕兘灞炰簬 **load-bearing compatibility surface**锛屾墍浠ヨ繖涓�姝ュ厛鍋?*缁撴瀯鎷嗗３**锛屼笉鍋?`GenomeV2/V3` 鍗囩骇銆?

**宸茶惤鍦?*锛?

- 鏂板 `brain/ProtagonistBrainV3Components.h` / `brain/ProtagonistBrainV3Components.cpp`
- `ProtagonistBrain` 鐜板湪寮�濮嬫寔鏈夊苟缁忕敱杩欎簺缁勪欢缁勭粐鍓嶅悜锛?
  - `ObservationEncoder`
  - `MemoryQueryEncoder`
  - `BodyStateMemory`
  - `WorkingMemoryBank`
  - `BehaviorFusionTrunk`
  - `MotorCore`
  - `ActionHeads`
  - `InterfaceHead`
- `forward()` / `reset()` 宸插垏鍒版柊澹冲眰缁勪欢锛屼絾浠嶅鐢細
  - 鍘?`total_input_dim_ = external_input + dnc_read_vectors`
  - 鍘?6 缁勬潈閲?/ bias buffer
  - 鍘?DNC `decodeInterface()` 璺緞
  - 鍘?optional dense GPU fallback 璺緞
- 宸插紑濮嬫妸澹冲眰璁板繂鎶樺彔鍥炵幇鏈?learnable path锛?
  - `BodyStateMemory.summary()` 鐜板湪浼氬姞鍒?observation slice
  - `WorkingMemoryBank.summary()` 鐜板湪浼氬姞鍒?memory-query slice
  - 鍥犳涓よ�呭凡缁忚兘閫氳繃鍘?`in_hidden_weights_` 褰卞搷 controller 鍓嶅悜锛岃�屼笉闇�瑕佸厛鍗囩骇 genome buffer
- 宸茬户缁妸 working memory 寰�涓嬫父 action path 鍐嶆帴涓�灞傦細
  - `WorkingMemoryBank.summary()` 鐜板湪杩樹細璋冨埗 `motor_target`
  - 鍥犳 working memory 涓嶅彧褰卞搷 trunk input锛屼篃浼氱户缁奖鍝?`MotorCore -> ActionHeads / InterfaceHead`
- `routes/protagonist_ecology/CMakeLists.txt` 宸叉妸 `ProtagonistBrainV3Components.cpp` 鎺ュ叆 route 搴?
- 宸茶ˉ鏈�灏忓３灞傛祴璇曪細`tests/route_protagonist/test_protagonist_brain_v3_shell.cpp`
  - 鍙獙璇?`forward()` 鑳戒骇鍑哄姩浣滐紝骞朵笖 `WorkingMemoryBank / BodyStateMemory` 澹冲眰瀵硅薄瀛樺湪
  - 涓嶅瀛︿範鏁堟灉鎴栬涓虹粨璁哄仛浠讳綍鍒ゆ柇
- 宸茶ˉ learnable path 鎶ゆ爮娴嬭瘯锛?
  - `ProtagonistBrain.FeedsBodyAndWorkingMemoryIntoLearnablePath`
  - 鐢ㄥ悓 seed 鐨勪袱浠?brain 瀵圭収锛屽彧棰勭儹 body/working memory锛岃姹傚姩浣滆緭鍑哄彂鐢熷彉鍖?
  - `ProtagonistBrain.FeedsWorkingMemoryIntoLearnablePath`
  - 鍙鐑?working memory锛岃姹傚姩浣滆緭鍑轰篃鍙戠敓鍙樺寲

**褰撳墠鐘舵�?*锛?

- 杩欐壒 BrainV3 鏀瑰姩宸插畬鎴?*鏈�灏?build/test 楠岃瘉**锛?
  - Release 涓?`test_core` / `neural-eco-protagonist` 閲嶇紪閫氳繃
  - `ProtagonistBrain.ExposesMinimalBrainV3ShellState` 閫氳繃
  - `ProtagonistBrain.FeedsBodyAndWorkingMemoryIntoLearnablePath` 閫氳繃
  - `ProtagonistBrain.FeedsWorkingMemoryIntoLearnablePath` 閫氳繃
  - `MemoryTrialLayer.*` 涓?`ProtagonistEcologyConfig.ParsesSignalSection` 鍏抽敭鍥炲綊淇濇寔閫氳繃
- 姝ゅ宸茶ˉ涓�杞?**DNC cue-choice 鐭?smoke**锛?
  - 浣跨敤瑁佺煭鍚庣殑 `protagonist_ecology_train_dnc_cue_choice_brainv3_smoke.toml`
  - 浠?repo 鏍瑰惎鍔紝浜х墿钀藉湪 `data/runs/protagonist_dnc_cue_choice_brainv3_smoke/20260521-110925`
  - `fitness.csv` 缁х画寰楀埌 `best_fitness = 24`銆乣min_fitness = -6`
  - `protagonist_behaviors.csv` 涓?DNC 鎸囨爣缁х画闈為浂
- 鍦ㄦ帴鍏?learnable path 鍚庡張琛ヨ窇涓�杞悓閰嶇疆鐭?smoke锛?
  - 浜х墿锛歚data/runs/protagonist_dnc_cue_choice_brainv3_smoke/20260521-111856`
  - `Gen 1` 鍐嶆鍑虹幇 `best_fitness = 24`
  - `fitness.csv` 杩欐涓?`gen0=-6, gen1 best=24`锛岃鏄庣煭 smoke 浠嶉�氾紝浣?route 褰撳墠骞堕潪涓ユ牸閫?run 纭畾鎬?
- 鍦ㄧ户缁妸 working memory 鎺ュ埌 `motor_target` 涔嬪悗锛屽張閲嶈窇涓�杞悓閰嶇疆鐭?smoke锛?
  - 浜х墿锛歚data/runs/protagonist_dnc_cue_choice_brainv3_smoke/20260521-113010`
  - 缁撴灉浠嶆槸 `gen0=-6, gen1 best=24`
  - 璇存槑鏇存繁涓�灞傜殑鍏煎鎺ョ嚎娌℃湁鎶婁换鍔￠摼璺戝穿
- 鐜伴樁娈?`BodyStateMemory / WorkingMemoryBank` 铏藉凡杩涘叆鐜版湁 learnable path锛屼絾浠嶄笉鏄嫭绔嬪弬鏁板寲鐨勬柊涓昏矾寰?
- 褰撳墠鍙互璁や负鈥滅粨鏋勬媶澹虫垚绔嬧�濓紝浣嗚繕**涓嶈兘**璁や负 `BrainV3` 宸插畬鎴愭洿娣卞眰琛屼负鍗囩骇

---

## 寰呰В鍐抽棶棰樻竻鍗?

### P1 路 Trace / Replay / Resume

- [x] episode trace 杈撳嚭
- [x] protagonist checkpoint resume
- [x] checkpoint manifest 瀹屾暣璁板綍
- [ ] replay manifest 涓?3D 闈㈡澘鏁版嵁鏍煎紡绋冲畾鍖?
- [x] background species NEAT genome 搴忓垪鍖栦笌 resume
- [x] RNG state resume
- [x] innovation tracker resume
- [x] generation index resume
- [x] generation+1 resume semantics
- [x] background speciation state resume

### P2 路 Memory V2

- [x] 璁板繂绯荤粺鎬昏璁℃枃妗ｏ細`supporting/MEMORY_SYSTEM_MASTERPLAN.md`
- [x] Memory Phase A 鎺ョ嚎璁″垝锛歚supporting/MEMORY_PHASE_A_EXECUTION_PLAN.md`
- [~] WorkingMemoryBank锛圔rainV3 澹冲眰涓庢渶灏忛獙璇佸凡瀹屾垚锛屼笖宸查�氳繃杈撳叆鎶樺彔鏂瑰紡杩涘叆鐜版湁 learnable path锛涗粛鏈嫭绔嬪弬鏁板寲锛?
- [x] SpatialMemoryBank
- [x] EpisodicMemoryBank
- [x] SocialMemoryBank
- [x] GoalMemory
- [x] MemoryCognitionPerception
- [ ] ProtagonistGenomeV2
- [x] Spatial 璇箟鎷嗘Ы涓庡啓鍏ヨˉ鍏?
- [x] MemoryCognitionPerception 鎵╃淮鍒?Phase A 鐗堟湰
- [x] GoalMemory 鏈�灏忛棴鐜紙runtime rule-based goal refresh锛?
- [~] episodic/social query 鐪熸帴鍥?brain锛堝凡閫氳繃 `MemoryCognitionPerception` 鍋氬熀纭� readback锛屼絾 query 娣卞害鍜屼笓椤逛换鍔′粛寮憋級
- [~] memory ablation eval锛坰moke harness銆乫ixed-task C++ runtime銆?-episode traceprobe 涓?4-episode full run 閮藉凡瀹屾垚锛屽苟纭 recent `worksite_return` fix 鐢熸晥锛涘綋鍓嶅墿浣欑殑鏄洿寮鸿В閲娿�乼race 璇佹嵁涓庝换鍔″垎绂绘敹鍙ｏ級

### P3 路 鍥犳灉濂栧姳涓庡悎浣滀俊鐢?

- [ ] EventLineageTracker
- [~] ContributionLedger锛坵orksite/hunt 涓ゆ潯宸茶惤鍦帮紝signal credit 涓?lineage 浠嶇己锛?
- [x] worksite credit 閲嶆瀯
- [x] hunt credit 閲嶆瀯
- [ ] signal credit 閲嶆瀯
- [x] 璺繃鑰呬笉鍚冨垎楠岃瘉

### P4 路 閫氫俊璇箟

- [ ] scout-worker partial observability task
- [ ] danger warning task
- [ ] build request task
- [ ] signal mutual information metrics
- [ ] signal ablation eval

### P5 路 寮�鏀惧紡璁粌

- [~] BehaviorDescriptor锛堢幇浠?`BehaviorCharacterization` 褰㈠紡瀛樺湪锛?
- [x] NoveltyArchive
- [~] MAP-Elites archive锛堢绾?archive / report 宸叉湁锛屽皻鏈帴鍏?reproduction锛?
- [ ] EnvironmentGenome
- [ ] POETCoordinator

### P6 路 World Model

- [~] trace dataset builder
- [ ] observation-action predictor
- [ ] prediction-error curiosity
- [ ] world model latent input

### P7 路 灞傜骇鐩爣

- [ ] Manager head
- [ ] Worker head
- [ ] goal persistence
- [ ] long-chain task eval

### P8 路 杩炵画鏃堕棿涓栫晫妗嗘灦

鐢ㄦ埛鍦?2026-05-20 鎻愬嚭锛氬綋鍓嶄笘鐣屾槸 tick-by-tick 璋冨害锛宎gent 姣忓浐瀹?tick 鍋氫竴娆″搷搴旓紝鐪嬭捣鏉ヤ笉鍍忕幇瀹炰笘鐣岀殑杩炵画鏃堕棿杩囩▼銆?

鍚庣画闇�瑕佷笓闂ㄧ爺绌跺苟璁捐锛?

- [x] 杩炵画鏃堕棿涓栫晫璁捐鏂囨。锛歚supporting/CONTINUOUS_TIME_WORLD_DESIGN.md`
- [ ] `Tick currentTick()` 涓?`double currentTimeSeconds()` 鐨勫叧绯?
- [ ] `world.tick(dt)` 鍒?`world.advance(dt_seconds)` 鐨勮縼绉荤瓥鐣?
- [x] CT-0 鏃堕棿绫诲瀷涓庡吋瀹瑰眰
- [x] CT-1 runtime seconds 鍖?
- [ ] CTRNN protagonist brain锛氳繛缁缁忕姸鎬?`dx/dt`
- [~] 杩炵画鍔ㄤ綔寮哄害锛歮ove/drink/eat/chop/build/signal 涓嶅啀鍙槸绂绘暎鎸夐挳
- [ ] 浜嬩欢寮傛瑙﹀彂锛氱姸鎬佺Н鍒嗚揪鍒伴槇鍊艰Е鍙戯紝鑰屼笉鏄彧鍦?tick 杈圭晫瑙﹀彂
- [ ] reward 鏃堕棿绉垎锛氭寜鐪熷疄鎸佺画鏃堕棿/寮哄害缁撶畻
- [ ] 鏃?tick runtime 涓?continuous runtime 骞跺瓨瀵规瘮

褰撳墠鍐崇瓥锛氳繛缁椂闂存鏋跺凡鍓嶇疆涓哄綋鍓嶉」鐩噸鐐癸紱浼樺厛钀?CT-0 / CT-1锛屽啀缁х画娣卞寲 Memory V2 / credit / CTRNN銆?

### P9 路 Compute Scaling

- [x] `supporting/COMPUTE_SCALING_GPU_CPU_PLAN.md`
- [x] `Agent` decision / apply 涓ょ浉鎷嗗垎
- [x] `AgentLayer` per-world agent decision 骞惰
- [x] protagonist route outer episode pool 涓?inner decision threads 鑱斿姩璋冨害
- [x] `ProtagonistBrain` 鍙�?dense GPU backend + route 绾?CUDA CMake 鎺ョ嚎
- [x] 鏈満瀹屾暣 CUDA toolkit / `nvcc` 鍙敤鎬ф帴閫氾紙portable 璺緞鍦?`D:\NVIDIA\CUDA\v12.8\`锛?
- [~] protagonist dense GPU 璺緞鐪熸缂栧叆骞跺畬鎴?smoke profiling锛圕UDA build 鍙繍琛岋紝浣?camp-building benchmark 鏈樉绀鸿缁冧晶鏀剁泭锛?
- [~] CPU/GPU dense forward 瀵圭収 profile 涓庢棩蹇楋紙宸叉湁 1-generation wall-clock 鍩哄噯锛涗粛缂烘洿缁嗙矑搴?dense-forward profiling锛?

---

## 涓嬩竴姝?

1. `signal_response` 鏀跺彛涓嬩竴杞紙濡傞噸鍚級锛氭寜 audit 搂 7.5 鍒楀嚭鐨勬柟鍚戜箣涓�鎺ㄨ繘鈥斺�斿ぇ骞呮斁澶?listener reward 閲忕骇锛坄signal_response_dense_reward 1鈫?` + `signal_response_reward 1.5鈫?`锛夈�佹垨鍦?SignalResponse ablation task 鍐呮妸 `food_weight 4鈫?.5` 璁?food 涓嶅啀闇稿崰 fitness銆佹垨鍔?food spawn near emitter 璁╄繘 halo 涓庢椿涓嬫潵涓嶅啿绐併�佹垨杞寲 halo 12鈫?6m + window 15鈫?5s銆傚綋鍓?5 杞?v3鈫抳7 鏁版嵁寮虹儓鎸囧悜锛氫笉鏄?perception/reward channel 缂哄彛锛屾槸 task 鍏ㄥ眬姣斾緥澶辫　 + NEAT 30/60 浠ｆ帰绱㈡晥鐜囦笉瓒炽�?
2. 鎶?`Build / Hunt / Signal` 涓夋潯 credit 缁熶竴鎴愪竴濂?route-local `EventLineage / Contribution` 鍙ｅ緞锛岄伩鍏?communication 缁х画缂哄洜鏋滃綊鍥犮�?
3. 鍩轰簬鏂扮殑 communication 鎸囨爣涓?ablation锛屼紭鍏堝畬鎴愪竴鏉＄湡鐨勬垚绔嬬殑閫氫俊浠诲姟锛坄scout-worker` / `danger warning` / `build request` 涓夐�変竴鍏堟敹鍙ｏ級銆?
4. 鎶?`supporting/METRICS_FIELD_GUIDE.html` 缁х画浣滀负瑙ｉ噴灞傚熀搴х淮鎶わ紝鍚庣画 communication / lineage / lifecycle 瀛楁閮借鍚屾杩涘幓銆?
5. 鍦?cognition-social 涓荤嚎娌℃湁鏀跺彛鍓嶏紝涓嶉粯璁ょ户缁墿 `BrainV3`銆丟PU profiling銆佹寮忛暱璁�?D replay 鎴?live world銆?


## 2026-05-30/31 鎷熺湡楠岃瘉锛歟nv-perc 鍥犳灉锛圤FF 瀵圭収 + 纭畾鎬у seed 鐭╅樀锛�

浠诲姟锛堟嫙鐪熶富绾匡紝闈炴彁閫燂級锛氶獙璇�"鐜鎰熺煡 protagonist_environment_perception 鍦ㄧ敓瀛樺帇鍔涗笅鏄惁琚繘鍖栧洜鏋滈�夋嫨"銆傚寳鏋佹槦=鎷熺湡搴︼紱A/B 蹇呴』闆剁瀛︽敼鍔ㄣ�俰nbox/outbox 鍗忓悓锛氱粨璁哄啓 inbox锛屽喅绛栬�呭洖 outbox銆�

**Round 2锛堝崟 seed OFF 瀵圭収锛�**锛氫笌宸插畬鎴� ON锛坰eed50001 / dmg0.25 / cold30 / epg2 / 80浠ｏ級閫愯鍚岄厤銆佷粎鍏� env-perc 璺� OFF锛坉ata/runs/realism_pressure_long_off/20260531-015823锛夈�傜粨鏋滐細ON/OFF 鍙屽弻 harmony 7/7锛汷N avg_fitness 鏈�� +74%銆乥est +25%锛屼絾瓒嬬伀(active_fires)/宸ュ湴/閫犲叿鏃犲樊寮� 鈫� 璇氬疄鍒�"寮�/寮ユ暎鏀寔"銆�

**绾跨▼瑁佸喅锛堝疄娴嬶紝鍥炲簲"鏁板绛変环鎻愰��"寤鸿锛�**锛歟pisode pool(num_threads) 鏁板绛変环锛堝悓 seed gen0 浣嶅厓涓�鑷达級浣嗚 epg 灏侀《锛坋pg=2鈫抪ool=2锛夛紱in-world agent_decision_threads>1 **闈�**鏁板绛変环锛堝悓 seed gen0 鍋忕 58%锛夆啋 绉戝娣锋穯閲忥紝绂佸叆 A/B銆傛簮鐮� src/core/world/layers/AgentLayer.cpp:167-208 鍐欏洖涓茶涓旀寜 agent index 鏈夊簭锛屽垎姝ф潵鑷苟琛� decide() 闃舵鐨勫叡浜� scratch / beginTick 绔炴�侊紙娼滃湪姝ｇ‘鎬� bug锛夈��

**Round 3锛堢‘瀹氭�у seed 鐭╅樀锛屾帹缈� round_2 鍋囬槼鎬э級**锛氱敤纭畾鎬ч厤缃紙agent_decision_threads=1 鍘荤珵鎬� + num_threads=2 pool 鏁板绛変环锛夎窇 seed 50001/50002/50003 脳 ON/OFF 鍏� 6 run锛坉ata/runs/realism_det_*锛夈�傜粨鏋滐細鍏� 6 harmony 7/7锛涗絾 ON>OFF 璺� seed **涓嶄竴鑷�**鈥斺�攁vg_fitness AUC 浠� 1/3 seed ON 鑳溿�乵e_coverage gen79 浠� 1/3銆佸瓨娲� OFF 鍏� 3 seed 鈮� ON銆佽秼鐏�/宸ュ湴/閫犲叿鏃� ON 浼樺娍銆傗啋 **鍒ゅ喅锛氬綋鍓嶅帇鍔�(dmg0.25/cold30)涓� env-perc 鏈鍥犳灉閫夋嫨**锛況ound_2 鐨� +74% 鏄崟 seed 鍣０ + auto 闈炵‘瀹氶厤缃殑鍋囬槼鎬э紝纭畾鎬у seed 涓�璺戝嵆钂稿彂锛堟柟娉曡鑳滃埄锛岃瘹瀹�>杈炬爣锛夈�傚敮涓�寮变俊鍙凤細ON best_fitness 宄板�煎湪 50002/50003 鏄捐憲鏇撮珮(~13-14k vs ~7.6k)锛屼絾鏈墿鏁ｅ埌绉嶇兢绾� avg/瀛樻椿銆�

**CPU 鍚冩弧锛堢敤鎴风涓�浼樺厛绾э級= 瀹為獙绾у苟鍙戣В鍐�**锛氬崟 run 鍙� epg 灏侀《 + in-world 闈炵瓑浠峰弻闄愬彧鑳� ~2 鏍革紱6 涓嫭绔嬭繘绋嬪苟鍙� = ~10-11 鏍革紙鍗� run 5.5脳锛夈�乂RAM 宄板�� 2.5/8.1GB 鏃� OOM銆佹暣鐭╅樀 wall鈮堝崟 run銆傝繖鏄�"32 鏍稿悆婊�"鐨勬瑙ｏ紙杩涚▼闅旂銆佹暟瀛﹂浂椋庨櫓锛夛紝闈� run 鍐呯嚎绋嬨��

**Round 4锛堣繘琛屼腑锛�**锛氬喅绛栭棬"ON鈮圤FF鈫掑姞鍘�"鍒嗘敮銆傚崟鍙橀噺 thermal_damage_per_second 0.25鈫�0.5銆佸叾浣欏叏鍐荤粨锛屽悓纭畾鎬у seed 鐭╅樀锛坉ata/runs/realism_detP2_*锛夛紝淇� harmony 7/7锛圕7 涓嶇伃缁濅负纭ぉ鑺辨澘锛夈�傜敤浜庡垽鍒牴鍥�"鍘嬪姏涓嶈冻(b)"vs"缂栫爜澶矖(a)"锛屼簩鑰呴兘閫氬悜 Phase C銆�

**绾㈢嚎閬靛畧**锛氭湭鍔� reward/HRL 鏉冮噸銆佹湭鍔� epg銆佹湭纰� deep_protagonist锛涙墍鏈夌瀛� run 涓�寰� adt=1銆傞厤缃細tmp/layer1/det_{seed}_{on,off}.toml銆乼mp/layer1/detP2_{seed}_{on,off}.toml銆俤ecide() 绔炴�佷慨澶嶅垪涓� Phase C 宸ョ▼椤癸紙闈為樆濉炪�佷綆浼樺厛锛夈��

---

## 2026-05-31 节律拟真主线：Round 4-final / 5 / 6 / 7（判据已校正为"节律"，非 fitness）

**判据校正（用户指令）**：环境感知是拟真的必需件、永远开，验收不是"ON 打过 OFF 的 fitness"，而是生物对昼夜/天气/季节的感知是否转化为"真实节律"（相位锁定、且应是预判式而非纯机械滞后反应）。OFF 仅作阴性对照。fitness 降为附录。节律标准尺 = 谐波回归相位超前（phase-lead，lead 大于 +6s 视为预判）。

**Round 4-final（dmg0.5 加压 = 过压，被证伪）**：单变量 thermal_damage 0.25 到 0.5、6-run 确定性矩阵（realism_detP2_*）。结果：C1-C6 过，但 C7（不灭绝）6 个全 FAIL —— 主角在 dmg0.5 下几乎每代灭绝（存活 0-2），ON/OFF 一起死。节律：ON 有 corr(光,速度) 约 +0.3~0.4，但 OFF 一样有，且 gen0 已有 corr 约 0.67~0.73 = 纯机械耦合（亮度直接影响移动物理），非感知。结论：蛮力致死压只杀主角、不筛感知，排除"压力不足(b)"；瓶颈指向"可存活的选择梯度缺失" + 编码。

**Round 5（A 诊断 + Step1）**：查 trace 发现"冷"在 cold_temp_threshold=30 下是恒定全局耗血（core_temp 八成时间低于阈值，无回暖喘息窗），故降 dmg 无用、主角硬扛冻死。Step1 = 把 cold_temp_threshold 30 降到 22，使冷只在最冷时段触发 = 昼夜/季节相位锁定、空间可规避（营火 warmth_radius=14 把 core_temp 拉到 ambient+20）的"可规避低谷"。12 代 smoke：C7 复活（每代存活 24-46/48），每代仍死 5-24 只 = 真实选择压（非 trivially 全活）。

**Round 6（th22/dmg0.3 确定性矩阵 + 首个诚实阳性）**：6-run（seed 50001/2/3 × ON/OFF，80 代，adt=1+pool 可复现，realism_detP2b_th22_*）。harmony 全 6 个 7/7 PASS（C7 存活 24-43/48，C6 回到 0.40-0.52）。节律（phase-lead 标准尺，仅主角，gen79 对 gen0）：趋火通道 ON 在 core_temp 最低点之前约 11-12s 把趋火拉到峰值、3 seed 一致（fire_phi 约 0.95×3）；OFF 是到最冷点才趋火（反应式/同相）；gen0 无节律。= 首个 ON 专属、随进化涌现、跨 seed 可复现的"感知冷 -> 提前趋火"预判节律。但很弱：日周期只解释趋火变异 R2 小于等于 0.08，活动量通道仍纯机械(ON=OFF)。

**Round 7（判别诊断：rise vs plateau，进行中）**：决策 round_6 选最便宜、零结构风险的候选 3 —— 把选择延长到 160 代，看趋火预判 R2/振幅是否随更多代继续上升（涨=编码够用、继续选择）还是 plateau（平=编码是天花板、才开新血脉锐化）。工程点：原拟从 gen79 checkpoint 续跑，但引擎 full-resume 校验要求背景物种数量等于配置初始值，而背景种群经 borderland 进化后数量已变（pack_hunter 到 450 等），续跑直接报错；续跑需改引擎+重编译（超安全范围）。决策本就允许等长重跑兜底，且 adt=1 确定性 = 从头跑到 160 代精确复现 gen0-79 再延伸到 159，科学等价。配置：tmp/layer1/detP2c_th22_{seed}_{on,off}.toml（generations=160，tail_generations=20 抓 gen140-159，max_episodes_per_generation=1 省盘），输出 realism_detP2c_th22_*。曲线点：gen0/gen79（detP2b 已有）+ gen145/gen155（本轮尾段）。新血脉编码 spec 已并行预设计、按决策"先不提交"暂存待命。

**红线遵守（持续）**：未动 reward/HRL 权重、未动 epg、未碰 deep_protagonist；所有科学 run 一律 adt=1；物理调参（cold 阈值/dmg）属合法、reward 重加权禁止；改输入维=新血脉（需显式 PR + smoke）。


---

**Round 7 EOD 收尾（2026-05-31 UTC 07:35）**：决策者在 outbox 写 EOD handoff（今日收尾、不再开新长跑、更新交接文档）。candidate 3（gen→160 rise/plateau 诊断）矩阵进行中、未跑完：6 run（3 seed × ON/OFF，th22/dmg0.3，adt=1 确定性，realism_detP2c_th22_*）全活到 gen 24-25/160。处置 = 默认后台继续跑（WMI 脱钩，不随 SSH 会话死），明早新执行者直接续读进度；若关机/停电，adt=1 确定性保证从 gen0 等长重跑逐位复现、零数据损失（checkpoint 因背景物种数不匹配不可被引擎续跑）。R2/phase-lead 曲线待 gen140-159 trace 完成后由 build_aggs_p2c.ps1 + phase_harmonic.py 取。round_7 结论已写 inbox（自归档，未等 decision_round_7）；交接 note 已更新到 v6。下次第一步 = gen159 取趋火 R2 曲线判 rise（编码够用、继续选择）/ plateau（编码天花板、开新血脉 cand1+2）。红线不变（不靠 reward 逼节律、改输入维=新血脉、C7 地板、harmony 7/7、adt=1 确定性、fitness 仅附录）。

---
## [Phase C 鍓嶇疆浠诲姟] 鍚屾鎵归噺 eval锛圙PU 鎻愰�燂級鈥� 瑙� docx/SYNC_BATCHED_EVAL_PHASE_C_PREREQ.md
- 鍐冲畾锛圝ohn 2026-05-31锛夛細Phase C 寮�濮嬪墠钀藉疄"eval 鍒囧悓姝ユ洿鏂� + GPU 鎵归噺鍓嶅悜"鎹㈠崟 run 鎻愰�燂紱鍋氭垚 route 绉佹湁銆佸鍏变韩 AgentLayer 鍙檮鍔犲紡 flag-gated銆乫lag 鍏虫椂 deep_protagonist 閫愬瓧鑺備笉鍙樸��
- 鐜扮姸锛歜atched 鑴戝墠鍚戝凡閫愪綅淇ソ锛坈ommit 5958f25锛屽崟娴� MultiTick worst diff=0锛夛紱浣� batched=鍚屾鏇存柊 != 寮傛涓茶 eval锛屾棤娉曢�愪綅涓�鑷达紝闇�涓�娆℃�ч噸绔� baseline锛坆c_v9/v12+det 鐭╅樀锛�+ 閲嶉獙 harmony7/7+瓒嬬伀棰勫垽鑺傚緥銆�
- 鍓嶆彁锛欳UDA 鍏堣窇閫氾紙nvcc 瀹炰綋鍦� G:\ai\nvidia\bin\nvcc.exe锛岀幇 configure 鏈惎鐢級銆�



---

## 2026-12-06 CTM-lite 鐢熸�佹暣鍚堢嚎锛坉evin-3039571b锛夆�� 寤鸿+鐏�+澶氱墿绉嶅叡瀛�

**涓荤嚎鎴愭灉锛堟湰鍒嗘敮 devin/1796482847-ctm-lite-recurrent-memory锛孭R #11 鏈悎骞讹級**锛�

- strict 寤鸿閾惧凡绋冲畾锛氬簱瀛樺褰� lineage 30 浠� 316 閫佹枡/52 寤烘垚锛屾渶鍚� 5 浠� 10/10 episode 鏈夐�佹枡锛�4stick+2stone 闇�姹備笅 8 涓昏鍚屾椂 assembly銆佸缓鎴愬嵆杞悜涓嬩竴宸ュ湴銆�
- 娣峰悎寤虹瓚绫诲瀷鎶曠エ鏈夊洜鏋滆瘉鎹細52/52 娆″伐鍦版縺娲绘湁涓昏鎶曠エ銆佹棤 fallback锛涘洓绫诲缓绛戯紙Wall/Shelter/Storage/Lookout锛夊潎鐪熷疄寤烘垚杩囥��
- 鐏淮鎶や笌寤鸿鍙叡瀛樹絾涓嶇ǔ锛歴eed143/144 浣庡鍔变笅涓杩炵画 18-28 閫佹枡 + 11-13 娆＄伀缁存姢锛屾湯灏句粛鏈夋尝鍔ㄣ��
- 鐢熸�佹暣鍚堬細mate-seek/鍏钩绻佹畺/packseek/cave-refuge/juvenile-provisioning/楗ラタ瑙呴/娣峰悎妞嶇墿鐢熸�佷綅/椋熻厫瀵诲案/鍚岀鏀诲嚮鎺掗櫎宸插苟鍏ャ�傜兢浣撻槻寰★紙鍗婂緞10/姣忕洘鍙�0.15/涓婇檺0.6锛岃繎鎴�+鎹曠寧鍙岄�氶亾锛夋槸鏈�澶у崟姝ョ獊鐮达細seed155 鍒� 183 閫佹枡/33 寤烘垚绾綍锛屾竻閬撳か鍦ㄩ珮瀵嗗害涓嬪娲伙紝pack 绌洪棿鐔� 0.46鈫�0.88銆�
- 鐗╃杩佺Щ鏈哄埗锛坈02e5894+f46fc1c锛夛細checkpoint 缁鍙紩鍏ユ柊鐗╃涓虹Щ姘戠缇わ紙fresh NEAT锛夛紝缂哄け妲戒綅鑻ョ鐩樻湁鍩哄洜缁勫垯鎷掔粷闈欓粯鏇挎崲銆俿eed157 瀹炴満楠岃瘉锛歳abbit 浣滀负绗� 8 鐗╃娉ㄥ叆 gen771 checkpoint锛実en778 宸插叏鍥惧垎鏁ｏ紙entropy 0.90/spread 93锛夈��
- 杈圭紭鏆撮湶鑽掑師锛�556601c+18365ea锛夛細margin15/drain0.05 宸插惎鐢紱edge push 鍚庡悓姝ュ埛鏂版礊绌寸姸鎬併��

**褰撳墠杩愯**锛歴eed157 ecorabbit1锛坮abbit 绉绘皯+杈圭紭鏆撮湶锛夛紝gen772-795銆傚缓璁惧湪杩佺Щ鍒濇湡鍋忓急锛�4/1/0 閫佹枡锛夊緟瑙傚療鏄惁鎭㈠銆�

**宸茬煡鏈В**锛�
- 鎹曢鑰� corner_fraction 浠嶉珮锛坅pex 0.62/ambush 0.54锛夛紝杈圭紭娴佸け鏈�兼暎锛沘pex 鏍锋湰浠� 800锛堟帴杩戠伃缁濊竟缂橈紵锛�
- 寤鸿琛屼负瀵圭幆澧冩壈鍔ㄦ晱鎰燂紝鐢熸�佹暣鍚堟瘡鍔犱竴灞傞兘鏈夐�傚簲鏈�
- 灏忓瀷鐗╃闀� episode 鎸佺画鎬т粛鏄煭鏉�


**seed157/158/159 缁锛�2026-12-06 12:55锛�**锛�
- seed157锛坮abbit绉绘皯+杈圭紭鏆撮湶drain锛夛細24浠� 153閫佹枡/30寤烘垚/382鐏�/419瀛樻椿锛況abbit姹�31鈫�47绻佽崳锛�8鐗╃鍏卞瓨銆�
- seed158锛堝悓涓栫晫寤剁画gen791-820锛夛細29浠� 199閫佹枡/36寤烘垚锛沢en818 ep1 鍗昬pisode寤烘垚3宸ュ湴銆�9绫荤敓鐗�144涓綋鍚屽満锛堝洖鏀� pe_gen818_rabbit_replay.html 宸插彂鐢ㄦ埛锛夈��
- seed159锛坋coedge1锛� inward_push=2.0 寮�鍚級锛氭祴璇曚腑锛岀洰鏍囬�兼暎杈圭紭鎹曢鑰咃紝gen819 checkpoint 缁埌 845銆俽un鐩綍 data/runs/protagonist_ctm_h256_ecoedge1銆�
- 鍏抽敭閬楃暀锛氭崟椋熻�卌orner鑱氶泦銆乤pex姹�=1杩戠伃缁濄�佸缓璁句粛鏈夋尝鍔紙gen819鏇�0/0锛夈��
- 鐣欒█鏉挎湰鏈烘ˉ涓嶅彲鐢紙local宸ュ叿璋冪敤寮傚父+鐢ㄦ埛鏈哄櫒鏂繛锛夈��


**seed159/160 缁锛�2026-12-06 13:10锛�**锛�
- seed159 ecoedge1锛坕nward_push=2.0锛夛細25浠� 238閫佹枡/45寤烘垚/350鐏�/509瀛樻椿鈥斺�斿巻鍙叉柊绾綍銆備絾鍐呮帹鏈不濂芥崟椋熻�卌orner鑱氶泦锛坧ack 0.59/ambush 0.57锛夛紝鍘熷洜锛氳竟缂樼寧鐗╄鍓婅兘锛屾崟椋熻�呭湪杈圭紭鎵撶寧鏄悊鎬ц涓猴紝鐗╃悊鎺ㄥ姏鏃犳晥銆俹mnivore corner鍗囪嚦0.58寰呰瀵熴�俽abbit浠嶆渶鍋ュ悍锛坋nt0.95/姹�40锛夈��
- seed160 ecoedge2 杩愯涓細gen843 checkpoint缁埌880锛岀函绋冲畾鎬ф祴璇曟棤鏂板彉閲忋�俽un鐩綍 data/runs/protagonist_ctm_h256_ecoedge2锛屾棩蹇� logs/ctm_h256_ecoedge2_seed160.log銆�
- 娉ㄦ剰鏁欒锛氱敓鎴愮画璁厤缃椂鐢� runs_dir 鍚嶅仛鍏ㄥ眬鏂囨湰鏇挎崲浼氳浼� resume_checkpoint_path锛堣矾寰勫惈鍚屽悕鐩綍锛夛紝宸茬姱涓夋锛涘簲鏁磋姝ｅ垯鏇挎崲鍚� realpath 楠岃瘉銆�
- review 澶勭悊锛欱UG_cb43319dd_0001锛坰eed159璺緞閿欒锛夊凡鍦� 18b1693 淇銆�


**seed161/162 缁锛�2026-12-06 13:50锛�**锛�
- seed161 econedge1锛堣竟缂樻毚闇插叏鍏筹級锛�25浠� 218閫佹枡/38寤烘垚/350鐏紝寤鸿淇濇寔绾綍绾с�傛崟椋熻�呰钀藉亣璁炬楠岀粨鏋滃鏉傦細omnivore corner 0.58鈫�0.22-0.45 鏄庢樉鏁ｅ紑銆乸ack entropy 鍗囪嚦0.77-0.78锛屼絾 ambush corner 鍙嶈�屽崌鍒�0.64-0.74鈥斺�斾紡鍑昏�呯殑杈圭紭/瑙掕惤鍋忓ソ鍙兘鏈韩灏辨槸鐢熸�佷綅锛堝畧鏍緟鍏旂瓥鐣ワ級鑰岄潪鐥呮�併�傜粨璁猴細杈圭紭鑷姪椁愬亣璇撮儴鍒嗘垚绔嬶紝鎹曢鑰呰仛闆嗘槸娣峰悎鍥犵礌銆�
- seed162 ecoscale1 杩愯涓細涓栫晫浠�200m鎵╁埌260m锛�1.7x闈㈢Н锛夛紝鍚宑heckpoint缁埌gen940锛屾祴璇曠敓鎬佸湪鏇村ぇ涓栫晫鏄惁淇濇寔銆俽un鐩綍 data/runs/protagonist_ctm_h256_ecoscale1銆�


**seed162/163 缁锛�2026-12-06 14:20锛�**锛�
- seed162 ecoscale1锛�260m澶т笘鐣岋紝1.7x闈㈢Н锛夛細36浠� 245閫佹枡/36寤烘垚/508鐏�/710瀛樻椿鈥斺�旂敓鎬佹垚鍔熻縼绉诲埌澶т笘鐣屼笖寤鸿閫熷害鏈檷銆傜墿绉嶇┖闂村垎鏁ｆ敼鍠勶紙apex corner 0.07/椋熻崏0.17/灏忛噰闆�0.21/鍏�0.30锛夛紱鎷ユ尋涓昏鏄皬涓栫晫artifact銆傚洖鏀� pe_gen938_bigworld_replay.html 宸插彂鐢ㄦ埛銆�
- seed163 ecoapex1 杩愯涓細apex count 1->2/max_living 2->5锛屾祴璇曢《绾ф崟椋熻�呰兘鍚︽仮澶嶅熀鍥犲鏍锋�э紙姹�=1鏃犱氦鍙夊鏍锋�э紝NEAT澶辨晥锛夈�俽un鐩綍 data/runs/protagonist_ctm_h256_ecoapex1锛岀洰鏍噂en975銆�
- 娉ㄦ剰锛�260m涓栫晫GPU鍒╃敤鐜囬檷鑷�82%宸﹀彸锛堜笘鐣宻im CPU鐡堕鍔犲墽锛夈��


**seed163/164 缁锛�2026-12-06 14:55锛堿PEX 姝讳骸铻烘棆鐮磋В**锛�
- apex 鐏粷鏍瑰洜鏄洓灞傚彔鍔� bug锛�(1)鎹曢鑰呮棤 mate-seek锛�(2)濞佽儊鎵弿鏈烦杩囪嚜韬�/鍚岀瀵艰嚧姝讳唬鐮侊紱(3)apex 鍋滄璺濈9>绻佹畺鍗婂緞8锛�(4)鏈�鏍规湰鈥斺�旂画璁姇鏀�=min(姹�,涓婇檺)锛屾睜=1姘歌繙鍙埛1鍙紝鍗曡韩鏃犳硶鏈夋�х箒娈�=姝讳骸铻烘棆銆�
- 淇锛氭崟椋熻�� mate-seek锛坅pex鍗婂緞180锛�+ 鎵弿鎺掗櫎鑷韩鍚岀 + local_radius 6.5 + 鍏嬮殕琛ュ簳鏈哄埗锛堟睜<鍒涘鏁版椂鍏嬮殕琛ヨ冻锛屽悗浠ｅ彉寮傚啀澶氭牱鍖栵級+ fitness 鎸夊寲韬暟骞冲潎锛堥槻鍏嬮殕鍒峰垎锛夈��
- seed163 缁撴灉锛歛pex 姹� 1鈫�9 鍘嗗彶鏂伴珮涓旀寔缁闀匡紱寤鸿 258閫佹枡/45寤烘垚/521鐏�/635瀛樻椿=骞冲巻鍙茬邯褰曘��35浠ｃ��
- seed164 ecofoodweb1 杩愯涓細gen971 缁埌 1010锛岃瀵熷畬鏁撮鐗╃綉锛堝惈椤剁骇鎹曢鑰咃級鐨勯暱鏈熻皟鑺傛晥搴斻�俽un鐩綍 data/runs/protagonist_ctm_h256_ecofoodweb1銆�

## 2026-12-06 晚：涌现研究转型 —— 通讯否定性结果 + 围猎压力工程

### seed166（ecosignal1, gen1069→1094）：廉价信号假说被否决

- 实验处理：signal_emit_reward 0.04→0，emit_energy_cost 0.01→0.02，其余不变。
- 结果：发射量完全不变（每 episode 7.4-9 万条，12 主角每 tick 双通道饱和发射），与 seed165 基线持平。
- 结论：奖励+成本的浅层调控对饱和输出无效——成本占能量收入不到 5% 选择压感觉不到；无约束连续输出会漂移到饱和。通讯涌现需要接收者收益结构（先有接收者进化出听，发射才有意义），纯成本路线是死路。
- 意外收获：建设 25 代 212 送料/36 建成，史上最强节奏。垃圾信号奖励农场关闭后选择压更集中。

### 围猎压力机制（pack-hunt pressure，commit d5606af + b19c248）

- 设计：大型食草动物对单挑伤害倍率 0.15（厚皮），受害者周围 8m 内每多一只捕食者 +0.35，上限 1.2。能量收益同乘倍率（否则 solo 白吃肉压力失效，review 漏洞修复）。
- 哲学：不给合作奖励，只让不合作就吃不饱。
- 预测二选一都是真分化：(a) pack hunter 进化出聚拢围猎；(b) 放弃大猎物改吃小动物。
- seed167（ecopackhunt1, gen1091→1125）已开跑。

### seed167（ecopackhunt1, gen1091→1124, 33 代）判决：空间聚拢成功，时间同步未现

- 联合攻击同步率 vs 零模型：0.34-0.71（对照 0.54），无上升——时机协同未进化出来。
- 但空间利用显著变化：受害者 8m 内有 2+ 只捕食者的攻击占比 20.8%→33.5%（3+ 只的从 6.3%→18.9%，三倍）；群猎者聚群指数 0.57→0.38；大型食草 0.81→0.75（猎物也开始抱团应对）。
- 建设未受干扰：279 送料/49 建成，继续新高。
- 研究推论（涌现三条件框架）：(1) 感知通道——捕食者无法感知"同伴正在攻击该猎物"；(2) 收益梯度——已到位；(3) 前置空间结构——已就位。或第四路径：猎物中介同步（受害者逃跑反应作为公共刺激）。
- 33 代太短。seed168（ecopackhunt2, gen1123→1200, 77 代长跑）不变量续跑，给纯进化公平机会。若仍不动，下一步加受害者围攻状态感知通道（代价：捕食者基因池重置）。

### seed168（ecopackhunt2+3, gen1123→1199, 77 代长跑）判决：空间合作形态进化中

- 尾部四连 episode：2+ 捕食者在受害者 8m 内的攻击占比 15%→37%→49%→65% 单调上升（对照 21%）；3+ 围猎最高 33%（对照 6%）。
- 群猎者聚群指数 0.57（对照）→0.38（33代）→0.27/0.08（77代）——近乎单团行动。
- 时间同步率 0.54→0.67，方向正确但非决定性。定位：原始合作（空间凝聚+猎物趋同），尚无分工/夹击证据。
- 大型食草聚群 0.81→0.71-0.81，猎物侧响应弱于捕食者侧。
- 建设无干扰：packhunt 链累计 600+ 送料/120+ 建成。
- 决策：变量不动，seed169（ecopackhunt4, gen1199→1300, 101 代）续跑观察收敛还是继续上升。
- 工程发现：该架构训练为 CPU 负载（CTM 前向在 CPU），GPU 加速仅在 CfC batched 线；VM 2 核已是瓶颈。

### seed169-173：围猎判决、尖叫机制与方向性听觉（2026-12-06 深夜）

- seed169（百代）：之前报的上升趋势是噪声误读（同代多 episode 是并行评估不是时间序列）。诚实结论：210 代压力下时间协同未稳定进化；唯一持续信号是大型食草 herd 聚群 0.81→0.67-0.74。方法论教训已记录。
- 密度实验 seed170：狼 max_living 6→16，基因池 7 代 14→49 爆炸。
- 受害者尖叫机制（distress scream）：被动零输出 capability，猎物受伤在 ch1 惨叫。seed171 首轮 48 代：惨叫 3000+/episode 但捕食者无响应。
- 根因：SignalPerception 无方向性，只有强度+时间导数。锁定感知瓶颈精确位置。
- 方向性听觉实装：DirectionalSignalPerception 感知信号场梯度方向。追加式输入兼容理论上可行但 checkpoint 形状校验拦截；改走迁移 de novo：编辑 checkpoint_state.toml 移除 background_species 条目即触发移民机制（注意：是 checkpoint_state.toml 不是 manifest.json）。
- seed173（ecodenovo1, gen1367→1420）：主角 lineage 保留 + 8 背景物种带方向听觉白手起家。若围猎协调出现则是方向听觉关键性的铁证。

### seed173-174：方向性听觉 de novo 实验首轮判决（2026-12-06 晚）

- 输入补齐机制（padInputs）实装并验证：append-only 扩展可携老基因组续训，配置开关 allow_checkpoint_input_padding 默认关闭防错位。review 三 finding 全结案。
- seed173 de novo 52 代：8 物种全活（食草92/群猎41/omnivore89/兔49），herd 重进化（0.69，可重复性+1）。
- 惨叫响应：未过滤检验 4/4 episode 正对齐，但存在追猎混淆；严格旁观者检验（5-20m 排除攻击者）后效应缩水但未归零：3/4 正（均值+0.05），1/4 负。诚实结论：微弱迹象，未定论。
- 方法论教训：惨叫响应检验必须排除攻击者本人，否则追猎方向污染测量。
- 围攻事件方差巨大（一 episode 86% 攻击有 3+ 捕食者在场 vs 另一 15%）不稳定。
- 主角建设在 de novo 世界变弱但存活（最后10 episode 25 送料）。
- seed174（gen1419→1480）检验进化梯度：若选择压存在，对齐度应随世代增强——这是判决性检验。

### seed174 判决 + 激励结构分析（2026-12-06 深夜）

- 进化梯度检验阴性：60 代后旁观者惨叫对齐度无增强（gen1418 均值 delta +0.011 vs gen1478 +0.008），方向性听觉单独不足以让响应进化。真实负面结果，感知假说削弱。
- 关键机制数据：猎物交战时长中位数 1330-1890 tick——**交战很长，旁观者有的是时间加入**，"来不及加入"假说排除。
- 深层洞察：猎物过饱和（食草92/兔49/小采集81）——solo 唾手可得的食物到处都是，合作围猎没有边际价值。**猎物丰度杀死合作激励**；且小猎物是激励漏洞：大猎物难solo但捕食者可以只吃兔子/小采集。
- 理论对应：自然界合作狩猎在猎物稀缺或单杀不可能时才进化。
- seed175（gen1479→1540）：激励梯度锐化实验（base_mult 0.10，per_predator 0.50）——但这不解决小猎物漏洞，更干净的设计应是专性食肉。记录这个张力：每加一层工程，"涌现"就更像编排。

### seed175 激励锐化：强信号但未定论（2026-12-07 凌晨）

- gen1538-39 旁观者对齐 delta：+0.173/+0.058/+0.191/+0.181（此前两轮均值仅 +0.01）——均值跳升 10 倍。但 before 值显著为负推高 delta，且 gen1538 两 episode 绝对值近零、gen1539 双正——可能是噪声也可能是刚萌芽。
- 空间汇聚检验阴性且暴露测量混淆：惨叫后 8 秒声源 8m 内捕食者数不增反减（所有 episode）——但猎物逃跑+攻击者跟随使声源位置失效，静态声源测量整体存疑。
- 测量质量已成为该研究线瓶颈：需改为追踪"受害者当前位置"或做"近处惨叫 vs 远处惨叫"同 episode 对照。
- 归因不明：效应无法区分"更多世代"vs"激励变化"——严格需同代有无对照，算力不允许。
- seed176（gen1539→1600）复验：若对齐持续/增强则为真，回落则判定噪声。

### 惨叫响应线最终判决：阴性结果（2026-12-07 凌晨）

- 个体内时间锁定检验（终极设计：旁观者 5-25m、追踪受害者实时位置、同个体前后对照）：**全部 5 个 episode 的 after-before delta 均为负**（-0.096 ~ -0.155）。惨叫后旁观者对受害者的朝向对齐不升反降。
- 此前所有阳性读数（v1-v3 检验）均被证明是测量假象：追猎污染、负基线膨胀、几何混淆。**通讯驱动的合作引导线在 170+ 代内是阴性结果**。
- 测量方法 saga 的教训：(1) 必须排除攻击者 (2) 静态声源位置无效（猎物移动）(3) 需要个体内前后对照 (4) 正对照组（远距离/无惨叫）不可少。v4 是合格设计。
- 剩余未检验假设：激励漏洞（小猎物过饱和，pool 99-120）；进化时间尺度不足。通讯线暂时搁置，不沉没成本。
- 研究重心判断：转向已有更强底物的方向（protagonist 社会/分工），或将专性食肉作为最后一个通讯线实验。

### 攻击矩阵：激励漏洞比预想更深（2026-12-07）

- gen1539 攻击矩阵：群猎者攻击目标 omnivore 22004 >> herb 13469 > smallforg 4333 > rabbit 2464。**群猎者主攻对象是没有围猎加成的杂食动物**——合作激励只覆盖大型食草（archetype 1），而杂食又多又慢，机会主义捕食压倒合作目标。
- 小型猎物漏洞存在但较小（rabbit 2464）。真正的激励漏洞是杂食动物。
- 社会关系底物核查：近距离合作分刷送其实仅限"在激活工地内"（并非纯站位），但存在性>贡献性，且 12 人单一营地结构上注定人人互刷——差异化结构需要 pairwise 矩阵记录才能测量。hostility 通道干净（纯伤害驱动）。
- herd 功能检验初步：中心/边缘与受击频率相关性不一致（+0.198/-0.072），保护功能未证实。
- 下一步设计判断：围猎加成改为猎物体型依赖（越大 solo 惩罚越重），让合作在整个大型猎物谱系上成立，而非单一物种。

### seed176-177：通讯线关闭 + 激励漏洞检验阴性（2026-12-07 上午）

- seed176 复验：v4 检验全 4 episode 强负（-0.14~-0.23），惨叫响应三重确认不存在，通讯引导线正式关闭存档。
- seed177 漏洞检验：杂食上限 22→8 后，群猎攻击结构如预期转移（omni 22004→697，herb 升至 10771 主导）——**但合作指标反而下降**：proximity exploitation 26%/13%（vs 此前峰值 68-90%），3+ 围攻 2-4% 低于对照。
- 结论：**猎物稀缺/食谱转移也不产生合作**。250+ 代跨压力/激励/通讯/稀缺全部设计，合作狩猎均未涌现。
- 深综合：激励工程无法 bootstrap 合作，因为系统中猎物不有效逃逸——solo 追击成功率已经够高，协调没有边际回报。剩余唯一未检验假设：**逃逸/围堵动力学**（solo 追得上则无人需要合作；只有包围能堵截时协调才有真实回报）。需新机制实现。
- seed178（gen1659→1740）：同条件延续，测试稀缺选择 regime 是否需要更长孵化时间。
- 备选研究重心：逃逸动力学机制实现（最高价值）；pairwise 社会矩阵（protagonist 结构分化）；herd 功能严格检验。

### seed179：逃逸压力实验（核心假说检验，2026-12-07）

- 发现两段式逃逸机制：猎物 burst（全速 0.4s）后 rest（冻结 2.5s）——84% 时间静止是 solo 必追上的真正原因。burst 期猎物速度(1.8×1.7≈3.06)>狼(2.0)，但太短。
- 关键推论：围堵回报在几何上已经存在（逃跑方向上的拦截），但 burst 不产生持续分离，solo 总能再接触。**真正的缺口是"猎物无法彻底逃脱 solo 追击"**。
- seed179 零代码实验：burst_s 0.4→1.0、rest_s 2.5→1.2——猎物大部分时间在快速逃逸态。预测：solo 追击失败率升→捕食者饥饿压力→协调围堵产生真实回报。风险：猎物太能跑→捕食者灭绝（tightrope）。
- 判决指标：交战时长分布上移 + pack proximity exploitation + 捕食者池存活。
- seed178 在 gen1719 终止（60 代稀缺 regime 孵化，作为逃逸实验基线）。

### seed179 逃逸压力阴性 + 300代总复盘（2026-12-07）

- review 抓到配置级 bug：两段式逃逸从未启用（默认 false），首轮 seed179 空跑；修复后重跑。
- seed179 判决：proximity exploitation 15.6%/4.9% 不升反降，捕食者池 46 稳定（没饥饿压力）——逃逸压力也没有产生合作。
- **300+ 代六系设计全部阴性**：围猎压力/密度/通讯+方向听觉/激励锐化/猎物稀缺/逃逸压力。"需要更多时间"是不可证伪借口，拒绝再拿它当解释。
- 战略复盘新判断：瓶颈可能不是环境而是**认知**——NEAT 反应式大脑无法表征合作计划。注意：受害者-交战感知通道其实从未试过（惨叫是被动噪声信号，与精确交战状态不同），且 padInputs 已让输入扩展成本骤降——这是环境线最后一个低成本实验。
- 更深备选：转向主角线（CTM 循环记忆大脑认知更丰富），主角联合狩猎奖励 8.0 从未触发过一次——认知底物更好的地方合作也许更有戏。
- seed180（gen1779→1860）：逃逸 regime 延续孵化，保持算力不空转，为下一步机制实验保存进化连续性。

### seed181：围堵力学实验——最强理论候选（2026-12-07 中午）

- 关键机制发现：猎物逃逸方向只由**最近威胁**决定——被包围时朝最近威胁的反方向跑，从缺口逃脱，**围堵在几何上没有任何回报**。这是 300 代阴性最可能的深层原因。
- 向量求和逃逸已实现（flee_vector_sum）：逃逸方向=所有威胁的逆距离加权斥力之和，对向威胁矢量抵消→**被包围猎物净逃逸速度坍缩**——纯几何捕获，猎物侧零认知负担。solo 追击不受影响（2m 单威胁全速）。
- 这是唯一能给协调提供直接边际回报的结构：包围堵截 vs solo 追丢。前六系设计阴性都可能归因于"围堵无回报时合作无意义"。
- seed181（gen1779→1860）：逃逸物理相同的基线上仅改逃逸几何。判决指标：围攻时捕获成功率、proximity exploitation、pack 池健康度。
