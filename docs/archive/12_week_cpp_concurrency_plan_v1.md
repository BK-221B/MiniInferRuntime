# 12 周 C++ 并发与推理引擎底层进阶计划（AI Infra 修订版）

> **适用定位**：3–4 年 C++ 系统开发经验，做过计算框架调度、RPC 分布式、模型并发推流；目标转向 **AI Infra / 推理引擎 / 模型服务化**。
> **时间节奏**：每周 6–10 小时，共 12 周（其中 **并发与系统底层 4–7h**，**推理领域知识与源码拆读 2–3h**）。
> **当前环境适配说明（无独显 / 纯 CPU C++ 进阶）**：本机为 Ubuntu 22.04 8 vCPU VMware 虚拟机（无 GPU）。全程 12 周动手代码均为纯 CPU C++20 系统并发与模拟实验；涉及 GPU/CUDA 的部分（如 Tela 的 Pinned Staging / CUDA Stream、KV Cache 显存块池）采取“源码与架构拆读 + 纯 CPU 槽位池/流水线/内存块池仿真”方式落地，可选深挖优先选择 `llama.cpp`（CPU 侧 C++ 工程）。

---

## 核心执行原则

1. **并发底层是骨架，推理领域是血肉**：内存序、锁、无锁队列、线程池、事件循环继续扎扎实实练，但所有实验场景直接贴近推理请求调度、显存池复用与流式输出。
2. **深度学习只补到“够用”**：掌握 Transformer 计算形状直觉、Prefill/Decode、KV Cache、量化、Continuous Batching、权重流式 Offload，不陷入训练框架与反向传播。
3. **单一仓库滚雪球迭代（防 W11–12 烂尾）**：不要前 10 周写零散 Demo、最后两周从零大拼装。从 **Week 2 起直接在同一个 `MiniInferRuntime` 仓库里增量演进**，把每一周的新组件逐步替换/接入进去。
4. **工具链真正前置**：**Week 1 就配好 CMake Presets**（`Debug+ASan`、`Debug+TSan`、`RelWithDebInfo`），每周实验跑完即过 Sanitizer；W10 专攻复杂尾延迟毛刺与多线程时间轴剖析（`perf` 火焰图 + **Tracy**）。
5. **协程聚焦小显存/流式实战，不陷入语法体操**：保留最小 `SimpleTask`/`Task<T>` 与生命周期排雷，把重心放在**受限显存槽位池 + 异步流水线重叠 + 断流取消零泄漏**，对称转移等高级技巧了解即可。

---

## 整体路线图

```mermaid
flowchart LR
    P1["Phase 1 (W1-W3)<br/>工具链预设 / 锁成本 / 请求队列与线程池"] --> P2["Phase 2 (W4-W6)<br/>CPU Cache / 内存模型 / SPSC 无锁队列"]
    P2 --> P3["Phase 3 (W7-W9)<br/>事件循环背压 / 最小协程 / 受限显存池流水线"]
    P3 --> P4["Phase 4 (W10-W12)<br/>火焰图与时间轴剖析 / Tela 拆读 / MiniInferRuntime 收口"]
```

---

## 进度总览

- [ ] **Phase 1：OS 调度、锁与推理请求队列**
  - [ ] Week 1：CMake 验证基座、线程上下文切换与锁的真实成本
  - [ ] Week 2：条件变量、同步原语与推理请求队列（`MiniInferRuntime` 起步）
  - [ ] Week 3：泛型线程池与 Continuous Batching 调度雏形
- [ ] **Phase 2：CPU Cache、内存模型与无锁队列**
  - [ ] Week 4：CPU Cache、伪共享与 KV Cache / 权重流式内存布局直觉
  - [ ] Week 5：编译器重排、CPU 乱序与 C++ 内存模型
  - [ ] Week 6：原子操作、CAS 与 SPSC 无锁队列
- [ ] **Phase 3：事件循环、异步请求与小显存协程流水线**
  - [ ] Week 7：事件循环、流式输出（SSE）与背压
  - [ ] Week 8：异步状态机与 C++20 协程最小解剖
  - [ ] Week 9：协程调度、受限显存槽位池与生命周期排雷
- [ ] **Phase 4：排错剖析、源码对标与综合收口**
  - [ ] Week 10：并发排错、火焰图与时间轴（Tracy）剖析硬功夫
  - [ ] Week 11–12：综合收口项目 `MiniInferRuntime` 整合、压测与架构复盘

---

## 每周“底层 + 领域 + 源码”穿插总表

| 周次 | 并发与系统底层（4–7h） | 推理领域与开源拆读输入（2–3h） | `MiniInferRuntime` 增量演进 |
| :--- | :--- | :--- | :--- |
| **W1** | CMake 预设 + 锁与切换成本 | 推理请求生命周期：排队 → 组批 → 执行 → 流式返回 | 初始化仓库与 CMake Presets |
| **W2** | 条件变量 / 有界阻塞队列 | 请求队列背压、限流、优雅关闭策略 | 落地 `RequestQueue` + 基础 `ThreadPool` |
| **W3** | 够用级模板 + Work Stealing | Continuous Batching（按 token 预算/延迟目标组 batch） | 线程池泛化 + 简单批处理调度雏形 |
| **W4** | CPU Cache / MESI / 伪共享 | KV Cache 显存占用与分页管理 + **Tela** 的 `mmap`/`O_DIRECT`/Hugepage 直觉 | 热点计数与队列头尾补 `alignas(64)` |
| **W5** | 重排 / 乱序 / C++ 内存模型 | Prefill vs Decode 计算形状差异、PD 分离与 Chunked Prefill 动机 | 梳理共享状态内存序约束 |
| **W6** | CAS / ABA / SPSC 无锁队列 | 请求分发、完成通知、异步日志哪些适合 SPSC | 落地 `SpscQueue` 替换高争用通道 |
| **W7** | EventLoop / Reactor / 定时器 | SSE 流式输出、取消、超时 + **Tela** `tela serve` 服务架构拆读 | 接入 `EventLoop` 与流式回调/背压 |
| **W8** | 状态机 vs C++20 最小协程 | 异步推理请求状态流转与取消语义 | 独立实验：`SimpleTask` + 定时器挂接 |
| **W9** | 协程与线程池切换 / 悬垂排雷 | Host-Device 异步重叠（**Tela** 双缓冲 Pinned Staging + CUDA Stream 思路） | 受限显存槽位池 + 异步流水线模拟 |
| **W10** | ASan / TSan / `perf` / Tracy | 用火焰图 + 时间轴看推理服务热点与调度气泡 | 全链路植入 Bug 排错与热点基线 |
| **W11–12** | 综合整合、压测与调优 | PagedAttention、量化、TTFT / TPOT / P99 核心指标 | 补齐模拟 KV Cache 块池 + 压测复盘 |

---

## Phase 1（Week 1–3）：OS 调度、锁与推理请求队列

### Week 1：CMake 验证基座、上下文切换与锁的真实成本
- **核心概念**：线程上下文切换成本（寄存器/TLB/Cache 污染）、`futex` / `SRWLOCK` 原理、互斥锁 vs 自旋锁 vs 读写锁边界。
- **动手实验**：
  - [ ] 初始化 `MiniInferRuntime` 仓库，配好 CMake Presets（一键切换 `Debug+ASan`、`Debug+TSan`、`RelWithDebInfo`）。
  - [ ] 微基准对比 `std::mutex`、`atomic_flag` 自旋锁、`std::shared_mutex` 在不同线程数（2 / 核数 / 2倍核数）和临界区耗时下的吞吐与尾延迟。
  - [ ] 观察上下文切换次数和 CPU 使用率变化。
- **领域输入**：梳理一次推理请求从进入到返回的完整生命周期，标出哪些阶段会竞争锁。

### Week 2：条件变量、同步原语与推理请求队列
- **核心概念**：`condition_variable` 等待队列、虚假唤醒、丢失唤醒、死锁规避、C++20 `counting_semaphore` / `latch` / `barrier`。
- **动手实验（先去模板化）**：
  - [ ] 不用模板，手写存 `std::function<void()>` 的有界阻塞队列 `RequestQueue` + 支持优雅关闭（drain/stop）的基础线程池。
  - [ ] 故意制造“忘记加锁修改条件”或“锁序不一致”，用 **TSan** 跑出报告并学会定位。
- **领域输入**：推理请求队列的背压策略——队列满时直接拒绝（429）、有界等待还是降级。

### Week 3：泛型线程池与 Continuous Batching 调度雏形
- **核心概念**：并发刚需模板四件套（`T&&` 完美转发、`std::move`、可变参数模板 `Args&&...`、`packaged_task`/`future`）；全局单队列锁竞争。
- **动手实验**：
  - [ ] 线程池升级为 `submit(F&&, Args&&...) -> std::future<R>`。
  - [ ] 将“全局单队列”演进为“每线程局部队列 + 简单任务分发/窃取雏形”，压测百万级短任务对比耗时。
  - [ ] 在调度层加一个最小批处理器：按最大 batch 大小或超时时间窗口打包请求。
- **领域输入**：理解 **Continuous Batching** 基本思想——按 token 预算与延迟目标动态组 batch，而不是等整批请求同时结束。

---

## Phase 2（Week 4–6）：CPU Cache、内存模型与无锁队列

### Week 4：CPU Cache、伪共享与 KV Cache / 权重流式内存布局
- **核心概念**：L1/L2/L3 缓存延迟量级、Cache Line 64B、MESI 直觉、伪共享、`alignas(64)`、数据布局局部性。
- **动手实验**：
  - [ ] 4 线程并发累加相邻 `int64_t` 计数器，对比 `alignas(64)` 隔离前后的吞吐差距。
  - [ ] 顺手检查 `MiniInferRuntime` 里的统计计数器与队列成员布局，补上缓存行隔离。
- **领域输入 & Tela 拆读①**：
  - 理解 KV Cache 为什么吃满显存、batch size 为什么受其约束，以及分页/块分配直觉（PagedAttention）。
  - 精读 **[sfumato-ai/tela](https://github.com/sfumato-ai/tela)** 的 OS/内存设计思路：它是如何用 `mmap` 零拷贝、Hugepage（降 TLB Miss）与 NVMe `O_DIRECT`（绕过 OS Page Cache 防宿主机 RAM 爆掉/swap 抖动）在 3–6 GB 小显存里流式承载大模型的。

### Week 5：编译器重排、CPU 乱序与 C++ 内存模型
- **核心概念**：为什么 `volatile` 不能做线程同步；编译器重排 + CPU 乱序（Store Buffer / Invalidate Queue）；Happens-Before；`relaxed` / `acquire-release` / `seq_cst`。
- **动手实验**：
  - [ ] 在 [Compiler Explorer (godbolt.org)](https://godbolt.org/) 上对比 `std::atomic` 读写在不同内存序下 **x86-64** 与 **ARM64** 生成的汇编指令差异。
- **领域输入**：理解 **Prefill**（计算密集）与 **Decode**（显存带宽密集）的计算形状差异，以及 **PD 分离** / **Chunked Prefill** 的工程动机。

### Week 6：原子操作、CAS 与 SPSC 无锁队列
- **核心概念**：`compare_exchange_weak` vs `strong`、ABA 问题、无锁内存回收思路（Tagged Pointer / Epoch）；工程判断：何时用无锁，何时老实用锁。
- **动手实验（先去模板化）**：
  - [ ] 手写只存 `uint64_t`（随后再轻度模板化）的 **SPSC 无锁环形队列**，分别用 `seq_cst` 和 `acquire/release` 实现，做好 `alignas(64)` 防伪共享。
  - [ ] 跑 **TSan** + 长时间高频随机校验，与 `mutex` 队列对比吞吐；将其接入 `MiniInferRuntime` 的请求分发或完成通知通道。
- **领域输入**：分析推理服务里哪些链路是天然单生产/单消费（如 I/O 线程 → 调度线程、完成通知、异步指标日志），适合上 SPSC。

---

## Phase 3（Week 7–9）：事件循环、异步请求与小显存协程流水线

### Week 7：事件循环、流式输出（SSE）与背压
- **核心概念**：阻塞/非阻塞/IO 多路复用（`epoll` / `IOCP` / 了解 `io_uring`）；Reactor 模式；事件循环统一驱动 I/O、定时器与跨线程投递。
- **动手实验**：
  - [ ] 实现极简 `EventLoop`（跨平台先用条件变量 + 任务队列 + 定时器最小堆，Linux 下建议接 `epoll` + `eventfd`），支持 `post` 和 `run_after`。
  - [ ] 在 `MiniInferRuntime` 中接入 `EventLoop`，支持逐 token / 逐帧流式回调输出、请求超时取消与下游消费慢时的背压控制。
- **领域输入 & Tela 拆读②**：了解 SSE 流式返回与取消语义；拆读 `tela serve` 常驻服务如何保持权重/热态缓存并推送流式渲染进度。

### Week 8：异步状态机与 C++20 协程最小解剖
- **核心概念**：回调嵌套与手写状态机的维护痛点；C++20 无栈协程 = 编译器自动状态机 + 协程帧；`promise_type`、`coroutine_handle`、`Awaiter`。
- **动手实验（先去模板化）**：
  - [ ] 写死返回 `void` 的最小协程 `SimpleTask`，打印创建 → 挂起 → 恢复 → 销毁全生命周期日志。
  - [ ] 写一个 `SleepAwaiter` 挂到 `EventLoop` 定时器上，跑通 `co_await sleep_for(loop, 100ms)`。
- **领域输入**：梳理长生命周期异步推理请求（排队 → 预取 → 分步解码/渲染 → 断流中断）的状态机边界。

### Week 9：协程调度、受限显存槽位池与生命周期排雷
- **核心概念**：对称转移了解即可；协程在 `EventLoop` 与工作线程池之间切换；**协程三大暗雷**（悬垂引用参数、lambda 捕获对象在挂起后销毁、句柄泄漏或重复 `destroy`）。
- **动手实验（贴合小显存推流痛点）**：
  - [ ] 将 `SimpleTask` 升级为轻量 `Task<T>`，实现“受限显存槽位池 + 异步流水线”模拟实验：假设总显存只有 4 个槽位、涌入 50 路并发流，每路经历 `CPU前处理 → 申请显存槽位（满则 co_await 挂起排队） → 线程池模拟异步拷贝/计算 → 归还槽位 → 切回 EventLoop 流式输出`。
  - [ ] 刻意复现一个“挂起后引用局部变量悬垂”的 Bug，用 **ASan** 精准捕获；并压测中途随机取消请求，确保槽位 **0 泄漏**。
- **领域输入 & Tela 拆读③**：拆读 **Tela** 如何用双缓冲 Pinned Staging + CUDA Stream 让“异步 DMA 预取下一层权重”和“GPU 计算当前层”重叠执行，理解 Host 端调度不能卡住 Device 流水线的本质。

---

## Phase 4（Week 10–12）：排错剖析、源码对标与综合收口

### Week 10：并发排错、火焰图与时间轴（Tracy）剖析硬功夫
- **核心工具**：`ASan` / `TSan` / `UBSan`、Core Dump 多线程栈回溯（`gdb` / `lldb` / WinDbg）、Linux `perf` + 火焰图，以及 **Tracy**（或 Perfetto / Chrome Trace）多线程时间轴剖析。
- **动手实验**：
  - [ ] 在 `MiniInferRuntime` 中刻意植入 3 类问题（大锁粒度阻塞、伪共享、隐蔽 UAF/数据竞争），**只凭工具数据定位根因**并产出量化优化报告。
  - [ ] 用 **Tracy** 抓取一次连续批处理压测的时间轴，直观观察“调度气泡、锁等待空洞、批处理卡顿”（火焰图看 CPU 热点，时间轴看并发等待，二者互补）。
- **领域输入**：总结推理服务典型热点分布——锁竞争、张量拷贝、调度开销、小 batch 导致的算力空转。

### Week 11–12：综合收口项目——`MiniInferRuntime`
- **目标**：整合前 10 周滚雪球沉淀下来的代码，收敛为一个约 **600–1200 行、结构清晰、无重度外部依赖** 的迷你推理请求运行时，作为转型 AI Infra 的核心工程作品。
- **最终组件清单**：
  - `EventLoop`：请求接入、SSE 风格流式输出、超时与取消定时器；
  - `ThreadPool`：预处理 / 后处理 / 模拟算子与异步搬运执行；
  - `SpscQueue`：高频请求分发、完成通知与异步日志通道；
  - `Task<T>`（可选开关）：异步请求与受限槽位编排；
  - **连续批处理调度器（Continuous Batching Scheduler）**：按 token 预算 / 延迟上限动态组 batch；
  - **模拟 KV Cache / 显存块池**：固定块分配、引用计数、前缀/块回收与防泄漏；
  - **背压与限流**：队列满拒绝 / 排队，可切换策略对比尾延迟；
  - **推理核心指标采集**：QPS、**TTFT**（首字延迟）、**TPOT**（单 token 延迟）、**P99**、CPU / 内存占用。
- **结业验收清单**：
  - [ ] 高并发混合负载（长短请求混合 + 随机中途取消）压测下 **ASan + TSan 零报错、显存块池零泄漏**；
  - [ ] 用 `perf` 火焰图 + **Tracy** 时间轴找出至少 1 个真实热点或调度气泡，并给出优化前后 P99/吞吐对比数据；
  - [ ] 完成一篇《`MiniInferRuntime` 架构与取舍复盘》：说清哪里用锁、哪里用无锁、线程间所有权转移规则、ARM64 下内存序是否安全；
  - [ ] 能不看笔记讲清楚调度器在**锁竞争、批处理大小、显存利用率、TTFT 与 TPOT 尾延迟**之间的权衡。

---

## 精选参考资料

| 阶段 | 推荐资料 | 使用方式 |
| :--- | :--- | :--- |
| Phase 1–2 | 《C++ Concurrency in Action (2nd Ed)》 | 精读第 5 章（内存模型与原子操作）、第 7 章（无锁设计），其余作工具书 |
| Phase 2 | [Preshing on Programming](https://preshing.com/) | 图解 Acquire/Release、内存屏障与无锁数据结构 |
| Phase 2 | [Compiler Explorer (godbolt.org)](https://godbolt.org/) | 对比 x86-64 与 ARM64 汇编，直观验证内存序成本 |
| Phase 3 | Lewis Baker — *Asymmetric Transfer* | 选读，厘清 C++20 协程帧与 `Awaiter` 协议 |
| 全程 | [cppreference.com](https://en.cppreference.com/) | 核对标准库内存序、协程定制点与线程安全保证 |
| 开源对标 | **[sfumato-ai/tela](https://github.com/sfumato-ai/tela)** | **重点拆读**：C++20/CUDA 单二进制推理引擎（`O_DIRECT`/Hugepage/Pinned 双缓冲流式显存 + `tela serve`） |
| 推理领域 | vLLM / TensorRT-LLM / SGLang 架构博客 | 重点读调度器、PagedAttention、Continuous Batching、Chunked Prefill |
| 可选深挖 | `llama.cpp`（CPU/边缘向，推荐） | 无 GPU 环境下重点关注纯 C++ CPU 推理、内存映射、缓存局部性与线程池 |

---

## AI 辅助自检玩法

1. **代码审查演练**：“给我写一段 40 行左右的 C++ 并发代码，藏 1–2 个关于【本周主题：内存序 / 协程悬垂 / 条件变量 / 块池泄漏】的隐蔽 Bug，别给答案，我来 Review。”
2. **汇编对照讲解**：“解释这段原子操作把 `memory_order_acquire` 改成 `relaxed` 后，在 x86-64 和 ARM64 汇编上分别差在哪，什么硬件交错序列会出错。”
3. **设计权衡辩论**：“我现在模拟推理负载【长短 prompt 混合 + 显存块紧张】，我想采用【某队列/批处理/背压策略】，请你从缓存局部性、TTFT、TPOT 和实现复杂度四个维度挑刺。”
4. **AI Infra 模拟面试**：“扮演推理引擎架构师面试官，围绕我写的 `MiniInferRuntime` 和对 `Tela` / `vLLM` 的理解，连续追问 5 个底层并发与显存调度深水区问题。”
