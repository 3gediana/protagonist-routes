# xiao 迁移脚本（校服务器 /data/zht/neural_eco）

2026-12-05 首次迁移验证通过。流程：

1. 本地打包白名单源码：`tar -czf dp_src.tar.gz CMakeLists.txt AGENTS.md README.md .gitignore src include configs tools scripts docs handoff cmake night_manifest_d9_arch.txt`
2. `xiao.py put` 上传源码包 + checkpoint（.pt 和 .pt.opt 都要）
3. libtorch 2.11 cu128 Linux 版用 `xiao_pdl.sh` 六路并行分块下载（GitHub/直连单线只有 ~2.8MB/s，6 路能到 ~15MB/s；GitHub git clone 在 xiao 不通，tomlpp/spdlog 也走本地下载+上传+FETCHCONTENT_SOURCE_DIR）
4. `xiao_build.sh` 构建：cmake 3.31 本地装在 tools/，关键 cmake flags：
   - `-DDP_BUILD_VIEWER=OFF`（无 X11 dev 库，不编 raylib）
   - `-DDP_USE_BUNDLED_CUDART=ON`（系统 nvcc 11.5 太旧触发 caffe2 FATAL_ERROR；libtorch 自带 cudart，预定义 torch::cudart 跳过检测）
   - `-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS/SPDLOG=...`（GitHub 不可达）
5. `xiao_smoke.sh` 纯推理冒烟；`xiao_traintest.sh` 真训练验证（PPO 更新+存档）

## 已验证（2026-12-05）

- Linux 编译通过（GCC 11.4，修复：嵌套 Config 默认实参 → 委托构造函数）
- CUDA 可用，Windows 存档跨平台加载 OK（tolerant load 按设计处理跨代架构差异）
- n_envs=4 真训练 2573 steps/s，PPO 更新+存档全部正常
- 坑：`d9_tp.pt` 原始文件本身损坏（训到最后一次 save 时进程被杀，zip 无 central directory），与迁移无关。用存档前先用 python zipfile 验证。
- xiao.py 守卫：不许 `..` 路径、不许 pkill（用 `xiao.py kill <pid>`）、nohup 后台会导致 ssh 挂起但进程照跑
