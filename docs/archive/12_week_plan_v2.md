# 12 周进阶计划｜从 C++ 计算框架到大模型推理服务（执行主计划）

**第 2 版（融合 C++ 底层并发强化）· 在职执行 · 每周 5 小时 · 个人项目预算 0 元起**

> **环境与产物隔离约定**：
> - 机器条件：Ubuntu 22.04 LTS · VMware 8 vCPU · 15 GiB RAM · 无独显 · 磁盘剩余 ~5.5 GiB。
> - 源码入 Git：`MiniInferRuntime/`、`labs/`、`probe.py`、`docs/`、`notes/`、`scripts/`、`CMakeLists.txt`、`CMakePresets.json`。
> - 中间产物隔离到 `_artifacts/`（不入 Git）：
>   - `_artifacts/vendor/llama.cpp/`：`llama.cpp` 源码与 Release 编译产物
>   - `_artifacts/models/qwen.gguf`：示例测试模型权重
>   - `_artifacts/runs/`：压测原始 `.jsonl` 与 `.log`
>   - `_artifacts/build/` & `_artifacts/bin/`：CMake 三套预设（ASan / TSan / RelWithDebInfo）输出
> - **与第 1 版的融合点**：以第 2 版真实推理服务为主干；在 **W5–W7 C++20 编码期**定向强化 Cache Line 对齐、原子状态机内存序（`acquire/release` + CAS）、有界阻塞队列与 ASan/TSan 排错，培养既能写关键路径、更能审查 Agent 并发代码的能力。

> **12 周要回答的问题**  
> 长短请求混跑时，能否让短请求更快看到第一个字，同时控制长请求等待时间、总吞吐损失和断流后的资源占用？如果不能，哪条证据说明应该保留原方案？

---

## 先安排好时间

- 工作日两晚各 1 小时：第一晚读一条调用链、写预测；第二晚实现最小改动和测试。周末 2.5 小时做对照实验，最后 30 分钟记录结果或核对岗位。
- 加班周只做 90 分钟：跑一组对照、记一个结论、留下一条可继续的命令。下一周顺延，不用熬夜补课。
- 沿用 `MiniInferRuntime` 名称。用现成 `llama-server` 推理，C++20 只写真正需要控制的调度、状态机取消与背压逻辑，Python（`probe.py`）负责回放和统计。所有实验使用合成数据，不带出公司代码、日志、客户提示词或密钥。
- 个人实验不要求租 GPU、买显卡或订阅新服务。CPU 数据只用于解释本机现象，不拿虚拟机数据预测 GPU 成本。

---

## 第一次动手｜先得到一行真实结果

以下命令已适配本仓库的 `_artifacts/` 产物隔离目录（保持项目源码区干净）：

**1. 准备 CPU 服务（源码与编译产物放 `_artifacts/vendor/llama.cpp`，模型放 `_artifacts/models/`）**

```bash
mkdir -p _artifacts/vendor _artifacts/models _artifacts/runs
git clone --depth 1 https://github.com/ggml-org/llama.cpp.git _artifacts/vendor/llama.cpp
git -C _artifacts/vendor/llama.cpp rev-parse HEAD
cmake -S _artifacts/vendor/llama.cpp -B _artifacts/vendor/llama.cpp/build \
  -G Ninja -DCMAKE_BUILD_TYPE=Release -DGGML_CUDA=OFF -DLLAMA_CURL=OFF -DLLAMA_OPENSSL=OFF
cmake --build _artifacts/vendor/llama.cpp/build --target llama-server -j 2
# 下载模型（若直连 HuggingFace 慢，可将 huggingface.co 替换为 hf-mirror.com）
curl -fL --retry 2 -o _artifacts/models/qwen.gguf \
  https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/qwen2.5-0.5b-instruct-q4_k_m.gguf
sha256sum _artifacts/models/qwen.gguf
```

**2. 终端 A 启动（仅监听本机，固定 4 线程、2 并行槽位；本机 8080 被 GitLab 占用，改用 18080）**

```bash
./_artifacts/vendor/llama.cpp/build/bin/llama-server \
  -m _artifacts/models/qwen.gguf -ngl 0 \
  -c 4096 -np 2 -t 4 -tb 4 --metrics --host 127.0.0.1 --port 18080
```

**3. 终端 B 在项目根目录执行**

```bash
curl -fsS http://127.0.0.1:18080/health
python3 probe.py -n 3 -c 1 --tokens 8
stamp=$(date +%Y%m%d-%H%M%S)
for c in 1 2 4; do
  python3 probe.py -n 20 -c "$c" --mix \
    > "_artifacts/runs/$stamp-c$c.jsonl" 2> "_artifacts/runs/$stamp-c$c.log" || break
  cat "_artifacts/runs/$stamp-c$c.log"
done
```

**第一次只回答一个问题**：从并发 1 加到 4 后，短请求的等待时间和整体输出速度分别怎样变化？每组 20 次只验证链路，先别依据这个样本优化。

---

## 12 周执行清单

### 第 1–4 周｜看见真实的推理负载

**W1　建立可重跑的基线**
- [ ] 跑通上面的命令。把版本、模型哈希、虚拟机内存、线程数、槽位和启动命令写入 `notes/baseline.md`。
- [ ] 选一条流式请求，标出提交、排队、处理输入、生成首个 token、持续输出和结束。观察不到的时间点标成“待埋点”。
- [ ] 找 3 条成都或可接受地点的真实岗位，记下工作内容、硬性门槛、薪资口径及自己缺少的证据。保留一条传统 C++ 岗位作比较。

**W2　解释 Prefill、Decode 和 KV Cache**
- [ ] 固定并发 1，对比短、长输入（`--mode short` vs `--mode long`），再把 `--tokens` 从 16 改为 64。对照服务端 `timings`，解释哪段耗时影响首字，哪段影响持续输出。
- [ ] 从启动日志取层数、KV 头数、头维和缓存精度。对普通 GQA 且 K/V 维度相同的模型，按每 token 约 `2 × 层数 × KV头数 × 头维 × 每元素字节数` 估算。再按实际分配的 token 容量核对日志，区分权重量化、KV 精度和额外开销。
- [ ] 交付一页容量说明，写出“并发翻倍时，哪些内存随之变化，哪些共享”。

**W3　验证连续批处理到底做了什么**
- [ ] 沿 `llama.cpp` 的 `tools/server/server-queue.cpp` 到 `server-context.cpp` 的 `update_slots()` 跟一轮更新，画出旧请求退出、新请求加入的时机。
- [ ] 固定客户端并发 4、槽位 2、相同输入，分别显式使用 `--cont-batching` 和 `--no-cont-batching`。各跑三轮，交替顺序，检查实际输出 token 数。
- [ ] 用一张时间线解释按窗口收集请求与在生成过程中补入新请求的区别。若结果反直觉，写出下一条验证假设。

**W4　定位第一次拥塞，决定后面学什么**
- [ ] 保持槽位不变，扫描客户端并发 1、2、4、8。记录短、长请求首字延迟，整体输出速度、失败率以及服务端 `/metrics` 可用的队列或槽位指标。
- [ ] 只有客户端时间时，别把全部首字延迟都算成排队。对比服务日志或加一处时间戳，给出至少两个可能原因和一个排除方法。
- [ ] **检查点**：能否复现一个瓶颈？如果运行时主要花在模型执行，先改线程数或批参数做单变量实验。第 5–6 周调度器保持离线练习，不强行接入。

---

### 第 5–8 周｜发挥已有的调度、RPC 和推流经验（融合 C++20 底层并发内功）

**W5　写一个可以被证伪的调度策略（+ Cache Line / 锁粒度训练）**
- [ ] C++20 在 `MiniInferRuntime` 中实现独立准入调度器，输入请求 ID、到达时刻、预计输入长度、截止时间，输出接纳、等待或拒绝。用普通锁或单线程事件循环起步，并关注计数/状态字段的缓存局部性与 `alignas(64)` 防伪共享。
- [ ] 对照 FIFO 与“短输入优先，等待超过阈值则优先处理最老请求”。固定两槽、队列上限和同一到达序列。至少覆盖全短、长短混合、长请求在短请求持续到达时等待三种场景。
- [ ] 交付确定性回放测试和调度轨迹。请求级准入只能决定谁先进入服务，不能代替引擎内部逐 token 组批。

**W6　处理取消、超时和资源归还（+ C++ 内存模型 / 原子状态机 CAS / ASan+TSan）**
- [ ] 明确 `Queued → Running → Finished / Cancelled / TimedOut`，允许排队时取消。写清终态由谁提交、谁确认底层停止、何时能复用槽位。用 `std::atomic` 状态机（CAS + `acquire/release` 内存序）确保终态唯一提交，并在笔记里说清为什么不能全用 `relaxed`。
- [ ] 测试排队取消、推流中断、重复取消、完成与超时同时触发、服务关闭。断开客户端后追踪后端是否仍在生成。
- [ ] 分开跑 `ctest --preset debug-asan` 和 `ctest --preset debug-tsan`。验收要求每个请求只进入一次终态、无重复归还、停止后占用槽位归零。

**W7　把慢客户端和过载纳入实验（+ 有界阻塞队列与背压）**
- [ ] 用现有 HTTP 库或薄适配层把测试流量送到 `llama-server`，设置上游并发上限和有界输出缓冲（练透有界队列 + `condition_variable` 虚假唤醒/优雅关闭 + 背压）。若只做离线版，对回放器注入慢消费者，另做一次真实断连观察。
- [ ] 模拟一个消费者暂停读取以及突发到达。测普通请求是否被拖慢，统计拒绝、超时、取消、峰值缓冲量和恢复所需时间。
- [ ] 写出一条过载规则及副作用。不要静默丢弃中间 token，也不把快速拒绝计入成功延迟。

**W8　用数据决定要不要上线**
- [ ] 选择一个改动，同一负载做 A/B。若真实接入调度器，让两组都经过同一适配层，记录外层和引擎各自的等待。若未接入，分别报告调度仿真与真实服务参数实验。
- [ ] 事先写明取舍。示例目标：短请求 P95 首字延迟降低 15%，整体输出吞吐下降不超过 5%，长请求 P95 不恶化超过 10%，错误率不升。样本不足时不下结论，未通过就保留基线。
- [ ] **检查点**：出一页决策记录，包含选择、证据、反例和回滚条件。再找 3 条岗位，核对项目能否回答岗位真实问题。

---

### 第 9–12 周｜从单机结果走向工程判断和职业选择

**W9　补齐 GPU 与主流引擎的认知差距**
- [ ] 只追踪 vLLM v1 的 `Scheduler.schedule` 和 `KVCacheManager`，画出一轮 token 预算分配、块申请失败与释放路径。
- [ ] 对照 W2–3，解释计算量、内存带宽和 KV 容量分别可能如何限制吞吐。列出迁移到 GPU 后必须重测的三项，不拿虚拟机数据预测 GPU 成本。
- [ ] 可选项：有已授权 GPU 才在实际引擎重跑一组长短混合请求；时间有限跳过 CUDA 手写算子、PD 分离和多卡通信。

**W10　让 Agent 做一次有边界的性能优化**
- [ ] 先自己写瓶颈假设和验收标准，留出一组未参与调优的突发负载。让 Agent 看基线，提出两个解释并实现其中一个小改动。
- [ ] 自己审查数据竞争、请求所有权、测试是否被改写、是否缩短输出或增加拒绝。独立重跑原负载和留出负载。性能用 `relwithdebinfo` 构建，必要时用 `perf` 或应用时间戳。
- [ ] 记录一条采纳或否决 AI 建议的证据及引入的维护成本。只有发现锁争用且确认是单生产者、单消费者时才考虑 SPSC。

**W11　把实验结果换成业务能听懂的数字**
- [ ] 假设目标是 95% 的短请求在约定时间内出现首字，计算每分钟满足该目标且完成输出的成功请求数。说明高峰期能接多少请求、超出后如何降级。
- [ ] 没有真实账单就报告每千次达标请求所需的机器小时，明确仅代表测试环境资源占用估算。
- [ ] 用合成数据写一页内部改进提案（现象、用户影响、最低成本验证、监控和回滚）。

**W12　复现、表达、判断下一步**
- [ ] 从干净目录按 README 重跑最小实验。保留配置、原始记录、测试、对照表和一张架构图。
- [ ] 录一次 5 分钟项目讲解：讲清哪个指标变好了、谁付出了代价、哪个判断被推翻、线上出问题如何回退。
- [ ] 选 2 个匹配岗位写定制简历，做一次在职试水或模拟面试，根据反馈决定下一轮投入。

---

## 实验口径与复盘模板

| 指标 | 记录方法 | 常见误判 |
|---|---|---|
| TTFT | 客户端发出请求到首个非空文本片段（`probe.py` 近似首 token 时间） | 把响应头、空事件或客户端线程池等待算进去 |
| TPOT | 有可靠首、末 token 时间时，`(t_last - t_first) / (tokens - 1)`，少于 2 个 token 跳过 | 把 SSE 分片数当 token 数 |
| 输出吞吐 | 成功请求的实际输出 token 总数 ÷ 整轮墙钟秒数 | 把每条请求的速度简单相加 |
| 可靠性 | 成功、拒绝、超时、主动取消、其他错误分别计数，分母为全部到达请求 | 只展示成功请求，掩盖被拒绝的用户 |
| 排队和执行 | 用同一个请求 ID 关联各阶段，在各进程内用单调时钟求差 | 直接相减不同机器上的单调时钟读数 |

**每周复盘只写四行**：
1. 我原本预测……
2. 实际数据是……
3. 我能排除……，还无法排除……
4. 下次只改变……
