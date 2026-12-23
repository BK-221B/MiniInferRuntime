# CPPWeeK — 12 周 C++ 并发与推理服务实战（V3）

> **当前唯一执行主计划**：[docs/AI-Infra-12-Weeks-v3.md](docs/AI-Infra-12-Weeks-v3.md)  
> **W8–W11 本机模型与服务说明**：[docs/local-server.md](docs/local-server.md)（已提前编译好 `llama-server` 并下好 `qwen.gguf` 存于 `_artifacts/`，本机 `8080` 被 GitLab 占用，实测使用 `18080`）

## 目录结构（源码 / 题包 / 学习中间产物彻底分离）

```text
/home/fq/CPPWeeK/
├── docs/                       # 主计划与文档（入 Git）
│   ├── AI-Infra-12-Weeks-v3.md # 【V3 主计划】
│   ├── local-server.md         # W8-W11 本机试验说明
│   └── archive/                # 归档的 V1 / V2 计划，避免干扰
├── practice/                   # 【V3 官方题包与验收夹具】（只读参考，入 Git）
│   ├── check.py                # W3-W5 轨迹验收器
│   ├── cases/ & expected/      # 7 组公开用例（按 V3 原则先手算再对照）
│   ├── stream.sse              # W8 合成 SSE 分片流
│   └── optional/probe.py       # W8 自写计时后的复核探针
├── notes/                      # 你的手算、预测与实验复盘（入 Git）
│   ├── review_template.md      # 每次实验复制使用的复盘页模板
│   ├── w01_queue_shutdown.md   # W1 今晚 60 分钟空白推演与复盘页
│   └── w08_baseline_precheck.md# 此前已验证的 llama-server 18080 端口与基线备忘
├── src/                        # 【你亲手写的 C++20 核心实现】（空白起步，不预写答案）
│   ├── queue/                  # W1-W2 有界队列与所有权审计
│   ├── replay/                 # W3-W5 离线逐轮调度回放器（目标：replay）
│   ├── runtime/                # W6-W11 真实线程、SPSC、SSE 客户端、背压调度器
│   └── CMakeLists.txt
├── tests/                      # 【你亲手写的失败用例与回归测试】（默认 5s 外部超时）
│   └── CMakeLists.txt
├── labs/                       # 工具链冒烟测试与早期独立实验
├── scripts/clean_artifacts.sh  # 磁盘查看与清理（保护 vendor 与 models）
├── CMakeLists.txt              # 顶层统一 CMake（C++20 / ASan / TSan / 5s 超时）
├── CMakePresets.json           # debug-asan / debug-tsan / relwithdebinfo 一键预设
│
└── _artifacts/                 # 【中间产物隔离区：全部不入 Git，随时可清理】
    ├── build/<preset>/         # CMake / Ninja 中间构建产物
    ├── bin/<preset>/           # 编译出的可执行文件（queue_test / replay 等）
    ├── vendor/llama.cpp/       # 已编译好的 llama-server（W8-W11 直接用）
    ├── models/qwen.gguf        # 已下载的 Qwen2.5-0.5B Q4_K_M（W8-W11 直接用）
    ├── runs/                   # 实验日志与 .sse/.jsonl 原始记录
    ├── perf/ & scratch/        # perf.data 与临时草稿
```

## 日常高频命令

```bash
# 1. 编译并运行测试（ASan / TSan 分开构建，CTest 默认带 5s 超时且 TSan 自动 setarch -R）
cmake --preset debug-asan && cmake --build --preset debug-asan && ctest --preset debug-asan
cmake --preset debug-tsan && cmake --build --preset debug-tsan && ctest --preset debug-tsan
cmake --preset relwithdebinfo && cmake --build --preset relwithdebinfo

# 2. 手动给易卡住的单测加外部超时（超时判失败）
timeout 5s ./_artifacts/bin/debug-asan/queue_test
timeout 5s setarch x86_64 -R ./_artifacts/bin/debug-tsan/queue_test

# 3. W3-W5 轨迹验收（将数字换为 3 / 4 / 5）
python3 practice/check.py ./_artifacts/bin/debug-asan/replay 3

# 4. 磁盘占用检查与清理中间构建产物（不会删除已备好的 llama-server 和模型）
./scripts/clean_artifacts.sh --status
./scripts/clean_artifacts.sh --build
```
