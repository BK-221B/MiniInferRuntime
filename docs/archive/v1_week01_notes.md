# Week 1：CMake 验证基座、上下文切换与锁的真实成本

## 1. 本周目标检查清单
- [x] 初始化 `MiniInferRuntime` 仓库与 `CMakePresets.json`（`debug-asan` / `debug-tsan` / `relwithdebinfo`）
- [ ] 在 `relwithdebinfo` 下运行 `w01_lock_cost`，记录 2 / 8 / 16 线程 × 短/中临界区的吞吐、P99/P99.9 与上下文切换（VolCSW / InvCSW）
- [ ] 用 `perf stat` 对比一次 `std::mutex` 与 `SpinLock` 在 16 线程（超核）下的 `context-switches`、`cpu-migrations`、`cycles`
- [ ] 梳理一次推理请求从接入到流式返回的完整生命周期，标出锁竞争热点

---

## 2. 实验数据记录（待运行后填写）

> 运行命令：
> ```bash
> ./_artifacts/bin/relwithdebinfo/w01_lock_cost
> ```

### 观察要点（带着问题看数据）
1. **2 线程 + 极短临界区（Work=1）**：`SpinLock` vs `std::mutex` 谁更快？`VolCSW` 差多少？
2. **16 线程（2×核数，超核竞争）**：`SpinLock` 为什么尾延迟（P99 / P99.9）会爆炸？CPU `usr` 时间飙高但吞吐暴跌的原因是什么？（提示：持锁线程被 OS 抢占，其余 15 核在空转等它醒来）
3. **`std::shared_mutex` 90R/10W**：在极短临界区（Work=1）下，它为什么反而可能比 `std::mutex` 慢？（提示：读锁也要对同一个共享引用计数原子变量做 `fetch_add`/`fetch_sub`，引发激烈的 Cache Line 乒乓）
4. **中等临界区（Work=200）下 90R/10W**：读并行收益什么时候开始超过锁本身的原子开销？

---

## 3. 推理请求生命周期与锁竞争地图（领域输入）

一次典型 LLM / 模型推理请求的生命周期：

```text
Client Request (HTTP/gRPC)
  │
  ▼  [1. 接入层 EventLoop] —— 解析请求、鉴权、参数校验
  │     潜在竞争：全局连接表、指标计数器、请求队列入队（Producer）
  │
  ▼  [2. 请求排队 RequestQueue] —— 限流、背压（429 拒绝或等待）
  │     潜在竞争：队列头尾锁（W2 先用 mutex+cv，W6 评估 SPSC 无锁替换）
  │
  ▼  [3. 连续批处理调度 Scheduler] —— 按 token 预算/延迟上限挑请求、申请 KV Cache 块
  │     潜在竞争：调度器全局状态锁、KV Block Pool 空闲链表锁（高危！锁粒度大了会制造调度气泡）
  │
  ▼  [4. 执行与异步搬运 Worker/Engine] —— Prefill / Decode step，权重/KV 读写
  │     潜在竞争：工作线程任务窃取队列、受限显存槽位池（W9 仿真）
  │
  ▼  [5. 流式返回 SSE / 取消] —— 每生成一个 token 推回 EventLoop
        潜在竞争：跨线程完成通知队列、请求取消标志（atomic 状态位）
```

> **本周思考题**：如果把 `RequestQueue` 的入队锁、KV Block Pool 分配锁、以及 Scheduler 组 batch 揉成一把全局大锁，在高并发长短请求混合时，会对 **TTFT** 和 **TPOT** 分别造成什么影响？
