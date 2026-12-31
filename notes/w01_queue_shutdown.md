# W1 复盘：有界队列与优雅关闭（今晚 60 分钟）

## 0–10 分钟：纸上推演（写代码前先填完）

### 场景 1：容量 = 2，A、B 已入队，生产者 P 正在等空位放 C；此时另一线程调用关闭，消费者稍后开始取
- **P 的返回值**：false
- **A、B 的去向**：等待消费者线程消费
- **消费者何时退出**：A,B出队
- **入队成功判定时刻**：A或者B被被消费时，唤醒生产者线程，消费者进入下个等待锁的阻塞状态。生产者同理，一个同步模型
### 场景 2：空队列，有两个消费者在等待；另一线程调用关闭
- **两个消费者各自返回值与退出路径**：

### 四态行为矩阵（填完再写代码）

| 操作 \ 队列状态 | 满（未关闭） | 空（未关闭） | 已关闭但未排空 | 已关闭且已排空 |
| :--- | :--- | :--- | :--- | :--- |
| 阻塞放入 (`push`) | 阻塞-等待，等到空位，放入队列->true，close->false| true|false | false|
| 阻塞取出 (`pop`) | true| 阻塞，等待，等到元素，取出队列->true，close->false| true| false|
| 幂等关闭 (`close`) |唤醒等待者，ture | 唤醒等待者，true|true |true |

---

## 实验复盘

| 开跑前写 | 跑完后写 |
| :--- | :--- |
| **初始状态、触发顺序、唯一变量**： | **实际顺序、关键日志、复现命令**： |
| **我预计在哪一步阻塞、谁持有资源**： | **首次偏离预测的位置、当时的持有人**： |
| **哪种结果能推翻我的判断**： | **排除了什么、还不能确定什么**： |
| **不允许改变的正确性条件**： | **新增了哪个回归测试、是否保留改动**： |

---

## 待修复 Bug 记录（2026-12-31，回家自修）

- **现象**：运行 `ctest --preset debug-asan --output-on-failure` 时，`w01.queue_test` 在 `full_queue_close_and_drain` 打印完 `close() 返回 true（首次关闭）` 后卡死，触发 **5.00 秒超时 FAIL**。
- **定位（`src/queue/bounded_queue.hpp` `close()` 第 54 行）**：
  1. 锁内已将 `closed_ = true; change_ = true;`，锁外却误写成 `if (!closed_)`，条件恒为假导致 `cv_not_full_.notify_all()` 与 `cv_not_empty_.notify_all()` 从未执行，阻塞的生产者 P 永久死锁；
  2. 锁外读取普通 `bool closed_` 同时构成数据竞争，应改为判断局部变量 `if (change_)`。
- **顺手待补小项**：
  - `src/queue/bounded_queue.hpp` 补 `#pragma once` 与 `#include <stdexcept>`，`is_closed()` 补 `const`（配合 `mutable std::mutex mutex_`）；
  - `tests/w01_queue_test.cpp` 中 `test_future` 的 `1000ms / 2000ms` 建议缩短为 `100ms / 200ms`，避免挤占 5 秒 CTest 超时预算。
- **复现与验证命令**：
  ```bash
  cmake --build --preset debug-asan && ctest --preset debug-asan -R w01.queue_test -V
  cmake --build --preset debug-tsan && ctest --preset debug-tsan -R w01.queue_test -V
  ```
