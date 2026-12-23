# W1 基线记录（baseline.md）

> 每次正式实验前先核对本页固定条件；若修改模型、线程数、槽位数或版本，记录新的版本行。

## 1. 环境与服务配置

| 项目 | 值 |
| :--- | :--- |
| 日期 | 2026-12-22 |
| 系统与硬件 | Ubuntu 22.04.5 LTS · VMware · Intel Core Ultra 5 225H · 8 vCPU · 15 GiB RAM · 无独显 |
| `llama.cpp` Commit | `726e634cfb82f96a1c9ff11e77cdb1fd63550fa0` (`llama.cpp 1.2.0-dev` / `ggml 1.3.0`, `-march=native` + OpenMP) |
| 模型文件与 SHA256 | `_artifacts/models/qwen.gguf` (`Qwen2.5-0.5B-Instruct Q4_K_M`, 468 MB)<br>`74a4da8c9fdbcd15bd1f6d01d621410d31c6fc00986f5eb687824e7b93d7a9db` |
| 启动命令（8080 被本机 GitLab 占用，改用 18080） | `./_artifacts/vendor/llama.cpp/build/bin/llama-server -m _artifacts/models/qwen.gguf -ngl 0 -c 4096 -np 2 -t 4 -tb 4 --metrics --host 127.0.0.1 --port 18080` |
| 实际上下文分配 / 槽位 / 线程日志 | `llama threadpool init, n_threads = 4`<br>`load_model: initializing, n_slots = 2, n_ctx_slot = 2048, kv_unified = 'false'`<br>（注：W2 查详细层数/KV 头数/KV 显存分配时可加 `-lv 4` 启动日志） |

## 2. 首次混合负载对照（n=20，c=1 / 2 / 4，tokens=32，仅验证通路）

> 负载组成：每 5 条中 1 条长输入（short ≈ 30 prompt tokens，long ≈ 564 prompt tokens，各生成 32 tokens，`cache_prompt: false`）。

| 并发 c | 总耗时 (s) | 短请求 TTFT P50 / P95 / Max (ms) | 长请求 TTFT P50 / P95 / Max (ms) | 整体输出速度 (tok/s) | 错误数 | 原始日志路径 |
| :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| 1 | 18.99 | **126.1 / 136.7 / 137.0** | 1834.7 / 2005.1 / 2033.7 | 33.70 | 0/20 | `_artifacts/runs/20261222-181450-c1.jsonl` |
| 2 | 15.94 | **209.5 / 260.2 / 270.2** | 2114.5 / 2168.3 / 2176.3 | **40.14** | 0/20 | `_artifacts/runs/20261222-181450-c2.jsonl` |
| 4 | 16.25 | **2977.6 / 3592.7 / 4908.9** | 3030.9 / 4629.7 / 4906.0 | 39.39 | 0/20 | `_artifacts/runs/20261222-181450-c4.jsonl` |

**第一次只回答一个问题**：从并发 1 加到 4 后，短请求的等待时间和整体输出速度分别怎样变化？
- **整体输出速度**：从 `c=1`（33.70 tok/s）到 `c=2`（40.14 tok/s）提升约 **+19.1%**（填满 2 个并行槽位）；继续加到 `c=4`（39.39 tok/s）后**不再增长甚至略降**，说明本机 4 线程 + 2 槽位吞吐已饱和。
- **短请求等待时间（TTFT）**：`c=1 → c=2` 仅温和上升（P50：126 ms → 210 ms）；但 **`c=2 → c=4`（超过槽位数 `np=2`）时彻底雪崩**：短请求 TTFT P50 从 126 ms 暴涨至 **2978 ms（23.6×）**，P95 飙至 **3593 ms（26.3×）**，短请求几乎和长请求一样慢（2.98s vs 3.03s）——呈现典型的**队头阻塞 + 槽位排队**现象。
- 注：本轮每组仅 20 条样本，只验证观测链路，不作为优化定论。

## 3. 单条流式请求生命周期时间点标注

参考 `_artifacts/runs/w01-server.log` 中 task 45（长输入 564 tokens → 输出 32 tokens）：

| 阶段 | 客户端是否可见 | 对应字段 / 实测参考 |
| :--- | :---: | :--- |
| 提交请求 | 可见 | `probe.py` `t_start` |
| 服务端排队 | **待埋点** | 仅客户端可见 TTFT，无法直接把 `ttft_ms` 拆分成“排队等待”与“Prefill 计算”，需结合服务端时间戳/日志 |
| 处理输入（Prefill） | 服务端返回 | `timings.prompt_ms`（如短输入 ~88 ms / 29 tok，长输入 ~1840 ms / 564 tok ≈ 306 tok/s） |
| 生成首个 token | 近似可见 | `probe.py` `ttft_ms`（首个非空 SSE 文本片到达时刻） |
| 持续输出（Decode） | 可见 + 服务端返回 | `first_to_last_ms` + `timings.predicted_ms`（如 ~501 ms / 32 tok ≈ 62 tok/s） |
| 结束 / 断流释放 | 客户端可见结束，后端释放**待埋点** | `slot release` 日志可见释放；客户端主动断开后后端是否继续生成留待 W6 专门验证 |

## 4. 真实岗位核对（3 条目标岗位 + 1 条传统 C++ 岗位）

| 岗位 / 地点 | 核心工作内容 | 硬性门槛 | 薪资口径 | 我当前缺少的证据 |
| :--- | :--- | :--- | :--- | :--- |
| 岗位 1（推理服务） | | | | |
| 岗位 2（AI 平台后端） | | | | |
| 岗位 3（C++ 高性能服务） | | | | |
| 对照：传统 C++ 岗位 | | | | |

## 5. 本周四行复盘
- 我原本预测……
- 实际数据是……
- 我能排除……，还无法排除……
- 下次只改变……
